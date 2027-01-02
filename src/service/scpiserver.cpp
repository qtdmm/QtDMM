// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpiserver.h"

#include "core/electronicload.h"
#include "core/photostore.h"
#include "core/powersupply.h"
#include "core/projectfolder.h"
#include "recording/resulttable.h"
#include "service/scriptrunner.h"
#include "service/scriptservice.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <memory>
#include <optional>
#include <cmath>

Q_LOGGING_CATEGORY(lcScpi, "qtdmm.scpi", QtWarningMsg)

namespace
{
// SCPI-99 8.2: +INF stands for overload, NaN for "no measurement"
const char *kOverload = "9.9E+37";
const char *kNotANumber = "9.91E+37";
constexpr int kMaxErrors = 20;
constexpr int kMaxBusyMs = 100;   // a client's lines at a stretch
}

ScpiServer::ScpiServer(QObject *parent)
  : QObject(parent), m_server(new QTcpServer(this)), m_local(new QTcpServer(this)), m_none(new ScpiDevice(this))
{
  connect(m_server, &QTcpServer::newConnection, this, [this] { onNewConnection(m_server); });
  connect(m_local, &QTcpServer::newConnection, this, [this] { onNewConnection(m_local); });
}

ScpiServer::~ScpiServer()
{
  stop();
  stopLocal();
}

bool ScpiServer::start(const QHostAddress &address, quint16 port, int tries)
{
  stop();
  for (int i = 0; i < tries && port + i <= 65535; ++i)
  {
    if (m_server->listen(address, quint16(port + i)))
    {
      m_error.clear();
      qCDebug(lcScpi) << "listening on" << address.toString() << m_server->serverPort();
      return true;
    }
    m_error = m_server->errorString();
    // taken: the next one. Windows says "access denied" for a port another
    // socket holds exclusively or that is reserved (Hyper-V's ranges)
    if (m_server->serverError() != QAbstractSocket::AddressInUseError && m_server->serverError() != QAbstractSocket::SocketAccessError)
      break;
  }
  return false;
}

void ScpiServer::stop()
{
  if (m_server->isListening())
    m_server->close();
  for (QTcpSocket *s : m_clients)
  {
    s->disconnect(this);
    s->close();
    clientGone(quintptr(s));
    release(s);
  }
  const bool had = !m_clients.isEmpty();
  m_clients.clear();
  if (had)
    Q_EMIT clientsChanged(0);
}

bool ScpiServer::isListening() const
{
  return m_server->isListening();
}

quint16 ScpiServer::port() const
{
  return m_server->serverPort();
}

QHostAddress ScpiServer::address() const
{
  return m_server->serverAddress();
}

bool ScpiServer::startLocal()
{
  if (m_local->isListening())
    return true;
  if (!m_local->listen(QHostAddress::LocalHost, 0))
  {
    qCWarning(lcScpi) << "no local listener for scripts:" << m_local->errorString();
    return false;
  }
  qCDebug(lcScpi) << "scripts reach us on port" << m_local->serverPort();
  return true;
}

void ScpiServer::stopLocal()
{
  if (m_local->isListening())
    m_local->close();
  for (QTcpSocket *s : std::as_const(m_localClients))
  {
    s->disconnect(this);
    s->close();
    clientGone(quintptr(s));
    release(s);
  }
  m_localClients.clear();
}

quint16 ScpiServer::localPort() const
{
  return m_local->isListening() ? m_local->serverPort() : 0;
}

QString ScpiServer::addToken(bool outputs)
{
  const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
  m_tokens.insert(token, outputs);
  return token;
}

void ScpiServer::removeToken(const QString &token)
{
  m_tokens.remove(token);
}

void ScpiServer::revokeOutputs(const QString &except)
{
  for (auto it = m_tokens.begin(); it != m_tokens.end(); ++it)
    if (except.isEmpty() || it.key() != except)
      it.value() = false;
}

void ScpiServer::lockRemote()
{
  if (m_remoteLocked)
    return;
  m_remoteLocked = true;
  Q_EMIT remoteLockedChanged(true);
}

void ScpiServer::unlockRemote()
{
  if (std::exchange(m_remoteLocked, false))
    Q_EMIT remoteLockedChanged(false);
}

bool ScpiServer::outputsAllowed() const
{
  // a script QtDMM started: only its own permission counts, the setting
  // is for the other clients
  if (const auto it = m_tokenOf.constFind(m_client); it != m_tokenOf.cend())
    return m_tokens.value(*it, false);
  // the scripts' way in without a token: something else on this machine
  // that found the port; the setting is not for it
  if (fromLocal())
    return false;
  return m_outputControl && !m_remoteLocked;
}

QString ScpiServer::refuseOutputs(bool &isQuery)
{
  // why, so the script's author knows where to allow it
  if (m_tokenOf.contains(m_client) && m_remoteLocked)
    return refuse(isQuery, -203, "Command protected; this script may not switch outputs: not allowed when it was started, or since the emergency off");
  if (m_tokenOf.contains(m_client))
    return refuse(isQuery, -203, "Command protected; this script may not switch outputs, allow it when starting it");
  if (fromLocal())
    return refuse(isQuery, -203, "Command protected; only a script QtDMM started may switch outputs here");
  if (m_outputControl && m_remoteLocked)
    return refuse(isQuery, -203, "Command protected; locked by the emergency off, allow it again in QtDMM's status bar");
  return refuse(isQuery, -203, "Command protected; remote control of outputs is off in the settings");
}

bool ScpiServer::strangerOnLocal(const Command &cmd) const
{
  if (!fromLocal() || m_tokens.contains(m_tokenOf.value(m_client)))
    return false;
  const QString &head = cmd.path.first();
  return head != "*CLS" && head != "*IDN" && !matches(head, "SYSTem")
         && !(matches(head, "QTDMM") && cmd.path.size() == 3 && matches(cmd.path[1], "REMote") && matches(cmd.path[2], "TOKen"));
}

bool ScpiServer::fromLocal() const
{
  return std::any_of(m_localClients.cbegin(), m_localClients.cend(),
                     [this](const QTcpSocket *s) { return quintptr(s) == m_client; });
}

void ScpiServer::addDevice(ScpiDevice *device)
{
  if (!device || m_devices.contains(device))
    return;
  m_devices << device;
  // the first after none: chosen, as at the start
  if (m_devices.size() == 1)
    m_selected = 0;
  connect(device, &QObject::destroyed, this, [this] { removeDevice(nullptr); });
}

void ScpiServer::removeDevice(ScpiDevice *device)
{
  // nullptr: the ones destroyed meanwhile
  auto gone = [device](const QPointer<ScpiDevice> &d) { return d.isNull() || d == device; };
  const bool chosenGone = m_selected < 0 || (m_selected < m_devices.size() && gone(m_devices[m_selected]));
  const ScpiDevice *chosen = selectedDevice();
  m_devices.removeIf(gone);
  // the meter chosen is gone: none, not silently another one
  if (chosenGone)
    m_selected = -1;
  else
    m_selected = int(qMax<qsizetype>(0, m_devices.indexOf(chosen)));
}

ScpiDevice *ScpiServer::selectedDevice() const
{
  return m_selected >= 0 && m_selected < m_devices.size() ? m_devices[m_selected].data() : nullptr;
}

ScpiDevice &ScpiServer::dev() const
{
  ScpiDevice *d = selectedDevice();
  return d ? *d : *m_none;
}

QStringList ScpiServer::instrumentNames() const
{
  // a name stays with its meter while the meter's name stays: another one
  // closed does not rename it
  QStringList taken;
  for (const QPointer<ScpiDevice> &d : m_devices)
    if (d && !d->m_scpiName.isEmpty() && d->m_scpiFrom == d->name())
      taken << d->m_scpiName;
  QStringList names;
  for (const QPointer<ScpiDevice> &d : m_devices)
  {
    if (!d)
    {
      names << QString();
      continue;
    }
    if (d->m_scpiName.isEmpty() || d->m_scpiFrom != d->name())
    {
      QString name = d->name().toUpper();
      for (QChar &c : name)
        if (!(c.isLetterOrNumber() && c.unicode() < 128) && c != '_')
          c = '_';
      if (name.isEmpty() || !name.front().isLetter())
        name.prepend("METER_");
      const QString base = name;
      for (int n = 2; taken.contains(name); ++n)
        name = QString("%1_%2").arg(base).arg(n);
      d->m_scpiName = name;
      d->m_scpiFrom = d->name();
      taken << name;
    }
    names << d->m_scpiName;
  }
  return names;
}


void ScpiServer::onNewConnection(QTcpServer *server)
{
  const bool local = server == m_local;
  QList<QTcpSocket *> &clients = local ? m_localClients : m_clients;
  while (QTcpSocket *s = server->nextPendingConnection())
  {
    if (clients.size() >= kMaxClients)
    {
      qCWarning(lcScpi) << "too many clients, disconnected:" << s->peerAddress().toString();
      s->abort();
      s->deleteLater();
      continue;
    }
    clients << s;
    // one that went without closing (cable, crash) makes room in time
    s->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    // what it sends meanwhile waits in the system, not in our memory
    s->setReadBufferSize(1 << 20);
    connect(s, &QTcpSocket::readyRead, this, [this, s]() { onReadyRead(s); });
    // its answers fetched: on with its questions
    connect(s, &QTcpSocket::bytesWritten, this, [this, s]()
    {
      if (s->canReadLine() && s->bytesToWrite() <= ScpiEndpoint::kMaxAnswers)
        onReadyRead(s);
    });
    connect(s, &QTcpSocket::disconnected, this, [this, s]()
    {
      if (!s->canReadLine())
        return clientLeft(s);
      // sent and gone at once (printf ... | nc): what it sent still runs, an
      // emergency off at its end too (R25-12); clientLeft() after the last line
      m_leaving.insert(quintptr(s));
      onReadyRead(s);
    });
    qCDebug(lcScpi) << (local ? "script" : "client") << s->peerAddress().toString();
    if (!local)
      Q_EMIT clientsChanged(m_clients.size());
  }
}

void ScpiServer::clientLeft(QTcpSocket *socket)
{
  const bool local = m_localClients.removeAll(socket) > 0;
  const bool known = m_clients.removeAll(socket) > 0;
  if (!local && !known)
    return;
  m_saving.remove(quintptr(socket));
  clientGone(quintptr(socket));   // what it switched on goes off
  release(socket);
  if (known)
    Q_EMIT clientsChanged(m_clients.size());
}

void ScpiServer::onReadyRead(QTcpSocket *socket)
{
  // called again while one of its commands waits (*OPC?): the loop below goes on with the rest
  if (m_serving.contains(socket) || m_saving.contains(quintptr(socket)) ||
      (!m_clients.contains(socket) && !m_localClients.contains(socket)))
    return;
  m_serving.insert(socket);
  const auto served = qScopeGuard([this, socket] { m_serving.remove(socket); });
  // a web page can post to this port, also to one open for this computer
  // only: the browser runs here. Its request line comes before the body, so
  // none of the body is read. A long one may come without its end yet (R25-01)
  static const QRegularExpression http("^[A-Z]+ +(/|https?:|\\S+ HTTP/\\d)");
  auto browser = [this, socket]
  {
    qCWarning(lcScpi) << "an HTTP request, disconnected:" << socket->peerAddress().toString();
    // nothing of it runs, also when the page has closed already
    socket->readAll();
    if (m_leaving.contains(quintptr(socket)))
      clientLeft(socket);
    else
      socket->abort();
  };
  // a client that never sends a terminator must not grow our buffer forever
  if (socket->bytesAvailable() > 65536 && !socket->canReadLine())
  {
    if (http.match(QString::fromLatin1(socket->peek(256))).hasMatch())
      return browser();
    socket->readAll();
    const QScopedValueRollback client(m_client, quintptr(socket));
    pushError(-363, "Input buffer overrun");
    return;
  }
  QElapsedTimer busy;
  busy.start();
  while (socket->canReadLine())
  {
    // answers not fetched: no more questions until they are (bytesWritten)
    if (socket->bytesToWrite() > ScpiEndpoint::kMaxAnswers && !m_leaving.contains(quintptr(socket)))
      return;
    // many lines at once: the window gets its turn in between
    if (busy.hasExpired(kMaxBusyMs))
    {
      QTimer::singleShot(0, socket, [this, socket] { onReadyRead(socket); });
      return;
    }
    QByteArray line = socket->readLine();
    while (line.endsWith('\n') || line.endsWith('\r'))
      line.chop(1);
    if (http.match(QString::fromLatin1(line.first(std::min(line.size(), qsizetype(256))))).hasMatch())
      return browser();
    ++m_running;
    // a command may wait (*OPC?) while another client's runs: each its own
    const quintptr before = m_client;
    m_client = quintptr(socket);
    messageRuns(quintptr(socket), true);
    const QByteArray response = process(line);
    m_client = before;
    messageRuns(quintptr(socket), false);
    if (--m_running == 0)
    {
      for (QTcpSocket *gone : std::as_const(m_released))
        gone->deleteLater();
      m_released.clear();
    }
    // the client may have gone while the command ran
    if (!m_clients.contains(socket) && !m_localClients.contains(socket))
      return;
    if (!response.isEmpty() && !m_leaving.contains(quintptr(socket)))
      socket->write(response);
    if (m_saving.contains(quintptr(socket)))
      return;   // its next line when the file is there (saveRecording)
  }
  if (m_leaving.contains(quintptr(socket)))
    clientLeft(socket);
}

