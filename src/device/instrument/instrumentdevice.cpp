// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/instrumentdevice.h"
#include "device/scpi/scpi.h"

#include "device/instrument/hisliplink.h"
#include "device/instrument/tcprawlink.h"
#include "device/instrument/vxi11link.h"
#include "device/transports/usbtmc.h"

#include <QCoreApplication>
#include <QHash>
#include <QLoggingCategory>
#include <QScopedValueRollback>

#include <algorithm>

Q_LOGGING_CATEGORY(lcInstrument, "qtdmm.instrument", QtWarningMsg)

namespace
{
/// The error last logged per address: reconnecting to an instrument that
/// is off fails every few seconds, the log says it once
QHash<QString, QString> &loggedErrors()
{
  static QHash<QString, QString> errors;
  return errors;
}

/// The link the address asks for; nullptr and @p error when there is none
std::unique_ptr<InstrumentLink> openLink(const InstrumentAddress &address, QString *error)
{
  switch (address.kind)
  {
    case InstrumentAddress::Kind::UsbPath:
    case InstrumentAddress::Kind::UsbIds:
      return UsbTmc::openLink(address.path, InstrumentDevice::kTimeoutMs, error);
    case InstrumentAddress::Kind::Socket:
      return std::make_unique<TcpRawLink>(address.host, address.port, InstrumentDevice::kTimeoutMs);
    case InstrumentAddress::Kind::Vxi11:
      return std::make_unique<Vxi11Link>(address.host, address.name, InstrumentDevice::kTimeoutMs);
    case InstrumentAddress::Kind::Hislip:
      return std::make_unique<HislipLink>(address.host, address.port, address.name, InstrumentDevice::kTimeoutMs);
    case InstrumentAddress::Kind::None:
      break;
  }
  *error = QCoreApplication::translate("InstrumentDevice", "Not an instrument: %1").arg(address.text());
  return nullptr;
}
}   // namespace

// ---------------------------------------------------------------- worker

InstrumentWorker::InstrumentWorker(std::unique_ptr<InstrumentLink> link) : m_link(std::move(link))
{
  // closed between two messages: said at once, not only at the next one. A
  // reading held back meanwhile (FrameReader) must not come after it. During
  // a message its write or read says it
  m_link->setLost([this](const QString &why)
  {
    if (!m_busy && m_link)
      Q_EMIT failed(why);
  });
}

InstrumentWorker::~InstrumentWorker() = default;

void InstrumentWorker::closeLink()
{
  m_link.reset();
}

void InstrumentWorker::send(const QByteArray &message, quint64 question)
{
  struct Done
  {
    std::atomic<int> &count;
    ~Done() { --count; }
  } done { pending };
  const QList<QByteArray> parts = message.split('\n');
  const bool questionsOnly = std::all_of(parts.cbegin(), parts.cend(),
                                         [](const QByteArray &l) { return l.trimmed().isEmpty() || Scpi::isQuery(l.trimmed()); });
  // given up meanwhile, nobody waits for it
  if (questionsOnly && question < latest.load())
    return;
  // a link that waits in an event loop of its own (TcpRawLink connecting)
  // runs the next queued message inside this one: a question is dropped
  // (the FrameReader asks again), a command written after it - nobody
  // sends it again, and its hurry() would stay (R26-20)
  if (m_busy)
  {
    if (!questionsOnly)
      m_later << qMakePair(message, question);
    return;
  }
  const QScopedValueRollback busy(m_busy, true);
  if (writeMessage(parts, questionsOnly, question))
    while (!m_later.isEmpty())
    {
      const auto [next, number] = m_later.takeFirst();
      if (!writeMessage(next.split('\n'), false, number))
        break;
    }
  m_later.clear();
}

bool InstrumentWorker::writeMessage(const QList<QByteArray> &parts, bool questionsOnly, quint64 question)
{
  // questions only, a command behind them: dropped, asked again later
  if (m_hurry.load() && questionsOnly)
    return true;
  for (const QByteArray &part : parts)
  {
    const QByteArray line = part.trimmed();
    if (line.isEmpty())
      continue;
    if (m_stop.load())
      return false;
    if (!Scpi::isQuery(line))
    {
      // the command that hurried is here: reads wait again
      m_hurry.store(false);
      m_cut.store(m_stop.load());
    }
    if (!m_link->write(line, m_stop))
    {
      Q_EMIT failed(m_link->error());
      return false;
    }
    // a command has no answer, and a read would wait for one; a "?" in a string asks nothing
    if (!Scpi::isQuery(line))
      continue;
    bool gone = false;
    QByteArray bytes = m_link->read(&gone, m_cut);
    if (gone)
    {
      Q_EMIT failed(m_link->error());
      return false;
    }
    if (bytes.isEmpty())
    {
      // no answer within the timeout: asked again later
      m_link->noAnswer();
      continue;
    }
    if (!bytes.endsWith('\n'))
      bytes.append('\n');
    Q_EMIT answer(bytes, question);
  }
  return true;
}

// ---------------------------------------------------------------- device

