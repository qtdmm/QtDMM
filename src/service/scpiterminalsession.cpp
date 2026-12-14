// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpiterminalsession.h"

#include "device/instrument/instrumentaddress.h"
#include "device/instrument/instrumentdevice.h"
#include "device/scpi/scpi.h"

#include <QRegularExpression>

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

void ScpiTerminalSession::close()
{
  m_timer.stop();
  m_queue.clear();
  m_current.clear();
  m_errorFor.clear();
  m_buffer.clear();
  if (m_device)
  {
    m_device->disconnect(this);
    m_device->close();
    m_device->deleteLater();
    m_device = nullptr;
  }
}

bool ScpiTerminalSession::isOpen() const
{
  return m_device && m_device->isOpen();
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

void ScpiTerminalSession::next()
{
  while (m_current.isEmpty() && !m_queue.isEmpty() && isOpen())
  {
    const QString line = m_queue.dequeue();
    const bool query = Scpi::isQuery(line.toUtf8());
    m_buffer.clear();
    // a command and its SYST:ERR? in one message: InstrumentDevice drops a
    // question written while two messages are still on their way
    const bool askErrors = !query && m_errorCheck;
    m_device->write(line.toUtf8() + '\n' + (askErrors ? kErrorQuery.toUtf8() + '\n' : QByteArray()));
    Q_EMIT sent(line);
    m_clock.start();
    if (query)
    {
      m_current = line;
      m_timer.start(kAnswerTimeoutMs);
    }
    else if (askErrors)
    {
      // a command: its errors are the answer to wait for
      m_current = kErrorQuery;
      m_errorFor = line;
      m_timer.start(kAnswerTimeoutMs);
    }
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
  QByteArray answer = m_buffer;
  m_buffer.clear();
  while (answer.endsWith('\n') || answer.endsWith('\r'))
    answer.chop(1);
  m_timer.stop();
  const QString line = m_current;
  m_current.clear();
  if (!m_errorFor.isEmpty())
  {
    const QString errorLine = m_errorFor;
    m_errorFor.clear();
    const QString text = QString::fromUtf8(answer).trimmed();
    if (!text.startsWith(QLatin1Char('0')) && !text.startsWith(QLatin1String("+0")))
      Q_EMIT instrumentError(errorLine, text);
  }
  else
  {
    Q_EMIT answered(line, answer, m_clock.elapsed());
    if (m_errorCheck && isOpen())
    {
      m_current = kErrorQuery;
      m_errorFor = line;
      m_device->write(kErrorQuery.toUtf8() + '\n');
      m_timer.start(kAnswerTimeoutMs);
      return;
    }
  }
  next();
}

void ScpiTerminalSession::onTimeout()
{
  const QString line = m_current;
  m_current.clear();
  m_errorFor.clear();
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