void ScpiServer::release(QTcpSocket *socket)
{
  if (m_running > 0)
    m_released << socket;
  else
    socket->deleteLater();
}

// ---------------------------------------------------------------------------

// SCPI mnemonics match their long form or the short form (the upper case
// letters of the long form, e.g. "MEASure" -> MEAS); case does not matter.
bool ScpiServer::matches(const QString &mnemonic, const char *longForm)
{
  const QString lf = QString::fromLatin1(longForm);
  QString shortForm;
  for (const QChar c : lf)
    if (c.isUpper() || c.isDigit())
      shortForm += c;
  const QString m = mnemonic.toUpper();
  return m == lf.toUpper() || m == shortForm;
}

QString ScpiServer::number(double v)
{
  if (std::isnan(v))
    return kNotANumber;
  if (std::isinf(v))
    return v > 0 ? kOverload : "-9.9E+37";
  return QString::asprintf("%+.6E", v);
}

QString ScpiServer::unit(const QString &baseUnit)
{
  if (baseUnit == QStringLiteral("°C"))
    return QStringLiteral("C");
  if (baseUnit == QStringLiteral("°F") || baseUnit == QLatin1String("dF"))
    return QStringLiteral("F");
  if (baseUnit == QStringLiteral("Ω"))
    return QStringLiteral("Ohm");
  if (baseUnit == QStringLiteral("lx·h"))
    return QStringLiteral("lx*h");
  return baseUnit;
}

// The SCPI function name behind the meter's mode and unit, for CONF?.
QString ScpiServer::function(const Reading &r) const
{
  const bool ac = r.port.defining & SampleFlag::AC;
  switch (r.port.quantity)
  {
    case Quantity::Voltage:
      if (r.port.defining & SampleFlag::Diode)
        return "DIOD";
      return ac ? "VOLT:AC" : "VOLT:DC";
    case Quantity::Current:     return ac ? "CURR:AC" : "CURR:DC";
    case Quantity::Resistance:  return "RES";
    case Quantity::Continuity:  return "CONT";
    case Quantity::Temperature: return "TEMP";
    case Quantity::Capacitance: return "CAP";
    case Quantity::Frequency:   return "FREQ";
    case Quantity::DutyCycle:   return "PER";
    case Quantity::Power:       return "POW";
    case Quantity::PulseWidth:
    case Quantity::Time:        return "PWID";
    default:
      return r.unit.isEmpty() ? QString("NONE") : unit(r.unit).toUpper();
  }
}

QList<int> ScpiServer::channels(const Command &cmd, int suffix)
{
  const int count = dev().channelCount();
  if (!cmd.args.contains("(@"))
  {
    if (suffix < 1 || suffix > count)
    {
      pushError(-114, "Header suffix out of range");
      return {};
    }
    return { suffix };
  }
  return channelList(cmd.args, count);
}

QList<int> ScpiServer::channelList(const QString &args, int count)
{
  // (@1), (@1,3), (@1:3), (@1,2:3)
  static const QRegularExpression list(R"(^\(@\s*(\d+(?:\s*:\s*\d+)?(?:\s*,\s*\d+(?:\s*:\s*\d+)?)*)\s*\)$)");
  const int open = args.indexOf("(@");
  const int close = args.indexOf(')', qMax(0, open));
  const QRegularExpressionMatch m = list.match(open < 0 || close < 0 ? QString() : args.mid(open, close - open + 1));
  if (!m.hasMatch())
  {
    pushError(-104, "Data type error; a channel list is (@1), (@1,3) or (@1:3)");
    return {};
  }
  QList<int> out;
  for (const QString &item : m.captured(1).split(','))
  {
    const QStringList ends = item.split(':');
    bool fromOk = false, toOk = false;
    const int from = ends.first().trimmed().toInt(&fromOk), to = ends.last().trimmed().toInt(&toOk);
    if (!fromOk || !toOk)   // beyond int: toInt() gave 0
    {
      pushError(-222, QString("Data out of range; the meter has %1 channels").arg(count));
      return {};
    }
    if (from > to)
    {
      pushError(-104, "Data type error; a channel range goes up (@1:3)");
      return {};
    }
    // check the range before writing it out: (@1:2147483647) must not allocate or loop forever
    if (from < 1 || to > count)
    {
      pushError(-222, QString("Data out of range; channel %1, the meter has %2").arg(from < 1 ? from : to).arg(count));
      return {};
    }
    for (int c = from; c <= to; ++c)
    {
      if (out.contains(c))   // each once: the answer stays as short as the meter has channels
      {
        pushError(-224, QString("Illegal parameter value; channel %1 is in the list twice").arg(c));
        return {};
      }
      out << c;
    }
  }
  return out;
}

void ScpiServer::pushError(int code, const QString &text)
{
  QList<QPair<int, QString>> &errors = m_errors[m_client];
  if (errors.size() >= kMaxErrors)
  {
    errors.last() = qMakePair(-350, QString("Queue overflow"));
    return;
  }
  errors << qMakePair(code, text);
}

QByteArray ScpiServer::block(const QByteArray &data)
{
  const QByteArray len = QByteArray::number(data.size());
  return '#' + QByteArray::number(len.size()) + len + data;
}

ScpiEndpoint ScpiServer::endpoint()
{
  ScpiEndpoint ep;
  ep.process = [this](const QByteArray &line) { return process(line); };
  ep.statusByte = [this](quintptr client) { return statusByte(client); };
  ep.setClient = [this](quintptr client) { setClient(client); };
  ep.clientGone = [this](quintptr client) { clientGone(client); };
  ep.messageRuns = [this](quintptr client, bool runs) { messageRuns(client, runs); };
  ep.clientLeaving = [this](quintptr client) { m_leaving.insert(client); };
  // no deviceClear: IEEE 488.2 device clear resets I/O and the parser, but the error queue and the
  // status stay (Keysight: "left unchanged by Device Clear"). Only *CLS empties them.
  return ep;
}

void ScpiServer::messageRuns(quintptr client, bool runs)
{
  if (client == 0)
    return;
  if (runs)
  {
    m_inMessage.insert(client);
    return;
  }
  m_inMessage.remove(client);
  m_switchesNothingOn.remove(client);
  if (m_goneInMessage.remove(client))
    clientGone(client);   // what came behind the wait
}

void ScpiServer::leftWhileWaiting(quintptr client, bool wasLeaving)
{
  // HiSLIP: gone, its messages still run. Nobody is there for what it would
  // switch on now
  if (!wasLeaving && m_leaving.contains(client) && !m_remote.value(client).hold)
    m_switchesNothingOn.insert(client);
}

QByteArray ScpiServer::process(const QByteArray &message)
{
  m_readingWaitedMs.remove(m_client);
  QList<QByteArray> answers;
  bool any = false;
  // program message: units separated by ';'; a unit starting with ':' or
  // '*' is absolute, otherwise it continues at the previous unit's level
  const QString text = QString::fromUtf8(message).trimmed();
  if (text.isEmpty())
    return {};
  QStringList units;
  {
    QString cur;
    QChar quote; // the quote that opened a string ('...' or "..."; IEEE 488.2 7.7.5), null outside
    for (const QChar c : text)
    {
      if (quote.isNull() && (c == '"' || c == '\''))
        quote = c;
      else if (c == quote)
        quote = QChar(); // a doubled quote closes and opens again
      if (c == ';' && quote.isNull())
      {
        units << cur;
        cur.clear();
      }
      else
        cur += c;
    }
    units << cur;
  }

  QStringList prefix;
  qsizetype size = 0;
  qsizetype left = units.size();
  for (const QString &unitRaw : units)
  {
    m_unitsAfter = --left;
    m_onAhead = onAhead(units.last(left));
    if (size > ScpiEndpoint::kMaxAnswers)
    {
      pushError(-223, "Too much data; ask in several messages");
      break;
    }
    QString unit = unitRaw.trimmed();
    if (unit.isEmpty())
      continue;
    Command cmd;
    const int space = unit.indexOf(' ');
    QString header = space < 0 ? unit : unit.left(space);
    cmd.args = space < 0 ? QString() : unit.mid(space + 1).trimmed();
    if (header.endsWith('?'))
    {
      cmd.query = true;
      header.chop(1);
    }
    bool absolute = header.startsWith(':') || header.startsWith('*');
    if (header.startsWith(':'))
      header.remove(0, 1);
    QStringList path = absolute || prefix.isEmpty() ? QStringList() : prefix;
    static const QRegularExpression mnemonicRe("^([A-Za-z*_]+)(\\d*)$");
    bool ok = true;
    for (const QString &part : header.split(':'))
    {
      const QRegularExpressionMatch m = mnemonicRe.match(part);
      if (!m.hasMatch())
      {
        ok = false;
        break;
      }
      path << m.captured(1).toUpper();
      cmd.suffix << (m.captured(2).isEmpty() ? 1 : m.captured(2).toInt());
    }
    if (!ok || path.isEmpty())
    {
      pushError(-100, "Command error");
      continue;
    }
    // the suffix list covers the inherited prefix, too
    while (cmd.suffix.size() < path.size())
      cmd.suffix.prepend(1);
    cmd.path = path;
    if (!path.first().startsWith('*'))
      prefix = path.mid(0, path.size() - 1);

    // nobody is there for the answer; *OPC? still waits for what was set
    if (cmd.query && path.first() != "*OPC" && m_leaving.contains(m_client))
      continue;

    bool isQuery = false;
    const QByteArray answer = strangerOnLocal(cmd) ? refuse(isQuery, -203, "Command protected; send QTDMM:REMote:TOKen first").toUtf8()
                                                   : handle(cmd, isQuery);
    if (isQuery)
    {
      answers << answer;
      size += answer.size();
      any = true;
    }
  }
  if (!any)
    return {};
  QByteArray out;
  for (const QByteArray &a : answers)
    out += (out.isEmpty() ? QByteArray() : QByteArray(";")) + a;
  return out + '\n';
}

// The screen dump is binary, everything else is text: HCOPy:SDUMp:DATA?
// (and Rigol's DISPlay:DATA?) is answered here, the rest in handleText().
QByteArray ScpiServer::handle(const Command &cmd, bool &isQuery)
{
  const QString head = cmd.path.first();
  const int depth = cmd.path.size();
  const bool hcopy = matches(head, "HCOPy") && depth >= 3 && matches(cmd.path[1], "SDUMp") && matches(cmd.path[2], "DATA");
  const bool dispData = matches(head, "DISPlay") && depth == 2 && matches(cmd.path[1], "DATA");
  if ((hcopy && depth == 3) || dispData)
  {
    isQuery = cmd.query;
    if (!cmd.query)
    {
      pushError(-100, "Command error");
      isQuery = false;
      return {};
    }
    const QByteArray image = m_screenshot ? m_screenshot(m_screenshotFormat) : QByteArray();
    if (image.isEmpty())
    {
      pushError(-240, "Hardware error; no screen to dump");
      isQuery = false;
      return {};
    }
    return block(image);
  }
  if (hcopy && depth == 4 && matches(cmd.path[3], "FORMat"))
  {
    isQuery = cmd.query;
    if (cmd.query)
      return m_screenshotFormat;
    const QByteArray f = cmd.args.trimmed().toUpper().toLatin1();
    if (f == "PNG" || f == "BMP" || f == "JPG" || f == "JPEG")
      m_screenshotFormat = f == "JPEG" ? QByteArray("JPG") : f;
    else
      pushError(f.isEmpty() ? -109 : -224, f.isEmpty() ? "Missing parameter" : "Illegal parameter value");
    return {};
  }
  if (matches(head, "QTDMM") && depth == 3 && matches(cmd.path[1], "RECord") && matches(cmd.path[2], "DATA"))
    return recordingData(cmd, isQuery);
  // QTDMM:PHOTo:DATA? the newest photo of the open project, as it is on
  // disk (JPEG, PNG ...), in a definite-length block
  if (matches(head, "QTDMM") && depth == 3 && matches(cmd.path[1], "PHOTo") && matches(cmd.path[2], "DATA"))
  {
    isQuery = cmd.query;
    if (!cmd.query)
    {
      pushError(-100, "Command error");
      isQuery = false;
      return {};
    }
    QFile file(PhotoStore::newest(ProjectFolder::current()).path);
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly))
    {
      pushError(-230, "Data corrupt or stale; no photo in the open project");
      isQuery = false;
      return {};
    }
    return block(file.readAll());
  }
  return handleText(cmd, isQuery).toUtf8();
}