InstrumentDevice::InstrumentDevice(const QString &entry, QObject *parent)
  : BufferedDevice(parent), m_address(InstrumentAddress::parse(entry))
{
}

InstrumentDevice::~InstrumentDevice()
{
  close();
}

bool InstrumentDevice::open(OpenMode mode)
{
  if (m_isOpen)
    return true;
  QString error;
  std::unique_ptr<InstrumentLink> link = openLink(m_address, &error);
  if (!link)
  {
    setErrorString(error);
    return false;
  }
  clearBuffer();
  m_underWay.clear();
  m_thread = new QThread(this);
  m_worker = new InstrumentWorker(std::move(link));
  m_worker->moveToThread(m_thread);
  connect(this, &InstrumentDevice::sendRequested, m_worker, &InstrumentWorker::send, Qt::QueuedConnection);
  connect(m_worker, &InstrumentWorker::answer, this, &InstrumentDevice::onAnswer, Qt::QueuedConnection);
  connect(m_worker, &InstrumentWorker::failed, this, &InstrumentDevice::onFailed, Qt::QueuedConnection);
  // the link goes in the thread it was used in: it says goodbye (Vxi11Link)
  connect(m_thread, &QThread::finished, m_worker, &InstrumentWorker::closeLink, Qt::DirectConnection);
  m_thread->start();
  m_isOpen = true;
  return QIODevice::open(mode);
}

void InstrumentDevice::close()
{
  const bool wasOpen = m_isOpen;
  m_isOpen = false;
  stopWorker();
  clearBuffer();
  if (wasOpen)
    QIODevice::close();
}

void InstrumentDevice::stopWorker()
{
  if (!m_thread)
    return;
  m_worker->stop();
  m_thread->quit();
  // a link's read ends within its timeout
  if (m_thread->wait(kTimeoutMs + 2000))
  {
    delete m_worker;
    delete m_thread;
  }
  else
  {
    // should not happen; a leaked thread rather than a crash in it
    qCWarning(lcInstrument) << "instrument: worker thread did not stop";
    m_thread->setParent(nullptr);
  }
  m_worker = nullptr;
  m_thread = nullptr;
}

qint64 InstrumentDevice::writeData(const char *data, qint64 len)
{
  if (!m_isOpen)
    return -1;
  if (m_polled)
  {
    const QByteArray message(data, qsizetype(len));
    const QList<QByteArray> lines = message.split('\n');
    const bool asks = std::any_of(lines.cbegin(), lines.cend(), [](const QByteArray &l) { return Scpi::isQuery(l.trimmed()); });
    const bool commands = std::any_of(lines.cbegin(), lines.cend(), [](const QByteArray &l) { return !l.trimmed().isEmpty() && !Scpi::isQuery(l.trimmed()); });
    if (!commands && message == m_underWay && m_worker->pending.load() > 0)
      return len;
    m_underWay = commands ? QByteArray() : message;
    if (asks)
      ++m_worker->latest;
    if (commands && m_worker->pending.load() > 0)
      m_worker->hurry();
    ++m_worker->pending;
    Q_EMIT sendRequested(message, m_worker->latest.load());
    return len;
  }
  // one waiting for its answer, one queued: a question more is dropped
  // (FrameReader asks again) instead of piling up behind a silent
  // instrument. A command never: nobody sends it again (R26-01)
  if (m_worker->pending.load() >= 2)
  {
    const QList<QByteArray> lines = QByteArray(data, qsizetype(len)).split('\n');
    if (std::all_of(lines.cbegin(), lines.cend(), [](const QByteArray &l) { return l.trimmed().isEmpty() || Scpi::isQuery(l.trimmed()); }))
      return len;
  }
  const QList<QByteArray> lines = QByteArray(data, qsizetype(len)).split('\n');
  if (m_worker->pending.load() > 0
      && !std::all_of(lines.cbegin(), lines.cend(), [](const QByteArray &l) { return l.trimmed().isEmpty() || Scpi::isQuery(l.trimmed()); }))
    m_worker->hurry();
  ++m_worker->pending;
  Q_EMIT sendRequested(QByteArray(data, int(len)), 0);
  return len;
}

qint64 InstrumentDevice::readData(char *data, qint64 maxSize)
{
  if (!m_isOpen)
    return -1;
  return BufferedDevice::readData(data, maxSize);
}

void InstrumentDevice::onAnswer(const QByteArray &bytes, quint64 question)
{
  if (!m_isOpen || question != m_worker->latest.load())
    return;   // closed, or the question was given up
  m_underWay.clear();
  if (!appendToBuffer(bytes))
  {
    onFailed(tr("Receive buffer limit exceeded."));
    return;
  }
  loggedErrors().remove(m_address.text());   // reachable again: log the next failure
  Q_EMIT readyRead();
}

void InstrumentDevice::onFailed(const QString &what)
{
  if (!m_isOpen)
    return;   // our own close()
  setErrorString(tr("%1: %2").arg(m_address.text(), what));
  QString &logged = loggedErrors()[m_address.text()];
  if (logged != errorString())
  {
    logged = errorString();
    qCWarning(lcInstrument) << "instrument:" << errorString();
  }
  close();
  Q_EMIT finished();
}

