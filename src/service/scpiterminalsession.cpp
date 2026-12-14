// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpiterminalsession.h"

#include "device/instrument/instrumentaddress.h"
#include "device/instrument/instrumentdevice.h"
#include "device/meterconnection.h"
#include "device/scpi/scpi.h"

#include <QRegularExpression>

#include <utility>

namespace
{
const QString kErrorQuery = QStringLiteral("SYST:ERR?");
}   // namespace

ScpiTerminalSession::ScpiTerminalSession(QObject *parent)
  : QObject(parent)
{
  m_timer.setSingleShot(true);
  connect(&m_timer, &QTimer::timeout, this, &ScpiTerminalSession::onTimeout);
}

ScpiTerminalSession::~ScpiTerminalSession()
{
  close();
}

bool ScpiTerminalSession::open(const QString &entry)
{
  close();
  m_error.clear();
  if (!InstrumentAddress::isInstrument(entry))
  {
    m_error = tr("Not an instrument address: %1").arg(entry);
    return false;
  }
  auto *device = new InstrumentDevice(entry, this);
  if (!device->open(QIODevice::ReadWrite))
  {
    m_error = device->errorString();
    delete device;
    return false;
  }
  m_device = device;
  m_entry = entry;
  connect(device, &InstrumentDevice::readyRead, this, &ScpiTerminalSession::onReadyRead);
  connect(device, &InstrumentDevice::finished, this, [this]
  {
    const QString why = m_device ? m_device->errorString() : QString();
    close();
    m_error = why;
    Q_EMIT failed(why);
  });
  return true;
}

bool ScpiTerminalSession::attach(MeterConnection *connection, const QString &name)
{
  close();
  m_error.clear();
  if (!connection || !connection->hasScpiTerminal())
  {
    m_error = tr("%1 speaks no SCPI").arg(name);
    return false;
  }
  if (!connection->isOpen())
  {
    m_error = tr("%1 is not connected").arg(name);
    return false;
  }
  m_connection = connection;
  m_entry = name;
  connect(connection, &MeterConnection::terminalAnswer, this, [this](quint64 tag, const QByteArray &answer)
  {
    if (tag == m_tag && !m_current.isEmpty())
      onAnswer(answer);
  });
  connect(connection, &MeterConnection::terminalNoAnswer, this, [this](quint64 tag)
  {
    if (tag == m_tag && !m_current.isEmpty())
      onTimeout();
  });
  connect(connection, &MeterConnection::linkStateChanged, this, [this](MeterConnection::LinkState state)
  {
    if (state == MeterConnection::LinkState::Connected || !m_connection || m_connection->isOpen())
      return;
    const QString why = tr("%1 was disconnected").arg(m_entry);
    close();
    m_error = why;
    Q_EMIT failed(why);
  });
  connect(connection, &QObject::destroyed, this, [this]
  {
    const QString why = tr("%1 was closed").arg(m_entry);
    m_connection = nullptr;
    close();
    m_error = why;
    Q_EMIT failed(why);
  });
  return true;
}

void ScpiTerminalSession::close()
{
  m_timer.stop();
  m_queue.clear();
  m_current.clear();
  m_errorFor.clear();
  m_isCommand = false;
  m_buffer.clear();
  if (m_device)
  {
    m_device->disconnect(this);
    m_device->close();
    m_device->deleteLater();
    m_device = nullptr;
  }
  if (m_connection)
  {
    m_connection->disconnect(this);
    m_connection = nullptr;
  }
}

bool ScpiTerminalSession::isOpen() const
{
  return (m_device && m_device->isOpen()) || (m_connection && m_connection->isOpen());
}

void ScpiTerminalSession::send(const QString &line)
{
  const QString text = line.trimmed();
  if (text.isEmpty() || !isOpen())
    return;
  m_queue.enqueue(text);
  if (m_current.isEmpty())
    next();
}

void ScpiTerminalSession::transmit(const QString &line)
{
  m_buffer.clear();
  if (m_connection)
  {
    // between the device's own questions; a command gets "*OPC?" for an answer
    m_tag = MeterConnection::nextScpiTag();
    m_connection->queueScpiTerminal(line.toUtf8(), m_tag);
    m_timer.start(kDeviceTimeoutMs);
  }
  else
  {
    m_device->write(line.toUtf8() + '\n');
    m_timer.start(kAnswerTimeoutMs);
  }
}

void ScpiTerminalSession::next()
{
  while (m_current.isEmpty() && !m_queue.isEmpty() && isOpen())
  {
    const QString line = m_queue.dequeue();
    const bool query = Scpi::isQuery(line.toUtf8());
    // on a link of its own a command and its SYST:ERR? go in one message:
    // InstrumentDevice drops a question written while two are on their way
    const bool askErrors = !query && !m_connection && m_errorCheck;
    transmit(askErrors ? line + QLatin1Char('\n') + kErrorQuery : line);
    Q_EMIT sent(line);
    m_clock.start();
    if (query || m_connection)
    {
      m_current = line;
      m_isCommand = !query;
    }
    else if (askErrors)
    {
      // a command: its errors are the answer to wait for
      m_current = kErrorQuery;
      m_errorFor = line;
    }
    else
      m_timer.stop();
  }
  if (m_current.isEmpty() && m_queue.isEmpty())
    Q_EMIT idle();
}

void ScpiTerminalSession::onReadyRead()
{
  m_buffer += m_device->readAll();
  // InstrumentDevice hands over one answer at a time, ending with LF
  if (!m_buffer.endsWith('\n') || m_current.isEmpty())
    return;
  const QByteArray answer = m_buffer;
  m_buffer.clear();
  onAnswer(answer);
}

void ScpiTerminalSession::onAnswer(QByteArray answer)
{
  while (answer.endsWith('\n') || answer.endsWith('\r'))
    answer.chop(1);
  m_timer.stop();
  const QString line = m_current;
  const bool command = std::exchange(m_isCommand, false);
  m_current.clear();
  if (!m_errorFor.isEmpty())
  {
    const QString errorLine = std::exchange(m_errorFor, QString());
    const QString text = QString::fromUtf8(answer).trimmed();
    if (!text.startsWith(QLatin1Char('0')) && !text.startsWith(QLatin1String("+0")))
      Q_EMIT instrumentError(errorLine, text);
  }
  else
  {
    if (!command)   // a command's answer is its "*OPC?"
      Q_EMIT answered(line, answer, m_clock.elapsed());
    if (m_errorCheck && isOpen())
    {
      m_current = kErrorQuery;
      m_errorFor = line;
      transmit(kErrorQuery);
      return;
    }
  }
  next();
}

void ScpiTerminalSession::onTimeout()
{
  m_timer.stop();
  const QString line = m_isCommand ? m_current + QStringLiteral(" (*OPC?)") : m_current;
  m_current.clear();
  m_errorFor.clear();
  m_isCommand = false;
  m_buffer.clear();
  Q_EMIT noAnswer(line);
  next();
}

bool ScpiTerminalSession::switchesOutputOn(const QString &line)
{
  // OUTP[ut][n][:STAT[e]] ON|1, also behind :SOUR[ce]n: or INST:..;, several commands split at ';'
  static const QRegularExpression re(QStringLiteral(R"((^|;|:)\s*OUTP(UT)?\d*(:STAT(E)?)?\s+(ON|1)\s*($|;))"),
                                     QRegularExpression::CaseInsensitiveOption);
  return re.match(line.trimmed()).hasMatch();
}