// QTDMM:RECord:DATA? [<n>|MAX][,(@list)]: the last n readings of the graph
// (100 when none is given, at most kMaxDataPoints) as CSV in a
// definite-length block - "seconds,value" lines, an overload 9.9E+37, a gap
// nan. A channel list picks the values (1 the main one, the default);
// several give "channel,seconds,value" lines, the channels one after the
// other: each value has its own times
QByteArray ScpiServer::recordingData(const Command &cmd, bool &isQuery)
{
  isQuery = cmd.query;
  if (!cmd.query)
  {
    pushError(-100, "Command error");
    isQuery = false;
    return {};
  }
  const QList<int> list = channels(cmd, 1);
  if (list.isEmpty())
  {
    isQuery = false;
    return {};
  }
  int count = 100;
  QString arg = cmd.args;
  const int open = arg.indexOf("(@");
  if (open >= 0)
    arg = arg.left(open).trimmed();
  if (arg.endsWith(','))
    arg.chop(1);
  arg = arg.trimmed();
  if (matches(arg, "MAXimum"))
    count = kMaxDataPoints;
  else if (!arg.isEmpty())
  {
    bool ok = false;
    const double n = arg.toDouble(&ok);
    if (!ok)
    {
      pushError(-104, "Data type error");
      isQuery = false;
      return {};
    }
    if (n < 1 || n != std::floor(n))
    {
      pushError(-222, "Data out of range");
      isQuery = false;
      return {};
    }
    count = int(std::min(n, double(kMaxDataPoints)));
  }
  const bool several = list.size() > 1;
  QByteArray csv = several ? "channel,seconds,value\n" : "seconds,value\n";
  if (dev().m_sources.recordingData)
    for (int channel : list)
      for (const Point &p : dev().m_sources.recordingData(count, channel))
      {
        const QByteArray value = p.overload ? QByteArray(kOverload)
                                 : std::isnan(p.value) ? QByteArray("nan") : number(p.value).toLatin1();
        if (several)
          csv += QByteArray::number(channel) + ',';
        csv += QByteArray::number(p.seconds, 'f', 3) + ',' + value + '\n';
      }
  return block(csv);
}

QString ScpiServer::unquote(const QString &arg)
{
  QString s = arg.trimmed();
  if (s.size() >= 2 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front())
  {
    const QChar q = s.front();
    s = s.mid(1, s.size() - 2);
    s.replace(QString(2, q), QString(q));
  }
  return s;
}

// "a","b,c" -> a, b,c: the arguments split at the commas outside quotes,
// each unquoted
QStringList ScpiServer::quotedArgs(const QString &args)
{
  QStringList out;
  QString part;
  QChar quote;
  for (const QChar c : args)
  {
    if (quote.isNull() && (c == '"' || c == '\''))
      quote = c;
    else if (c == quote)
      quote = QChar();   // a doubled quote closes and opens again: unquote() keeps one
    else if (quote.isNull() && c == ',')
    {
      out << unquote(part);
      part.clear();
      continue;
    }
    part += c;
  }
  if (!part.trimmed().isEmpty() || !out.isEmpty())
    out << unquote(part);
  return out;
}

namespace
{
/// A name as a SCPI string; an answer is one line, whatever is in it.
QString quoted(QString s)
{
  for (QChar &c : s)
    if (c.category() == QChar::Other_Control)
      c = QLatin1Char(' ');
  return '"' + s.replace('"', "\"\"") + '"';
}
}

QString ScpiServer::handleResult(const Command &cmd, const QString &leaf, bool &isQuery)
{
  if (!m_results)
    return refuse(isQuery, -221, "Settings conflict; no results here");
  if (matches(leaf, "COLumns"))
  {
    if (cmd.query)
    {
      QStringList out;
      for (const QString &c : m_results->columnSpecs())
        out << quoted(c);
      return out.join(',');
    }
    QStringList specs = quotedArgs(cmd.args);
    if (specs.size() == 1)
      specs = specs.first().split(',');
    for (QString &c : specs)
      c = c.trimmed();
    specs.removeAll(QString());
    if (specs.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    m_results->setColumns(specs);
    return {};
  }
  if (matches(leaf, "ROW"))
  {
    if (!commandOnly(cmd, isQuery))
      return {};
    if (m_results->columns().isEmpty())
      return refuse(isQuery, -221, "Settings conflict; no columns");
    const QStringList args = cmd.args.split(',');
    QList<double> row;
    for (const QString &a : args)
    {
      bool ok = false;
      const double v = a.trimmed().toDouble(&ok);
      if (!ok)
        return refuse(isQuery, a.trimmed().isEmpty() ? -109 : -104, a.trimmed().isEmpty() ? "Missing parameter" : "Data type error");
      row << v;
    }
    if (row.size() < m_results->columns().size())
      return refuse(isQuery, -109, "Missing parameter");
    if (!m_results->addRow(row))
      return refuse(isQuery, -108, "Parameter not allowed");
    return {};
  }
  if (matches(leaf, "CLEar"))
  {
    if (commandOnly(cmd, isQuery))
      m_results->clear();
    return {};
  }
  if (matches(leaf, "COUNt"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    return QString::number(m_results->rowCount());
  }
  if (matches(leaf, "NAME"))
  {
    if (cmd.query)
      return quoted(m_results->name());
    m_results->setName(unquote(cmd.args.trimmed()));
    return {};
  }
  return refuse(isQuery, -113, "Undefined header");
}

QString ScpiServer::handleScript(const Command &cmd, const QString &leaf, bool &isQuery)
{
  if (!m_scripts)
    return refuse(isQuery, -221, "Settings conflict; no scripts here");
  const QStringList args = quotedArgs(cmd.args);
  if (matches(leaf, "CATalog"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    static const char *const origins[] = { "project", "own", "example" };
    QStringList out;
    for (const ScriptLibrary::Entry &e : m_scripts->catalog())
      out << quoted(e.name) << quoted(QString::fromLatin1(origins[e.origin]));
    return out.isEmpty() ? QStringLiteral("\"\"") : out.join(',');
  }
  // the others name a script
  const ScriptLibrary::Entry entry = args.isEmpty() ? ScriptLibrary::Entry{} : m_scripts->find(args.first());
  const bool named = !args.isEmpty() && !args.first().trimmed().isEmpty();
  if (named && entry.path.isEmpty())
    return refuse(isQuery, -224, "Illegal parameter value; no such script");
  if (matches(leaf, "RUN"))
  {
    if (!commandOnly(cmd, isQuery))
      return {};
    if (!named)
      return refuse(isQuery, -109, "Missing parameter");
    if (!m_scriptControl)
      return refuse(isQuery, -203, "Command protected; starting scripts is off in the settings");
    // a script QtDMM started does not start others: its approval is its own;
    // nor does anything else on the scripts' way in
    if (m_tokenOf.contains(m_client) || fromLocal())
      return refuse(isQuery, -203, "Command protected; a script may not start scripts");
    if (m_remoteLocked)
      return refuse(isQuery, -203, "Command protected; locked by the emergency off, allow it again in QtDMM's status bar");
    std::optional<QStringList> arguments;
    if (args.size() > 1)
      arguments = QProcess::splitCommand(args.at(1));
    QString why;
    switch (m_scripts->runApproved(entry, arguments, &why))
    {
    case ScriptService::Start::Started:
      return {};
    case ScriptService::Start::NotApproved:
      return refuse(isQuery, -221, "Settings conflict; run it once from the Scripts menu first");
    case ScriptService::Start::Running:
      return refuse(isQuery, -221, "Settings conflict; it is running");
    case ScriptService::Start::Unknown:
      return refuse(isQuery, -224, "Illegal parameter value; no such script");
    case ScriptService::Start::Failed:
      return refuse(isQuery, -240, "Hardware error; " + why);
    }
    return {};
  }
  if (matches(leaf, "STOP"))
  {
    if (!commandOnly(cmd, isQuery))
      return {};
    if (!named)
      m_scripts->stopAll();
    else if (ScriptRunner *r = m_scripts->runnerOf(entry.path))
      r->stop();
    return {};
  }
  if (matches(leaf, "STATe"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    if (!named)
      return QStringLiteral("IDLE,-1");   // no script named: none runs, as before; no error a poll would pile up
    if (m_scripts->runnerOf(entry.path))
      return QStringLiteral("RUN");
    const std::optional<int> code = m_scripts->lastExit(entry.path);
    return code ? QString("IDLE,%1").arg(*code) : QStringLiteral("IDLE");
  }
  if (matches(leaf, "OUTPut"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    if (!named)
      return refuse(isQuery, -109, "Missing parameter");
    // one line in the answer: the line breaks as \n
    QString out = m_scripts->lastOutput(entry.path);
    out.replace("\r", "").replace("\n", "\\n");
    return quoted(out);
  }
  return refuse(isQuery, -113, "Undefined header");
}

// The commands of QtDMM's own: what a bench meter does not have - the
// recording, the alarms, marks, the meter's keys and the other meters
QString ScpiServer::handleQtdmm(const Command &cmd, bool &isQuery)
{
  const int depth = cmd.path.size();
  const QString sub = depth > 1 ? cmd.path[1] : QString();
  const QString leaf = depth > 2 ? cmd.path[2] : QString();
  isQuery = cmd.query;

  // QTDMM:REMote:HOLD ON|OFF - the outputs this client switched on stay on
  // when it goes (a long test that ends with the script); per connection
  if (matches(sub, "REMote") && depth == 3 && matches(leaf, "HOLD"))
  {
    if (cmd.query)
      return m_remote.value(m_client).hold ? QStringLiteral("1") : QStringLiteral("0");
    const std::optional<bool> on = onOff(cmd.args, isQuery);
    if (!on)
      return {};
    if (m_client == 0)
      return refuse(isQuery, -221, "Settings conflict; no connection to hold for");
    const bool before = m_remote.contains(m_client);
    m_remote[m_client].hold = *on;
    if (!before)
      Q_EMIT remoteClientsChanged(remoteClients());
    return {};
  }

  // QTDMM:RESult - the results of a script, as a table and an XY graph:
  // :COLumns "U[V],I[A]" starts a table, :ROW 0.6,0.012 adds a row,
  // :CLEar empties it, :NAME "<name>"; :COLumns? :COUNt? :NAME?;
  // :AXIS:X|Y:LOG ON|OFF[?] the graph's axes
  if (matches(sub, "RESult") && depth == 3)
    return handleResult(cmd, leaf, isQuery);
  if (matches(sub, "RESult") && depth == 5 && matches(leaf, "AXIS") && matches(cmd.path[4], "LOG"))
  {
    if (!m_results)
      return refuse(isQuery, -221, "Settings conflict; no results here");
    const bool x = cmd.path[3].toUpper() == "X";
    if (!x && cmd.path[3].toUpper() != "Y")
      return refuse(isQuery, -113, "Undefined header");
    if (cmd.query)
      return (x ? m_results->logX() : m_results->logY()) ? QStringLiteral("1") : QStringLiteral("0");
    const std::optional<bool> on = onOff(cmd.args, isQuery);
    if (!on)
      return {};
    if (x)
      m_results->setLogX(*on);
    else
      m_results->setLogY(*on);
    return {};
  }

  // QTDMM:SCRipt - the scripts of the Scripts menu: :CATalog?, :RUN
  // "<name>"[,"<arguments>"], :STOP ["<name>"], :STATe? "<name>",
  // :OUTPut? "<name>"
  if (matches(sub, "SCRipt") && depth == 3)
    return handleScript(cmd, leaf, isQuery);

  // QTDMM:REMote:TOKen "<token>" - a script QtDMM started says who it is
  // (QTDMM_TOKEN): its outputs follow the token, not the settings
  if (matches(sub, "REMote") && depth == 3 && matches(leaf, "TOKen"))
  {
    if (!commandOnly(cmd, isQuery))
      return {};
    const QString token = unquote(cmd.args.trimmed());
    if (token.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    if (!m_tokens.contains(token))
      return refuse(isQuery, -224, "Illegal parameter value; unknown token");
    if (m_client == 0)
      return refuse(isQuery, -221, "Settings conflict; no connection");
    m_tokenOf.insert(m_client, token);
    return {};
  }

  // QTDMM:OUTPut:ALL:OFF - the emergency off: every output of every
  // device, as E-Stop in the status bar; always allowed
  if (matches(sub, "OUTPut") && depth == 4 && matches(leaf, "ALL") && matches(cmd.path[3], "OFF"))
  {
    if (!commandOnly(cmd, isQuery))
      return {};
    // what was asked on before is off now, for *OPC?
    for (const auto &d : std::as_const(m_devices))
      if (d)
        for (int &on : d->m_sent)
          on = qMin(on, 0);
    m_askedAllOff.insert(m_client);
    // a script in a loop would switch on again: the others end too, the one
    // that asks goes on (qd.all_off() in it)
    const QString own = m_tokenOf.value(m_client);
    revokeOutputs(own);
    if (m_allOff)
      m_allOff();
    else if (OutputDevice *device = dev().outputDevice())
      device->allOff();
    if (const int n = m_scripts ? m_scripts->stopAll(own) : 0; n > 0)
      Q_EMIT scriptsStopped(n);
    return {};
  }

  // QTDMM:RECord? - IDLE|LIVE|REC|VIEW,<seconds>,<readings>,"<unit>"
  if (matches(sub, "RECord") && depth == 2)
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    const RecordingState r = dev().m_sources.recording ? dev().m_sources.recording() : RecordingState();
    static const char *const modes[] = { "IDLE", "LIVE", "REC", "VIEW" };
    return QString("%1,%2,%3,%4").arg(modes[r.mode]).arg(r.seconds, 0, 'f', 3).arg(r.count).arg(quoted(unit(r.unit)));
  }

  // QTDMM:RECord:SAVE "<file>"[,RAW] writes the recording, the export's
  // grid or every reading (RAW), into the folder for recordings
  if (matches(sub, "RECord") && depth == 3 && matches(leaf, "SAVE"))
  {
    if (!commandOnly(cmd, isQuery))
      return {};
    const QString args = cmd.args.trimmed();
    // "<file>"[,RAW], or without quotes <file>[,RAW]
    const int end = args.startsWith('"') ? int(args.lastIndexOf('"')) : int(args.lastIndexOf(',')) - 1;
    const QString name = end >= 0 ? unquote(args.left(end + 1)).trimmed() : unquote(args);
    const QString rest = end >= 0 ? args.mid(end + 1).remove(' ') : QString();
    const bool raw = rest.compare(",RAW", Qt::CaseInsensitive) == 0;
    if (name.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    if (!rest.isEmpty() && !raw)
      return refuse(isQuery, -224, "Illegal parameter value");
    if (!dev().m_sources.saveRecording)
      return refuse(isQuery, -221, "Settings conflict; no recording here");
    const QString error = saveRecording(name, raw);
    if (!error.isEmpty())
      return refuse(isQuery, error.section(',', 0, 0).toInt(), error.section(',', 1));
    return {};
  }

  // QTDMM:ALARm? the alarms raised (acknowledged ones too), :LIST? each
  // with its state, :ACKnowledge as the banner's button
  if (matches(sub, "ALARm") && depth <= 4)
  {
    const QList<AlarmState> alarms = dev().m_sources.alarms ? dev().m_sources.alarms() : QList<AlarmState>();
    if (depth == 2)
    {
      if (!queryOnly(cmd, isQuery))
        return {};
      int raised = 0;
      for (const AlarmState &a : alarms)
        raised += a.level >= AlarmState::Raised;
      return QString::number(raised);
    }
    if (depth == 3 && matches(leaf, "LIST"))
    {
      if (!queryOnly(cmd, isQuery))
        return {};
      static const char *const levels[] = { "OFF", "PEND", "RAIS", "ACKN" };
      QStringList out;
      for (const AlarmState &a : alarms)
        out << quoted(a.name) << levels[a.level];
      return out.isEmpty() ? QString("\"\"") : out.join(',');
    }
    if (depth == 3 && matches(leaf, "ACKnowledge"))
    {
      if (commandOnly(cmd, isQuery))
        Q_EMIT dev().acknowledgeAlarmsRequested();
      return {};
    }
    // :DEFine? ["name"] the alarms (or the one) as JSON, :DEFine <json> adds
    // one or replaces the one of its name, :DELete "name" and :DELete:ALL
    if (depth == 3 && matches(leaf, "DEFine"))
      return defineAlarm(cmd, isQuery);
    if (matches(leaf, "DELete") && (depth == 3 || matches(cmd.path[3], "ALL")))
    {
      if (!commandOnly(cmd, isQuery))
        return {};
      const QString name = depth == 3 ? unquote(cmd.args.trimmed()) : QString();
      if (depth == 3 && name.isEmpty())
        return refuse(isQuery, -109, "Missing parameter; the alarm's name");
      const QString error = dev().m_sources.deleteAlarm ? dev().m_sources.deleteAlarm(name) : "-241,Hardware missing";
      if (!error.isEmpty())
        pushError(error.section(',', 0, 0).toInt(), error.section(',', 1));
      return {};
    }
    return refuse(isQuery, -113, "Undefined header");
  }

  // QTDMM:LIMit:VERDict? PASS|HI|LO|NONE, the limit test's on the last
  // reading of its value; :COUNt? <pass>,<high>,<low> since the last reset
  if (matches(sub, "LIMit") && depth == 3)
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    if (matches(leaf, "VERDict"))
    {
      static const char *const words[] = { "NONE", "PASS", "HI", "LO" };
      return words[dev().m_sources.verdict ? dev().m_sources.verdict() : LimitTest::NoVerdict];
    }
    if (matches(leaf, "COUNt"))
    {
      const LimitTest::Count c = dev().m_sources.limitCount ? dev().m_sources.limitCount() : LimitTest::Count();
      return QString("%1,%2,%3").arg(c.pass).arg(c.high).arg(c.low);
    }
    return refuse(isQuery, -113, "Undefined header");
  }

  // QTDMM:PHOTo:LAST? - "<path>","<taken>" of the newest photo of the open
  // project (PhotoStore), "","" when there is none
  if (matches(sub, "PHOTo") && depth == 3 && matches(leaf, "LAST"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    const PhotoStore::Photo p = PhotoStore::newest(ProjectFolder::current());
    return quoted(QDir::toNativeSeparators(p.path)) + ',' + quoted(p.when.isValid() ? p.when.toString(Qt::ISODate) : QString());
  }

  // QTDMM:WEB:URL? - "<link>" of the web view with its token, "" while it
  // does not run (a computer without a screen: the link over SSH)
  if (matches(sub, "WEB") && depth == 3 && matches(leaf, "URL"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    return quoted(m_webViewUrl ? m_webViewUrl() : QString());
  }

  // QTDMM:MARK "title"[,"text"]: a note at the newest reading
  if (matches(sub, "MARK") && depth == 2)
  {
    if (commandOnly(cmd, isQuery))
    {
      const QStringList args = quotedArgs(cmd.args);
      const QString title = args.value(0);
      Q_EMIT dev().markRequested(title.isEmpty() ? QStringLiteral("SCPI") : title, args.value(1));
    }
    return {};
  }

  // QTDMM:KEY "hold" presses a key of the meter, QTDMM:KEY:CATalog? lists them
  if (matches(sub, "KEY") && depth <= 3)
  {
    const QStringList keys = dev().m_sources.keys ? dev().m_sources.keys() : QStringList();
    if (depth == 3)
    {
      if (!matches(leaf, "CATalog"))
        return refuse(isQuery, -113, "Undefined header");
      if (!queryOnly(cmd, isQuery))
        return {};
      QStringList out;
      for (const QString &k : keys)
        out << quoted(k.toUpper());
      return out.isEmpty() ? QString("\"\"") : out.join(',');
    }
    if (!commandOnly(cmd, isQuery))
      return {};
    const QString key = unquote(cmd.args).toLower();
    if (key.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    if (keys.isEmpty())
      return refuse(isQuery, -241, "Hardware missing; the meter has no keys QtDMM can press");
    if (!keys.contains(key))
      return refuse(isQuery, -224, "Illegal parameter value");
    if (!dev().m_sources.pressKey || !dev().m_sources.pressKey(key))
      return refuse(isQuery, -240, "Hardware error; the key was not sent");
    return {};
  }

  // QTDMM:NODE:RESet: a logic node's state back to 0 (an integral)
  if (matches(sub, "NODE") && depth == 3)
  {
    if (!matches(leaf, "RESet"))
      return refuse(isQuery, -113, "Undefined header");
    if (!commandOnly(cmd, isQuery))
      return {};
    if (!dev().m_sources.resetNode || !dev().m_sources.resetNode())
      return refuse(isQuery, -241, "Hardware missing; no calculated value");
    return {};
  }

  // QTDMM:CHANnel:CATalog? - <n>,"<port>","<unit>" for each channel of
  // READ? (@<n>); empty strings before its first reading
  if (matches(sub, "CHANnel") && depth == 3)
  {
    if (!matches(leaf, "CATalog"))
      return refuse(isQuery, -113, "Undefined header");
    if (!queryOnly(cmd, isQuery))
      return {};
    QStringList out;
    for (int c = 1; c <= dev().channelCount(); ++c)
    {
      const Reading r = dev().m_readings.value(c - 1);
      out << QString::number(c) << quoted(r.valid ? r.port.toString() : QString()) << quoted(unit(r.unit));
    }
    return out.join(',');
  }

  // QTDMM:FUNCtion:CATalog? - "<key>","<name>","<channels>" for each
  // function of an "x in 1" device, the main one first, its channels as
  // "1,2,3" (those of READ? (@n)); empty for a device with one function
  if (matches(sub, "FUNCtion") && depth == 3)
  {
    if (!matches(leaf, "CATalog"))
      return refuse(isQuery, -113, "Undefined header");
    if (!queryOnly(cmd, isQuery))
      return {};
    QStringList out;
    for (const ScpiDevice::Function &f : dev().functions())
    {
      QStringList channels;
      for (int c : f.channels)
        channels << QString::number(c);
      out << quoted(f.key) << quoted(f.name) << quoted(channels.join(','));
    }
    return out.join(',');
  }

  // QTDMM:DEVice:OPEN "<id>" / :CLOSe "<id>" opens and connects one of "My
  // devices" in this process, or closes it; :CATalog? - "<id>","<name>",<0|1>
  // for each entry, 1 when it is open
  if (matches(sub, "DEVice") && depth == 3)
  {
    if (matches(leaf, "CATalog"))
    {
      if (!queryOnly(cmd, isQuery))
        return {};
      QStringList out;
      if (m_deviceControl.catalog)
        for (const DeviceEntry &e : m_deviceControl.catalog())
          out << quoted(e.id) << quoted(e.name) << (e.open ? "1" : "0");
      return out.isEmpty() ? QString("\"\"") : out.join(',');
    }
    const bool open = matches(leaf, "OPEN");
    if (!open && !matches(leaf, "CLOSe"))
      return refuse(isQuery, -113, "Undefined header");
    if (!commandOnly(cmd, isQuery))
      return {};
    const QString id = unquote(cmd.args);
    if (id.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    const auto &run = open ? m_deviceControl.open : m_deviceControl.close;
    if (!run)
      return refuse(isQuery, -221, "Settings conflict; no devices to open in this program");
    const QString error = run(id);
    if (!error.isEmpty())
      return refuse(isQuery, error.section(',', 0, 0).toInt(), error.section(',', 1));
    return {};
  }

  return refuse(isQuery, -113, "Undefined header");
}

std::optional<bool> ScpiServer::onOff(const QString &args, bool &isQuery)
{
  const QString a = args.trimmed().toUpper();
  if (a == "ON" || a == "1")
    return true;
  if (a == "OFF" || a == "0")
    return false;
  refuse(isQuery, a.isEmpty() ? -109 : -224, a.isEmpty() ? "Missing parameter" : "Illegal parameter value");
  return std::nullopt;
}

QString ScpiServer::refuse(bool &isQuery, int code, const QString &text)
{
  pushError(code, text);
  isQuery = false;
  return {};
}

bool ScpiServer::queryOnly(const Command &cmd, bool &isQuery)
{
  if (!cmd.query)
    refuse(isQuery, -100, "Command error");
  return cmd.query;
}

bool ScpiServer::commandOnly(const Command &cmd, bool &isQuery)
{
  if (cmd.query)
    refuse(isQuery, -100, "Command error");
  return !cmd.query;
}

// By subsystem: the common commands, the readings, the recorder and the
// connection, the min/max memory, QtDMM's own, STATus and SYSTem
QString ScpiServer::handleText(const Command &cmd, bool &isQuery)
{
  const QString head = cmd.path.first();
  const int depth = cmd.path.size();
  isQuery = cmd.query;

  if (head.startsWith('*'))
    return handleCommon(cmd, isQuery);
  // the meter chosen was closed: nothing goes to another one until
  // INSTrument chooses again; queries answer as without a meter
  const bool aside = matches(head, "INSTrument") || matches(head, "SYSTem") || matches(head, "STATus")
                     || (matches(head, "QTDMM") && depth >= 2
                         && (matches(cmd.path[1], "DEVice") || matches(cmd.path[1], "RESult") || matches(cmd.path[1], "SCRipt")
                             // the emergency off and HOLD always, also with no device chosen
                             || matches(cmd.path[1], "OUTPut") || matches(cmd.path[1], "REMote")));
  if (m_selected < 0 && !cmd.query && !aside)
    return refuse(isQuery, -241, "Hardware missing; instrument closed");

  // readings: READ? FETCh? MEASure? [SENSe:]DATA? VALue1?/VALue2?, also
  // MEASure:VOLTage:DC? and the like; UNIT? and CONFigure?
  const bool isRead = matches(head, "READ") || matches(head, "FETCh") || matches(head, "MEASure")
                      || matches(head, "VALue") || matches(head, "DATA")
                      || (matches(head, "SENSe") && depth == 2 && matches(cmd.path[1], "DATA"));
  if (isRead || ((matches(head, "UNIT") || matches(head, "CONFigure")) && depth == 1))
  {
    if (isRead && depth > 2 && !matches(head, "MEASure"))
      return refuse(isQuery, -113, "Undefined header");
    return handleReading(cmd, isQuery);
  }

  // recorder and connection
  if (matches(head, "INITiate") && depth <= 2)
  {
    if (commandOnly(cmd, isQuery))
      Q_EMIT dev().startRecording();
    return {};
  }
  if (matches(head, "ABORt") && depth == 1)
  {
    if (commandOnly(cmd, isQuery))
      Q_EMIT dev().stopRecording();
    return {};
  }
  if (matches(head, "INPut") && (depth == 1 || (depth == 2 && matches(cmd.path[1], "STATe"))))
  {
    if (cmd.query)
      return dev().m_connected ? "1" : "0";
    if (const std::optional<bool> on = onOff(cmd.args, isQuery))
      Q_EMIT dev().connectRequested(*on);
    return {};
  }

  if (matches(head, "CALCulate") && depth >= 2
      && (matches(cmd.path[1], "LIMit") || matches(cmd.path[1], "FUNCtion") || matches(cmd.path[1], "STATe")))
    return handleLimit(cmd, isQuery);

  // CALCulate:AVERage: the min/max memory, as on Keysight's bench meters -
  // the display's; with a channel list or CALCulate2 that of the value of
  // its own, several channels answer separated by commas
  if (matches(head, "CALCulate") && depth == 3 && matches(cmd.path[1], "AVERage"))
  {
    const QString what = cmd.path[2];
    const bool perChannel = cmd.args.contains("(@") || cmd.suffix.first() != 1;
    QList<int> list;
    if (perChannel)
    {
      list = channels(cmd, cmd.suffix.first());
      if (list.isEmpty())
      {
        isQuery = false;
        return {};
      }
    }
    if (matches(what, "CLEar"))
    {
      if (!commandOnly(cmd, isQuery))
        return {};
      if (!perChannel)
        Q_EMIT dev().resetMinMaxRequested();
      else if (dev().m_sources.clearChannelStats)
        for (int channel : list)
          dev().m_sources.clearChannelStats(channel);
      return {};
    }
    const bool min = matches(what, "MINimum"), max = matches(what, "MAXimum");
    const bool mean = matches(what, "AVERage"), count = matches(what, "COUNt");
    if (!min && !max && !mean && !count)
      return refuse(isQuery, -113, "Undefined header");
    if (!queryOnly(cmd, isQuery))
      return {};
    auto answer = [&](const Stats &s)
    {
      if (count)
        return QString::number(s.count);
      if (s.count == 0)
        return QString(kNotANumber);
      return number(min ? s.min : max ? s.max : s.mean);
    };
    if (!perChannel)
      return answer(dev().m_sources.stats ? dev().m_sources.stats() : Stats());
    QStringList out;
    for (int channel : list)
      out << answer(dev().m_sources.channelStats ? dev().m_sources.channelStats(channel) : Stats());
    return out.join(',');
  }

  // setpoints and outputs of a power supply, as on Rigol / Keysight
  // supplies: SOURce is optional ("VOLT 5")
  // an electronic load's RESistance and POWer the same way
  if (matches(head, "SOURce")
      || ((matches(head, "VOLTage") || matches(head, "CURRent") || matches(head, "RESistance") || matches(head, "POWer"))
          && depth <= 4)
      || (matches(head, "FREQuency") && depth <= 2) || (matches(head, "FUNCtion") && depth <= 2))
    return handleSource(cmd, isQuery);
  if (matches(head, "OUTPut"))
    return handleOutput(cmd, isQuery);
  if (matches(head, "ROUTe") && depth >= 2)
    return handleRoute(cmd, isQuery);

  if (matches(head, "QTDMM"))
    return handleQtdmm(cmd, isQuery);
  if (matches(head, "STATus") && depth >= 2)
    return handleStatus(cmd, isQuery);
  if (matches(head, "SYSTem") && depth >= 2)
    return handleSystem(cmd, isQuery);
  if (matches(head, "INSTrument"))
    return handleInstrument(cmd, isQuery);
  return refuse(isQuery, -113, "Undefined header");
}

// IEEE 488.2 common commands
QString ScpiServer::handleCommon(const Command &cmd, bool &isQuery)
{
  const QString head = cmd.path.first();
  if (cmd.path.size() != 1)
    return refuse(isQuery, -113, "Undefined header");
  if (head == "*IDN")
    return queryOnly(cmd, isQuery) ? QString("QtDMM,QtDMM,0,%1").arg(QString::fromLatin1(APP_VERSION)) : QString();
  if (head == "*RST" || head == "*CLS")
  {
    if (commandOnly(cmd, isQuery))
      m_errors.remove(m_client);
    return {};
  }
  if (head == "*OPC")
  {
    if (!cmd.query)
      return {};
    waitForOutputs();
    waitForAllOff();
    return QStringLiteral("1");
  }
  if (head == "*WAI")
  {
    commandOnly(cmd, isQuery);
    return {};
  }
  if (head == "*TST")
    return queryOnly(cmd, isQuery) ? QString("0") : QString();
  if (head == "*STB")
    return queryOnly(cmd, isQuery) ? QString::number(statusByte(m_client)) : QString();
  if (head == "*ESR" || head == "*ESE" || head == "*SRE")
  {
    if (!cmd.query && (head == "*ESE" || head == "*SRE"))
      return {};
    return queryOnly(cmd, isQuery) ? QString("0") : QString();
  }
  return refuse(isQuery, -113, "Undefined header");
}

// READ? and its kin, UNIT?, CONFigure?: a channel list "(@1:3)" or a numeric
// suffix (READ2?) picks the value, the main one (1) without; several answer
// in the order of the list, separated by commas. MEASure:VOLTage:DC? style
// sub-functions change nothing on the meter, it decides what it measures; a
// device of several values (a supply, a load: U, I, P) answers the first of
// that quantity
int ScpiServer::channelMeasuring(const QString &word) const
{
  static const struct { const char *word; const char *unit; } kinds[] = {
    { "VOLTage", "V" }, { "CURRent", "A" }, { "POWer", "W" }, { "RESistance", "Ohm" }, { "FREQuency", "Hz" } };
  for (const auto &k : kinds)
    if (matches(word, k.word))
      for (int channel = 1; channel <= dev().channelCount(); ++channel)
        if (unit(dev().m_readings.value(channel - 1).unit) == QLatin1String(k.unit))
          return channel;
  return 1;
}

QString ScpiServer::handleReading(const Command &cmd, bool &isQuery)
{
  if (!queryOnly(cmd, isQuery))
    return {};
  const QString head = cmd.path.first();
  const int suffix = cmd.path.size() <= 2 && cmd.suffix.last() != 1 ? cmd.suffix.last() : cmd.suffix.first();
  QList<int> list = channels(cmd, suffix);
  if (list.isEmpty())
  {
    isQuery = false;
    return {};
  }
  if (matches(head, "MEASure") && cmd.path.size() > 1 && !cmd.args.contains("(@") && suffix == 1)
    list.first() = channelMeasuring(cmd.path[1]);
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  bool stale = false;
  QStringList out;
  for (int channel : list)
  {
    const Reading r = dev().m_readings.value(channel - 1);
    if (matches(head, "UNIT"))
      out << QString("\"%1\"").arg(unit(r.unit));
    else if (matches(head, "CONFigure"))
    {
      QString range = r.range.toUpper() == "AUTO" ? QString("AUTO") : r.range;
      if (range.isEmpty() || range.toUpper() == "MANU")
        range = "MANUAL";
      out << QString("\"%1 %2\"").arg(function(r), range);
    }
    else if (!r.valid || !dev().m_connected || now - r.msecs > kStaleMs)
    {
      stale = true;
      out << kNotANumber;
    }
    else if (r.overload)
      out << number(std::signbit(r.value) ? -INFINITY : INFINITY);   // -OL: a negative NaN
    else
      out << number(r.value);
  }
  if (stale)
    pushError(-230, "Data corrupt or stale");
  return out.join(',');
}

// The PASS/FAIL limit test as Keysight's bench meters have it:
// CALCulate:LIMit[:STATe], :LOWer[:DATA], :UPPer[:DATA], :CLEar (34465A),
// and CALCulate:FUNCtion LIMit with CALCulate:STATe (34410A), where the limit
// test is the only function. A limit set here makes the test "lower and
// upper limit", the other limit staying where the test had it.
QString ScpiServer::handleLimit(const Command &cmd, bool &isQuery)
{
  const int depth = cmd.path.size();
  const ScpiDevice::Sources &src = dev().m_sources;
  if (!src.limitTest || !src.setLimitTest)
    return refuse(isQuery, -221, "Settings conflict; no limit test here");
  LimitTest test = src.limitTest();
  const QString node = cmd.path[1];
  const QString leaf = depth > 2 ? cmd.path[2] : QString();
  const QString arg = cmd.args.trimmed();

  // FUNCtion: LIMit is all there is
  if (matches(node, "FUNCtion") && depth == 2)
  {
    if (cmd.query)
      return "LIM";
    if (arg.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    if (!matches(unquote(arg), "LIMit"))
      return refuse(isQuery, -224, "Illegal parameter value");
    return {};
  }

  // [:LIMit][:STATe] ON|OFF
  if ((matches(node, "STATe") && depth == 2)
      || (matches(node, "LIMit") && (depth == 2 || (depth == 3 && matches(leaf, "STATe")))))
  {
    if (cmd.query)
      return test.enabled ? "1" : "0";
    const std::optional<bool> on = onOff(arg, isQuery);
    if (!on)
      return {};
    test.enabled = *on;
    src.setLimitTest(test);
    return {};
  }

  if (matches(node, "LIMit") && depth == 3 && matches(leaf, "CLEar"))
  {
    if (commandOnly(cmd, isQuery) && src.clearLimitCount)
      src.clearLimitCount();
    return {};
  }

  // :LOWer[:DATA] / :UPPer[:DATA] <value>|MINimum|MAXimum|DEFault
  const bool lower = matches(leaf, "LOWer"), upper = matches(leaf, "UPPer");
  if (matches(node, "LIMit") && (lower || upper) && (depth == 3 || (depth == 4 && matches(cmd.path[3], "DATA"))))
  {
    constexpr double kLimitMax = 1.0e15;
    auto special = [&](double &v)
    {
      if (matches(arg, "MINimum"))
        v = -kLimitMax;
      else if (matches(arg, "MAXimum"))
        v = kLimitMax;
      else if (matches(arg, "DEFault"))
        v = 0;
      else
        return false;
      return true;
    };
    double v = 0;
    if (cmd.query)
    {
      if (!arg.isEmpty() && !special(v))
        return refuse(isQuery, -224, "Illegal parameter value");
      return number(arg.isEmpty() ? (lower ? test.low() : test.high()) : v);
    }
    if (arg.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    if (!special(v))
    {
      bool ok = false;
      v = arg.toDouble(&ok);
      if (!ok || !std::isfinite(v))
        return refuse(isQuery, -104, "Data type error");
      if (std::abs(v) > kLimitMax)
        return refuse(isQuery, -222, "Data out of range");
    }
    if (test.form != LimitTest::Range)
    {
      const double lo = test.low(), hi = test.high();
      test.form = LimitTest::Range;
      test.lower = lo;
      test.upper = hi;
    }
    (lower ? test.lower : test.upper) = v;
    src.setLimitTest(test);
    return {};
  }
  return refuse(isQuery, -113, "Undefined header");
}

QString ScpiServer::handleStatus(const Command &cmd, bool &isQuery)
{
  const int depth = cmd.path.size();
  if (!queryOnly(cmd, isQuery))
    return {};
  const bool cond = depth == 2 || (depth == 3 && (matches(cmd.path[2], "CONDition") || matches(cmd.path[2], "EVENt")));
  if (!cond)
    return refuse(isQuery, -113, "Undefined header");
  if (matches(cmd.path[1], "QUEStionable"))
  {
    // bit 0 overload, bit 1 hold, bit 2 meter not connected, bit 3 no
    // current reading; an old reading's overload or hold is gone; bits 11
    // and 12 the limit test's FAIL LO and FAIL HI, as Keysight's
    int bits = 0;
    const Reading r = dev().m_readings.value(0);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool current = r.valid && now - r.msecs <= kStaleMs;
    if (current && r.overload) bits |= 1;
    if (current && r.hold) bits |= 2;
    if (!dev().m_connected) bits |= 4;
    if (!current) bits |= 8;
    const LimitTest::Verdict verdict = dev().m_sources.verdict ? dev().m_sources.verdict() : LimitTest::NoVerdict;
    if (verdict == LimitTest::Low) bits |= 1 << 11;
    if (verdict == LimitTest::High) bits |= 1 << 12;
    return QString::number(bits);
  }
  if (matches(cmd.path[1], "OPERation"))
  {
    // SCPI bit 4 = measuring: the recorder runs; bit 9 (QtDMM's own) an
    // alarm is raised, acknowledged or not
    int bits = dev().m_recording ? 16 : 0;
    if (dev().m_sources.alarms)
      for (const AlarmState &a : dev().m_sources.alarms())
        if (a.level >= AlarmState::Raised)
          bits |= 512;
    return QString::number(bits);
  }
  return refuse(isQuery, -113, "Undefined header");
}

QString ScpiServer::handleSystem(const Command &cmd, bool &isQuery)
{
  const int depth = cmd.path.size();
  if (matches(cmd.path[1], "ERRor"))
  {
    if (!queryOnly(cmd, isQuery))
      return {};
    if (depth == 3 && matches(cmd.path[2], "COUNt"))
      return QString::number(m_errors.value(m_client).size());
    if (depth == 3 && !matches(cmd.path[2], "NEXT"))
      return refuse(isQuery, -113, "Undefined header");
    const auto it = m_errors.find(m_client);
    if (it == m_errors.end() || it->isEmpty())
      return "0,\"No error\"";
    const auto e = it->takeFirst();
    if (it->isEmpty())
      m_errors.erase(it);
    return QString::number(e.first) + ',' + quoted(e.second);   // a name in it may have quotes of its own
  }
  if (matches(cmd.path[1], "VERSion") && depth == 2)
    return queryOnly(cmd, isQuery) ? QString("1999.0") : QString();
  return refuse(isQuery, -113, "Undefined header");
}

// INSTrument: which meter the commands go to, as on a multi-channel bench
// instrument - a state of the server, not of the connection
QString ScpiServer::handleInstrument(const Command &cmd, bool &isQuery)
{
  const int depth = cmd.path.size();
  const QStringList names = instrumentNames();
  if (depth >= 2 && matches(cmd.path[1], "CATalog"))
  {
    const bool full = depth == 3 && matches(cmd.path[2], "FULL");
    if ((depth == 3 && !full) || depth > 3)
      return refuse(isQuery, -113, "Undefined header");
    if (!queryOnly(cmd, isQuery))
      return {};
    QStringList out;
    for (int i = 0; i < names.size(); ++i)
    {
      out << quoted(names[i]);
      if (full)
        out << QString::number(i + 1);
    }
    return out.isEmpty() ? QStringLiteral("\"\"") : out.join(',');
  }
  const bool numeric = depth == 2 && matches(cmd.path[1], "NSELect");
  if (depth > 2 || (depth == 2 && !numeric && !matches(cmd.path[1], "SELect")))
    return refuse(isQuery, -113, "Undefined header");
  if (cmd.query)
  {
    if (m_devices.isEmpty() || m_selected < 0)
      return numeric ? QStringLiteral("0") : QStringLiteral("\"\"");
    return numeric ? QString::number(m_selected + 1) : names.value(m_selected);
  }
  // a choice that fails chooses none: the commands after it on the line
  // must not go to the device chosen before (VOLT after a mistyped name)
  const QString arg = unquote(cmd.args.trimmed());
  if (arg.isEmpty())
  {
    m_selected = -1;
    return refuse(isQuery, -109, "Missing parameter");
  }
  int index = -1;
  if (numeric)
  {
    bool ok = false;
    index = arg.toInt(&ok) - 1;
    if (!ok)
      index = -1;
  }
  else
  {
    index = int(names.indexOf(arg.toUpper()));
    // else the name as My devices shows it
    for (int i = 0; index < 0 && i < m_devices.size(); ++i)
      if (m_devices[i] && m_devices[i]->name().compare(arg, Qt::CaseInsensitive) == 0)
        index = i;
  }
  if (index < 0 || index >= names.size())
  {
    m_selected = -1;
    return refuse(isQuery, -224, "Illegal parameter value");
  }
  m_selected = index;
  return {};
}

// ---------------------------------------------------------------------------
// power supplies: SOURce, OUTPut

namespace
{
/// "2.5", "2.5 A", "500 MA": @p arg (upper case) in @p unit, with the prefixes
/// of SCPI: U, M, K - M is milli, but mega before OHM. NaN: no number.
double scaled(QString arg, QLatin1String unit)
{
  double scale = 1;
  if (arg.endsWith(unit))
  {
    arg.chop(unit.size());
    static const struct { char letter; double scale; } prefixes[] = { { 'U', 1e-6 }, { 'M', 1e-3 }, { 'K', 1e3 } };
    for (const auto &p : prefixes)
      if (arg.endsWith(QLatin1Char(p.letter)))
      {
        scale = p.letter == 'M' && unit == QLatin1String("OHM") ? 1e6 : p.scale;
        arg.chop(1);
        break;
      }
  }
  bool ok = false;
  const double v = arg.trimmed().toDouble(&ok);
  return ok && std::isfinite(v) ? v * scale : qQNaN();
}
}   // namespace

// who holds the channel is said by name: the node to stop or to change
QString ScpiServer::refuseHeld(bool &isQuery, const OutputDevice *device, int ch)
{
  return refuse(isQuery, -203, QString("Command protected; output %1 was switched off by \"%2\", switch it on in QtDMM first")
                                 .arg(ch + 1).arg(device->heldOffBy(ch)));
}

QString ScpiServer::refuseChannel(bool &isQuery, const OutputDevice *device, int ch)
{
  if (device->externalOwner(ch))
    return refuse(isQuery, -240, QString("Hardware error; the channel is set by %1").arg(device->externalName(ch)));
  if (device->isConnected(ch) && device->reading(ch) == OutputDevice::Reading::Waiting)
    return refuse(isQuery, -240, m_readingWaitedMs.value(m_client) >= kReadingAtMostMs
                                   ? "Hardware error; the setpoints are not read yet, the device is slow: try again"
                                   : "Hardware error; the setpoints are not read yet, *OPC? waits for them");
  if (device->isConnected(ch) && device->reading(ch) == OutputDevice::Reading::Silent)
    return refuse(isQuery, -240, "Hardware error; the device does not tell its setpoints, switch it on in QtDMM");
  return refuse(isQuery, -240, "Hardware error; the channel takes nothing now (hidden or not connected)");
}

int ScpiServer::supplyChannel(const Command &cmd, bool &isQuery, PowerSupply *&supply)
{
  supply = dev().m_supply;
  if (!supply)
  {
    refuse(isQuery, -241, "Hardware missing; no power supply");
    return -1;
  }
  return channelOf(cmd, isQuery, supply->channelCount());
}

int ScpiServer::channelOf(const Command &cmd, bool &isQuery, int count)
{
  // SOURce2:VOLTage, OUTPut2, VOLTage2: the largest suffix names the channel
  int n = 1;
  for (int sfx : cmd.suffix)
    n = qMax(n, sfx);
  if (n > count)
  {
    refuse(isQuery, -114, "Header suffix out of range");
    return -1;
  }
  return n - 1;
}

QString ScpiServer::handleSource(const Command &cmd, bool &isQuery)
{
  // a generator or a load (and no supply): their own commands
  if (!dev().m_supply && dev().m_generator)
    return handleGenerator(cmd, isQuery);
  if (!dev().m_supply && dev().m_load)
    return handleLoad(cmd, isQuery);
  // [SOURce[n]:]VOLTage|CURRent[:LEVel][:IMMediate][:AMPLitude]
  QStringList rest = cmd.path;
  if (matches(rest.first(), "SOURce"))
    rest.removeFirst();
  if (rest.isEmpty())
    return refuse(isQuery, -113, "Undefined header");
  const bool voltage = matches(rest.first(), "VOLTage");
  if (!voltage && !matches(rest.first(), "CURRent"))
    return refuse(isQuery, -113, "Undefined header");
  static const char *const optional[] = { "LEVel", "IMMediate", "AMPLitude" };
  int next = 0;
  for (int i = 1; i < rest.size(); ++i)
  {
    while (next < 3 && !matches(rest[i], optional[next]))
      ++next;
    if (next == 3)
      return refuse(isQuery, -113, "Undefined header");
    ++next;
  }
  PowerSupply *supply = nullptr;
  const int ch = supplyChannel(cmd, isQuery, supply);
  if (ch < 0)
    return {};
  const PowerSupply::Value what = voltage ? PowerSupply::Value::Voltage : PowerSupply::Value::Current;
  if (cmd.query && !cmd.args.trimmed().isEmpty())
  {
    // VOLT? MIN|MAX: the limits a setpoint may have
    const QString arg = cmd.args.trimmed();
    if (matches(arg, "MINimum"))
      return number(supply->minimum(ch, what));
    if (matches(arg, "MAXimum"))
      return number(supply->maximum(ch, what));
    return refuse(isQuery, -224, "Illegal parameter value");
  }
  if (cmd.query)
  {
    // what the device read back, else what was sent last
    const PowerSupply::Setting s = supply->state(ch).at(what);
    return number(std::isnan(s.value) ? s.requested : s.value);
  }
  if (!outputsAllowed())
    return refuseOutputs(isQuery);
  if (!supply->canSet(ch, what))
    return refuse(isQuery, -241, "Hardware missing; the channel cannot set it");
  const QString arg = cmd.args.trimmed().toUpper();
  if (arg.isEmpty())
    return refuse(isQuery, -109, "Missing parameter");
  // MINimum / MAXimum, else a number; the device's limits and those of the
  // channel's settings hold, beyond them it is refused (not clamped)
  const double lo = supply->minimum(ch, what);
  const double hi = supply->maximum(ch, what);
  double value = 0;
  if (matches(arg, "MINimum"))
    value = lo;
  else if (matches(arg, "MAXimum"))
    value = hi;
  else
  {
    value = scaled(arg, voltage ? QLatin1String("V") : QLatin1String("A"));
    if (std::isnan(value))
      return refuse(isQuery, -224, "Illegal parameter value");
  }
  if (value < lo - 1e-9 || value > hi + 1e-9)
    return refuse(isQuery, -222, "Data out of range");
  if (!supply->requestValue(ch, what, value))
    return refuseChannel(isQuery, supply, ch);
  remember(supply, ch, std::nullopt);
  dev().m_sent.insert(ch, dev().m_sent.value(ch, -1));
  return {};
}

QString ScpiServer::handleOutput(const Command &cmd, bool &isQuery)
{
  // OUTPut[n][:STATe] ON|OFF|1|0, of a supply, else a generator, else a load's input, else a relay
  if (cmd.path.size() > 2 || (cmd.path.size() == 2 && !matches(cmd.path[1], "STATe")))
    return refuse(isQuery, -113, "Undefined header");
  OutputDevice *device = dev().outputDevice();
  if (!device)
    return refuse(isQuery, -241, "Hardware missing; no device with outputs");
  const int ch = channelOf(cmd, isQuery, device->channelCount());
  if (ch < 0)
    return {};
  return switchOutput(cmd, isQuery, device, ch);
}

QString ScpiServer::switchOutput(const Command &cmd, bool &isQuery, OutputDevice *device, int ch)
{
  if (cmd.query)
    return device->outputOn(ch) ? QStringLiteral("1") : QStringLiteral("0");
  const std::optional<bool> on = onOff(cmd.args, isQuery);
  if (!on)
    return {};
  if (*on && m_switchesNothingOn.contains(m_client))
    return {};   // gone while its line waited
  // off is always safe; on only when allowed
  if (*on && !outputsAllowed())
    return refuseOutputs(isQuery);
  if (*on && !device->heldOffBy(ch).isEmpty())
    return refuseHeld(isQuery, device, ch);
  if (!requestOutput(device, ch, *on))
    return refuseChannel(isQuery, device, ch);
  dev().m_sent.insert(ch, *on ? 1 : 0);
  remember(device, ch, *on);
  return {};
}

// ---------------------------------------------------------------------------
// relays: ROUTe, as on switch units (Keysight, Keithley)

QString ScpiServer::handleRoute(const Command &cmd, bool &isQuery)
{
  RelayCard *relays = dev().m_relays;
  if (!relays)
    return refuse(isQuery, -241, "Hardware missing; no relays");
  const bool close = matches(cmd.path[1], "CLOSe");
  const bool all = cmd.path.size() == 3 && !close && !cmd.query && matches(cmd.path[2], "ALL");
  if ((!close && !matches(cmd.path[1], "OPEN")) || (cmd.path.size() > 2 && !all))
    return refuse(isQuery, -113, "Undefined header");
  QList<int> list;
  if (all)   // also a hidden relay that is closed (R31-01)
  {
    for (int ch = 0; ch < relays->channelCount(); ++ch)
      if (relays->offReaches(ch))
        list << ch + 1;
  }
  else if (cmd.args.trimmed().isEmpty())
    return refuse(isQuery, -109, "Missing parameter; a channel list (@1,3)");
  else
    list = channelList(cmd.args, relays->channelCount());
  if (list.isEmpty())
  {
    isQuery = false;   // the error is queued
    return {};
  }
  if (cmd.query)
  {
    QStringList out;
    for (int n : std::as_const(list))
      out << (relays->outputOn(n - 1) == close ? QStringLiteral("1") : QStringLiteral("0"));
    return out.join(',');
  }
  if (close && m_switchesNothingOn.contains(m_client))
    return {};   // gone while its line waited
  // open is always allowed, closed only when outputs may be switched
  if (close && !outputsAllowed())
    return refuseOutputs(isQuery);
  // before the first of them is switched
  for (int n : std::as_const(list))
    if (close && !relays->heldOffBy(n - 1).isEmpty())
      return refuseHeld(isQuery, relays, n - 1);
  for (int n : std::as_const(list))
  {
    if (all)
      relays->switchOff(n - 1);
    else if (!requestOutput(relays, n - 1, close))
      return refuseChannel(isQuery, relays, n - 1);
    dev().m_sent.insert(n - 1, close ? 1 : 0);
    remember(relays, n - 1, close);
  }
  return {};
}

// ---------------------------------------------------------------------------
// electronic loads: FUNCtion, CURRent, VOLTage, RESistance, POWer, INPut

QString ScpiServer::handleLoad(const Command &cmd, bool &isQuery)
{
  ElectronicLoad *load = dev().m_load;
  using Mode = ElectronicLoad::Mode;
  QStringList rest = cmd.path;
  if (!rest.isEmpty() && matches(rest.first(), "SOURce"))
    rest.removeFirst();
  if (rest.isEmpty())
    return refuse(isQuery, -113, "Undefined header");
  const int ch = channelOf(cmd, isQuery, load->channelCount());
  if (ch < 0)
    return {};
  // SOURce[n]:INPut[:STATe] ON|OFF, as on Siglent and Rigol loads (INPut
  // alone connects the meter)
  if (matches(rest.first(), "INPut"))
  {
    if (rest.size() > 2 || (rest.size() == 2 && !matches(rest[1], "STATe")))
      return refuse(isQuery, -113, "Undefined header");
    return switchOutput(cmd, isQuery, load, ch);
  }
  // the modes by the word of their setpoint
  static const char *const words[] = { "CURRent", "VOLTage", "RESistance", "POWer" };
  static const char *const answers[] = { "CURR", "VOLT", "RES", "POW" };
  auto modeOf = [](const QString &word) -> std::optional<Mode>
  {
    for (Mode m : ElectronicLoad::kAllModes)
      if (matches(word, words[int(m)]))
        return m;
    return std::nullopt;
  };
  // [SOURce[n]:]FUNCtion CURRent|VOLTage|RESistance|POWer
  if (matches(rest.first(), "FUNCtion"))
  {
    if (rest.size() > 1)
      return refuse(isQuery, -113, "Undefined header");
    if (cmd.query)
    {
      const ElectronicLoad::ChannelState st = load->state(ch);
      if (!st.modeKnown())
        return refuse(isQuery, -230, "Data corrupt or stale; the mode of the load is not known");
      return QString::fromLatin1(answers[int(st.mode())]);
    }
    if (!outputsAllowed())
      return refuseOutputs(isQuery);
    const std::optional<Mode> mode = modeOf(cmd.args.trimmed());
    if (!mode)
      return refuse(isQuery, -224, "Illegal parameter value");
    if (!load->channel(ch).has(*mode))
      return refuse(isQuery, -241, "Hardware missing; the channel has no such mode");
    // a real load drawing: another mode only with the input off (the front asks)
    if ((!load->state(ch).modeKnown() || *mode != load->state(ch).mode()) && load->confirmOutputOn() && load->outputOn(ch))
      return refuse(isQuery, -221, "Settings conflict; switch the input off before the mode");
    if (!load->requestMode(ch, *mode))
      return refuseChannel(isQuery, load, ch);
    remember(load, ch, std::nullopt);
    dev().m_sent.insert(ch, dev().m_sent.value(ch, -1));
    return {};
  }
  // [SOURce[n]:]CURRent|VOLTage|RESistance|POWer[:LEVel][:IMMediate]
  const std::optional<Mode> mode = modeOf(rest.first());
  if (!mode)
    return refuse(isQuery, -113, "Undefined header");
  static const char *const optional[] = { "LEVel", "IMMediate" };
  int next = 0;
  for (int i = 1; i < rest.size(); ++i)
  {
    while (next < 2 && !matches(rest[i], optional[next]))
      ++next;
    if (next == 2)
      return refuse(isQuery, -113, "Undefined header");
    ++next;
  }
  const ElectronicLoad::Value what = ElectronicLoad::valueOf(*mode);
  const double lo = load->minimum(ch, what);
  const double hi = load->maximum(ch, what);
  const QString arg = cmd.args.trimmed().toUpper();
  if (cmd.query && !arg.isEmpty())
  {
    if (matches(arg, "MINimum"))
      return number(lo);
    if (matches(arg, "MAXimum"))
      return number(hi);
    return refuse(isQuery, -224, "Illegal parameter value");
  }
  if (cmd.query)
  {
    const ElectronicLoad::Setting s = load->state(ch).at(what);
    return number(std::isnan(s.value) ? s.requested : s.value);
  }
  if (!outputsAllowed())
    return refuseOutputs(isQuery);
  if (!load->canSet(ch, what))
    return refuse(isQuery, -241, "Hardware missing; the channel cannot set it");
  if (arg.isEmpty())
    return refuse(isQuery, -109, "Missing parameter");
  double value = 0;
  if (matches(arg, "MINimum"))
    value = lo;
  else if (matches(arg, "MAXimum"))
    value = hi;
  else
  {
    static const char *const units[] = { "A", "V", "OHM", "W" };
    value = scaled(arg, QLatin1String(units[int(*mode)]));
    if (std::isnan(value))
      return refuse(isQuery, -224, "Illegal parameter value");
  }
  if (value < lo - 1e-9 || value > hi + 1e-9)
    return refuse(isQuery, -222, "Data out of range");
  if (!load->requestValue(ch, what, value))
    return refuseChannel(isQuery, load, ch);
  remember(load, ch, std::nullopt);
  dev().m_sent.insert(ch, dev().m_sent.value(ch, -1));
  return {};
}

QString ScpiServer::saveRecording(const QString &name, bool raw)
{
  // it is written in the background: the window and the other clients go on,
  // this one's next command runs when the file is there
  struct Saved
  {
    bool    done = false;
    QString error;
  };
  const auto saved = std::make_shared<Saved>();
  // a client on a socket with nothing after it in the line: its next line
  // waits, without a loop of its own here. Nested loops end in turn only, a
  // short save begun first would answer after a longer one begun meanwhile
  QTcpSocket *socket = nullptr;
  for (QTcpSocket *c : std::as_const(m_clients) + m_localClients)
    if (quintptr(c) == m_client)
      socket = c;
  if (socket && m_unitsAfter == 0)
  {
    const quintptr client = m_client;
    m_saving.insert(client);
    const auto closed = std::make_shared<QMetaObject::Connection>();
    auto finish = [server = QPointer<ScpiServer>(this), socket = QPointer<QTcpSocket>(socket), client, saved,
                   closed](const QString &error)
    {
      if (std::exchange(saved->done, true))
        return;
      QObject::disconnect(*closed);
      // a client gone has left m_saving already (and its address may be another's now)
      if (!server || !socket)
        return;
      server->m_saving.remove(client);
      if (!error.isEmpty())
      {
        const QScopedValueRollback current(server->m_client, client);
        server->pushError(error.section(',', 0, 0).toInt(), error.section(',', 1));
      }
      QTimer::singleShot(0, socket, [server, socket] {
        if (server && socket)
          server->onReadyRead(socket);
      });
    };
    // the device may close while it is written
    *closed = connect(&dev(), &QObject::destroyed, socket, [finish] { finish(QStringLiteral("-241,Hardware missing; the device was closed")); });
    dev().m_sources.saveRecording(name, raw, finish);
    return {};
  }
  QEventLoop loop;
  // the device may close while we wait: it is not touched afterwards
  connect(&dev(), &QObject::destroyed, &loop, &QEventLoop::quit);
  const auto save = dev().m_sources.saveRecording;
  save(name, raw, [saved, waiting = QPointer<QEventLoop>(&loop)](const QString &error)
  {
    saved->done = true;
    saved->error = error;
    if (waiting)
      waiting->quit();
  });
  if (!saved->done)
  {
    // another client's lines run meanwhile and set m_client; the error is this one's
    const quintptr client = m_client;
    loop.exec();
    m_client = client;
  }
  return saved->done ? saved->error : QStringLiteral("-241,Hardware missing; the device was closed");
}

QList<int> ScpiServer::onAhead(const QStringList &units)
{
  // "*OPC?;:OUTPut1 ON;:OUTPut2 ON;*OPC?": those two are waited for (R36-11),
  // what comes behind the next *OPC? by that one
  static const QRegularExpression on("^:?(?:SOUR(?:ce)?(\\d*):)?(?:OUTP(?:ut)?|INP(?:ut)?)(\\d*)(?::STAT(?:e)?)?\\s+(?:ON|1)$",
                                     QRegularExpression::CaseInsensitiveOption);
  QList<int> channels;
  for (const QString &unit : units)
  {
    if (!channels.isEmpty() && unit.trimmed().compare("*OPC?", Qt::CaseInsensitive) == 0)
      break;
    if (const QRegularExpressionMatch m = on.match(unit.trimmed()); m.hasMatch())
      if (const int ch = qMax(1, qMax(m.captured(1).toInt(), m.captured(2).toInt())) - 1; !channels.contains(ch))
        channels << ch;
  }
  return channels;
}

void ScpiServer::waitForReading()
{
  // just connected, or back after it was away: what it puts out is read
  // first, and until then no output goes on
  const QPointer<OutputDevice> device = dev().outputDevice();
  if (!device)
    return;
  // the channels switched on next, else those set before, else all
  QList<int> channels;
  const QMap<int, int> &sent = dev().m_sent;
  for (int ch : std::as_const(m_onAhead))
    if (ch < device->channelCount())
      channels << ch;
  if (channels.isEmpty() && sent.isEmpty())
    channels = device->shownChannels();
  else if (channels.isEmpty())
    for (auto it = sent.cbegin(); it != sent.cend(); ++it)
      if (it.value() != 0)   // an off needs no setpoints
        channels << it.key();
  if (channels.isEmpty())
    return;
  auto reads = [&]
  {
    return device && std::any_of(channels.cbegin(), channels.cend(), [&](int ch)
                                 { return device->isConnected(ch) && device->reading(ch) == OutputDevice::Reading::Waiting; });
  };
  const quintptr client = m_client;
  const int waitedBefore = m_readingWaitedMs.value(client);   // all of one line together
  if (!reads() || waitedBefore >= kReadingAtMostMs)
    return;
  device->readSoon(channels.first());
  const bool leaving = m_leaving.contains(client);
  QEventLoop loop;
  QTimer look;
  QElapsedTimer waited;
  waited.start();
  connect(&look, &QTimer::timeout, &loop, [&]
  {
    if (!reads() || waited.hasExpired(kReadingAtMostMs - waitedBefore))
      loop.quit();
  });
  look.start(kOffLookMs);
  // another client's lines run meanwhile and set m_client, m_onAhead, m_unitsAfter
  const QScopedValueRollback ahead(m_onAhead);
  const QScopedValueRollback after(m_unitsAfter);
  loop.exec();
  m_client = client;
  m_readingWaitedMs[client] = reads() ? kReadingAtMostMs : waitedBefore + int(waited.elapsed());
  leftWhileWaiting(client, leaving);
}

void ScpiServer::waitForOutputs()
{
  waitForReading();
  ScpiDevice &d = dev();
  // what is waited for, of a supply or a generator; either may close while
  // we wait, d is not touched afterwards (the device may go meanwhile)
  const QPointer<PowerSupply> supply = d.m_supply;
  const QPointer<FunctionGenerator> generator = supply ? nullptr : d.m_generator.data();
  const QPointer<ElectronicLoad> load = supply || generator ? nullptr : d.m_load.data();
  const QPointer<RelayCard> relays = supply || generator || load ? nullptr : d.m_relays.data();
  const QMap<int, int> sent = d.m_sent;
  d.m_sent.clear();
  const QPointer<OutputDevice> device = d.outputDevice();
  if (!device || sent.isEmpty())
    return;
  struct Channel
  {
    bool pending = false, failed = false, output = false, connected = true;
    QString error, name;
  };
  auto channel = [&](int ch)
  {
    Channel c;
    if (supply)
    {
      const PowerSupply::ChannelState st = supply->state(ch);
      for (const PowerSupply::Value v : { PowerSupply::Value::Voltage, PowerSupply::Value::Current })
      {
        const PowerSupply::Setting &s = st.at(v);
        c.pending = c.pending || s.state == PowerSupply::SetState::Pending;
        if (s.state == PowerSupply::SetState::Failed && !c.failed)
        {
          c.failed = true;
          c.error = s.error;
        }
      }
      c.output = st.output;
      c.connected = st.connected;
      c.name = supply->channel(ch).name;
    }
    else if (generator)
    {
      const FunctionGenerator::ChannelState st = generator->state(ch);
      c.pending = st.setState == FunctionGenerator::SetState::Pending;
      c.failed = st.setState == FunctionGenerator::SetState::Failed;
      c.output = st.output;
      c.connected = st.connected;
      c.error = st.error;
      c.name = generator->channel(ch).name;
    }
    else if (load)
    {
      const ElectronicLoad::ChannelState st = load->state(ch);
      for (const ElectronicLoad::Value v : ElectronicLoad::kAllValues)
      {
        const ElectronicLoad::Setting &s = st.at(v);
        c.pending = c.pending || s.state == ElectronicLoad::SetState::Pending;
        if (s.state == ElectronicLoad::SetState::Failed && !c.failed)
        {
          c.failed = true;
          c.error = s.error;
        }
      }
      c.output = st.output;
      c.connected = st.connected;
      c.name = load->channel(ch).name;
    }
    else if (relays)
    {
      const RelayCard::ChannelState st = relays->state(ch);
      c.pending = st.relay.state == RelayCard::SetState::Pending;
      c.failed = st.relay.state == RelayCard::SetState::Failed;
      c.output = st.output;
      c.connected = st.connected;
      c.error = st.relay.error;
      c.name = relays->name(ch);
    }
    return c;
  };
  auto done = [&]
  {
    for (auto it = sent.cbegin(); it != sent.cend(); ++it)
    {
      const Channel c = channel(it.key());
      if (c.pending || (it.value() >= 0 && c.output != (it.value() == 1) && c.connected))
        return false;
    }
    return true;
  };
  if (!done())
  {
    // a pending request fails by itself after confirmTimeout(); the output
    // has no such state, so wait as long, and a little more
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    connect(device, &OutputDevice::stateChanged, &loop, [&] { if (done()) loop.quit(); });
    connect(device, &QObject::destroyed, &loop, &QEventLoop::quit);
    timeout.start(device->confirmTimeout() + 500);
    // another client's lines run meanwhile and set m_client; the errors below are this one's
    const quintptr client = m_client;
    const bool leaving = m_leaving.contains(client);
    loop.exec();
    m_client = client;
    leftWhileWaiting(client, leaving);
    if (!device)
    {
      pushError(-241, "Hardware missing; the device was closed");
      return;
    }
  }
  for (auto it = sent.cbegin(); it != sent.cend(); ++it)
  {
    const Channel c = channel(it.key());
    if (c.failed)
      pushError(-240, QString("Hardware error; %1: %2").arg(c.name, c.error));
    else if (it.value() >= 0 && c.output != (it.value() == 1))
      pushError(-240, QString("Hardware error; %1: the output did not switch").arg(c.name));
  }
}

void ScpiServer::waitForAllOff()
{
  if (!m_askedAllOff.remove(m_client))
    return;
  // asked each time: a device may close while we wait
  auto pending = [this]
  {
    QStringList names;
    for (const auto &d : std::as_const(m_devices))
      if (const OutputDevice *device = d ? d->outputDevice() : nullptr; device && device->offPending())
        names << d->name();
    return names;
  };
  if (!pending().isEmpty())
  {
    QEventLoop loop;
    QTimer look, timeout;
    connect(&look, &QTimer::timeout, &loop, [&] { if (pending().isEmpty()) loop.quit(); });
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.setSingleShot(true);
    look.start(20);
    timeout.start(kAllOffMs);
    // another client's lines run meanwhile and set m_client; the errors below are this one's
    const quintptr client = m_client;
    loop.exec();
    m_client = client;
  }
  for (const QString &name : pending())
    pushError(-240, QString("Hardware error; %1 has not confirmed that its outputs are off").arg(name));
}

// ---------------------------------------------------------------------------
// function generators: FREQuency, FUNCtion, VOLTage[:OFFSet], OUTPut

namespace
{
/// "1.5", "1.5 kHz", "2MHZ", "0.5 VPP" -> the number in base units; NaN
/// when it is none. @p units: the unit words allowed, upper case.
double numberWithUnit(QString arg, const QStringList &units)
{
  arg = arg.trimmed().toUpper();
  double scale = 1;
  for (const QString &u : units)
    if (arg.endsWith(u))
    {
      arg.chop(u.size());
      if (u == "HZ" || u == "V" || u == "VPP")
      {
        // a prefix before Hz: k, M (SCPI spells mHz MAHZ, rarely used)
        if (arg.endsWith("K"))
          scale = 1e3, arg.chop(1);
        else if (arg.endsWith("M"))
          scale = u == "HZ" ? 1e6 : 1e-3, arg.chop(1);
      }
      break;
    }
  bool ok = false;
  const double v = arg.trimmed().toDouble(&ok);
  return ok && std::isfinite(v) ? v * scale : qQNaN();
}
} // namespace

QString ScpiServer::handleGenerator(const Command &cmd, bool &isQuery)
{
  using Gen = FunctionGenerator;
  FunctionGenerator *gen = dev().m_generator;
  QStringList rest = cmd.path;
  if (matches(rest.first(), "SOURce"))
    rest.removeFirst();
  if (rest.isEmpty())
    return refuse(isQuery, -113, "Undefined header");
  const int ch = channelOf(cmd, isQuery, gen->channelCount());
  if (ch < 0)
    return {};
  const Gen::ChannelState st = gen->state(ch);
  const QString node = rest.first();

  // FUNCtion[:SHAPe] SINusoid|SQUare|RAMP|PULSe|<a shape of the device>
  if (matches(node, "FUNCtion") && (rest.size() == 1 || (rest.size() == 2 && matches(rest[1], "SHAPe"))))
  {
    static const struct { const char *scpi; Gen::Shape shape; } shapes[] = {
      { "SINusoid", Gen::Shape::Sine }, { "SQUare", Gen::Shape::Square },
      { "RAMP", Gen::Shape::Ramp }, { "PULSe", Gen::Shape::Pulse } };
    if (cmd.query)
    {
      if (st.shape == Gen::Shape::Arbitrary)
        return quoted(st.arbitrary);
      for (const auto &s : shapes)
        if (s.shape == st.shape)
        {
          QString shortForm = QString::fromLatin1(s.scpi);   // the upper case letters: SIN, SQU, RAMP, PULS
          static const QRegularExpression kLower(QStringLiteral("[a-z]"));
          shortForm.remove(kLower);
          return shortForm;
        }
      return {};
    }
    if (!outputsAllowed())
      return refuseOutputs(isQuery);
    const QString arg = unquote(cmd.args.trimmed());
    if (arg.isEmpty())
      return refuse(isQuery, -109, "Missing parameter");
    std::optional<Gen::Shape> shape;
    QString arbitrary;
    for (const auto &s : shapes)
      if (matches(arg.toUpper(), s.scpi) || (s.shape == Gen::Shape::Sine && arg.toUpper() == "SINE"))
        shape = s.shape;
    if (!shape)
      for (const QString &name : gen->channel(ch).arbitrary)
        if (name.compare(arg, Qt::CaseInsensitive) == 0)
        {
          shape = Gen::Shape::Arbitrary;
          arbitrary = name;
        }
    if (!shape || (*shape != Gen::Shape::Arbitrary && !gen->channel(ch).shapes.contains(*shape)))
      return refuse(isQuery, -224, "Illegal parameter value");
    if (!gen->requestShape(ch, *shape, arbitrary))
      return refuseChannel(isQuery, gen, ch);
    remember(gen, ch, std::nullopt);
    dev().m_sent.insert(ch, dev().m_sent.value(ch, -1));
    return {};
  }

  // FREQuency[:CW|:FIXed], VOLTage[:LEVel][:IMMediate][:AMPLitude] (Vpp),
  // VOLTage[:LEVel][:IMMediate]:OFFSet
  std::optional<Gen::Value> value;
  if (matches(node, "FREQuency") && (rest.size() == 1 || (rest.size() == 2 && (matches(rest[1], "CW") || matches(rest[1], "FIXed")))))
    value = Gen::Value::Frequency;
  else if (matches(node, "VOLTage"))
  {
    static const char *const optional[] = { "LEVel", "IMMediate", "AMPLitude" };
    value = Gen::Value::Amplitude;
    int next = 0;
    for (int i = 1; i < rest.size() && value; ++i)
    {
      if (i == rest.size() - 1 && matches(rest[i], "OFFSet") && value == Gen::Value::Amplitude)
      {
        value = Gen::Value::Offset;
        continue;
      }
      while (next < 3 && !matches(rest[i], optional[next]))
        ++next;
      if (next == 3)
        value.reset();
      ++next;
    }
  }
  if (!value)
    return refuse(isQuery, -113, "Undefined header");
  if (cmd.query && !cmd.args.trimmed().isEmpty())
  {
    // FREQ? MIN|MAX and the like: the limits a value may have
    const QString arg = cmd.args.trimmed();
    if (matches(arg, "MINimum"))
      return number(gen->minimum(ch, *value));
    if (matches(arg, "MAXimum"))
      return number(gen->maximum(ch, *value));
    return refuse(isQuery, -224, "Illegal parameter value");
  }
  if (cmd.query)
  {
    const double v = st.get(*value);
    return number(std::isnan(v) ? st.requested[size_t(*value)] : v);
  }
  if (!outputsAllowed())
    return refuseOutputs(isQuery);
  const QString arg = cmd.args.trimmed().toUpper();
  if (arg.isEmpty())
    return refuse(isQuery, -109, "Missing parameter");
  // the limits of the device, of the shape and of the channel's settings
  // (amplitude and offset leave room for each other): beyond them refused
  const double lo = gen->minimum(ch, *value), hi = gen->maximum(ch, *value);
  double v = 0;
  if (matches(arg, "MINimum"))
    v = lo;
  else if (matches(arg, "MAXimum"))
    v = hi;
  else
  {
    v = numberWithUnit(arg, *value == Gen::Value::Frequency ? QStringList{ "HZ" } : QStringList{ "VPP", "V" });
    if (std::isnan(v))
      return refuse(isQuery, -224, "Illegal parameter value");
  }
  if (v < lo - 1e-9 * qMax(1.0, std::abs(lo)) || v > hi + 1e-9 * qMax(1.0, std::abs(hi)))
    return refuse(isQuery, -222, "Data out of range");
  if (!gen->requestValue(ch, *value, v))
    return refuseChannel(isQuery, gen, ch);
  remember(gen, ch, std::nullopt);
  dev().m_sent.insert(ch, dev().m_sent.value(ch, -1));
  return {};
}

// ---------------------------------------------------------------------------
// remote control: who switched what on

void ScpiServer::remember(QObject *device, int ch, std::optional<bool> on)
{
  if (m_client == 0)
    return;   // process() without a connection (a test, the MCP bridge's own calls)
  const bool before = m_remote.contains(m_client);
  Remote &r = m_remote[m_client];
  if (on.has_value())
  {
    const QPair<QPointer<QObject>, int> key(device, ch);
    r.on.removeAll(key);
    if (*on)
      r.on << key;
    if (const auto *out = qobject_cast<OutputDevice *>(device))
      connect(out, &OutputDevice::onRequested, this, &ScpiServer::onAsked, Qt::UniqueConnection);
  }
  if (!before)
    Q_EMIT remoteClientsChanged(remoteClients());
}

bool ScpiServer::requestOutput(OutputDevice *device, int ch, bool on)
{
  const QScopedValueRollback asks(m_clientAsks, true);
  return device->requestOutput(ch, on);
}

void ScpiServer::onAsked(int ch)
{
  const auto *device = qobject_cast<OutputDevice *>(sender());
  // on already and nobody switched it off: it stays the client's
  if (m_clientAsks || !device || (device->outputOn(ch) && !device->offPendingChannels().contains(ch)))
    return;
  const QPair<QPointer<QObject>, int> key(sender(), ch);
  for (Remote &r : m_remote)
    r.on.removeAll(key);
}

void ScpiServer::clientGone(quintptr client)
{
  bool holds = false;
  if (m_inMessage.contains(client))
  {
    m_goneInMessage.insert(client);
    holds = m_remote.value(client).hold;
    if (!holds)
      m_switchesNothingOn.insert(client);
  }
  m_errors.remove(client);
  m_tokenOf.remove(client);
  m_leaving.remove(client);
  m_askedAllOff.remove(client);
  outputsOffOf(client);
  if (holds)   // also for what the rest of its message switches
    m_remote[client].hold = true;
}

void ScpiServer::releaseOutputs()
{
  revokeOutputs();
  m_outputControl = false;
  for (const quintptr client : m_remote.keys())
    outputsOffOf(client);
}

void ScpiServer::tellWhenOff(const QList<std::pair<QPointer<OutputDevice>, int>> &outputs)
{
  // "off" can be said of all or of none; one it cannot be said of (closed,
  // never confirms, on again) does not end the wait for the others: one of
  // them that stays silent is late all the same
  auto sayable = std::make_shared<bool>(true);
  auto pending = [outputs, sayable]
  {
    bool waits = false;
    for (const auto &[device, ch] : outputs)
      if (device && device->offPendingChannels().contains(ch))
        waits = true;
      else if (!device || device->outputOn(ch))
        *sayable = false;
    return waits;
  };
  for (const auto &[device, ch] : outputs)
    if (!device->confirmsOff())
      *sayable = false;
  auto tell = [this, sayable, count = int(outputs.size())]
  {
    if (*sayable)
      Q_EMIT remoteOutputsOff(count);
  };
  if (!pending())   // a simulated one at once
    return tell();
  auto *timer = new QTimer(this);
  // asked on again: it is not pending any more and may not read as on yet
  for (const auto &[device, ch] : outputs)
    if (device)
      connect(device, &OutputDevice::onRequested, timer, [sayable, ch = ch](int on)
      {
        if (on == ch)
          *sayable = false;
      });
  connect(timer, &QTimer::timeout, this, [this, timer, pending, tell, left = kOffConfirmMs / kOffLookMs]() mutable
  {
    const bool waits = pending();
    if (waits)
      --left;
    if (waits && left > 0)
      return;
    timer->stop();
    timer->deleteLater();
    if (waits)
      Q_EMIT remoteOutputsLate();
    else
      tell();
  });
  timer->start(kOffLookMs);
}

void ScpiServer::outputsOffOf(quintptr client)
{
  if (!m_remote.contains(client))
    return;
  const Remote r = m_remote.take(client);
  QList<std::pair<QPointer<OutputDevice>, int>> off;
  if (!r.hold)
    for (const auto &[device, ch] : r.on)
    {
      // off is always allowed, as the emergency off; also when it does not
      // read back as on yet: the "on" may still be on its way (R26-04)
      if (auto *out = qobject_cast<OutputDevice *>(device.data()))
      {
        out->switchOff(ch);
        off << std::pair{ QPointer<OutputDevice>(out), ch };
      }
    }
  Q_EMIT remoteClientsChanged(remoteClients());
  if (off.isEmpty())
    return;
  Q_EMIT remoteOutputsGoing(int(off.size()));
  tellWhenOff(off);
}

QString ScpiServer::defineAlarm(const Command &cmd, bool &isQuery)
{
  const ScpiDevice::Sources &src = dev().m_sources;
  if (!src.alarmDefinitions || !src.defineAlarm)
    return refuse(isQuery, -241, "Hardware missing");
  if (isQuery)
  {
    const QJsonArray all = src.alarmDefinitions();
    const QString name = unquote(cmd.args.trimmed());
    if (name.isEmpty())
      return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
    for (const QJsonValue &a : all)
      if (a.toObject().value("name").toString() == name)
        return QString::fromUtf8(QJsonDocument(a.toObject()).toJson(QJsonDocument::Compact));
    return refuse(isQuery, -224, "Illegal parameter value; no such alarm");
  }
  QJsonParseError parsed;
  const QJsonDocument doc = QJsonDocument::fromJson(cmd.args.trimmed().toUtf8(), &parsed);
  if (parsed.error != QJsonParseError::NoError || !doc.isObject())
    return refuse(isQuery, -224, "Illegal parameter value; one alarm as a JSON object");
  if (doc.object().value("name").toString().trimmed().isEmpty())
    return refuse(isQuery, -224, "Illegal parameter value; the alarm needs a name");
  // an alarm that switches an output only from a client that may switch
  const QString error = src.defineAlarm(doc.object(), outputsAllowed());
  if (!error.isEmpty())
    pushError(error.section(',', 0, 0).toInt(), error.section(',', 1));
  return {};
}
