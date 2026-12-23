// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/hisliplink.h"

#include "device/instrument/tcpconnect.h"
#include "service/hislipmessage.h"

#include <QElapsedTimer>
#include <QTcpSocket>
#include <QtEndian>

using namespace Hislip;

namespace
{
constexpr quint32 kFirstId = 0xFFFFFF00u;   // after Initialize and after a device clear
constexpr quint32 kAnyId = 0xFFFFFFFFu;     // an answer that does not say whose it is
constexpr quint32 kVendor = (quint32('Q') << 8) | quint32('D');
constexpr int kSliceMs = 100;   // a wait looks at stop this often
constexpr int kSetupMs = 3000;
constexpr qsizetype kMaxBlock = 64 * 1024;
}   // namespace

HislipLink::Channel::Channel() = default;
HislipLink::Channel::~Channel() = default;

HislipLink::HislipLink(QString host, quint16 port, QString device, int timeoutMs)
  : m_host(std::move(host)), m_port(port), m_device(std::move(device)), m_timeoutMs(timeoutMs), m_nextId(kFirstId)
{
}

HislipLink::~HislipLink() = default;

void HislipLink::drop(const QString &why)
{
  m_error = why;
  for (Channel *c : { &m_sync, &m_async })
  {
    c->socket.reset();
    c->in.clear();
  }
}

bool HislipLink::send(Channel &channel, quint8 type, quint8 control, quint32 parameter, const QByteArray &payload)
{
  if (!channel.socket)
    return false;
  channel.socket->write(message(type, control, parameter, payload));
  while (channel.socket->bytesToWrite() > 0)
    if (!channel.socket->waitForBytesWritten(m_timeoutMs))
    {
      drop(channel.socket->errorString());
      return false;
    }
  return true;
}

HislipLink::Outcome HislipLink::receive(Channel &channel, int timeoutMs, const std::atomic<bool> &stop, Message *message)
{
  // the time without a byte, not for the whole: a big answer may take longer
  QElapsedTimer silent;
  silent.start();
  while (channel.socket)
  {
    if (channel.in.size() >= kHeaderSize)
    {
      const std::optional<Header> h = header(channel.in);
      if (!h || h->length > quint64(kMaxAnswer))
      {
        drop(h ? tr("The answer of %1 is too long").arg(m_host) : tr("%1 does not speak HiSLIP").arg(m_host));
        return Outcome::Gone;
      }
      const qsizetype whole = kHeaderSize + qsizetype(h->length);
      if (channel.in.size() >= whole)
      {
        *message = { h->type, h->control, h->parameter, channel.in.mid(kHeaderSize, qsizetype(h->length)) };
        channel.in.remove(0, whole);
        if (h->type != kFatalError)
          return Outcome::Ok;
        drop(tr("%1 ended the session: %2").arg(m_host, QString::fromUtf8(message->payload)));
        return Outcome::Gone;
      }
    }
    if (stop.load() || silent.hasExpired(timeoutMs))
      return Outcome::Timeout;
    if (channel.socket->bytesAvailable() > 0 || channel.socket->waitForReadyRead(int(qMin<qint64>(kSliceMs, timeoutMs))))
    {
      channel.in += channel.socket->readAll();
      silent.restart();
    }
    else if (channel.socket->state() != QAbstractSocket::ConnectedState)
    {
      drop(channel.socket->errorString());
      return Outcome::Gone;
    }
  }
  return Outcome::Gone;
}

bool HislipLink::expect(Channel &channel, quint8 type, const std::atomic<bool> &stop, Message *message)
{
  QElapsedTimer total;
  total.start();
  while (!total.hasExpired(2 * kSetupMs))
    switch (receive(channel, kSetupMs, stop, message))
    {
      case Outcome::Gone:
        return false;
      case Outcome::Timeout:
        drop(tr("%1 does not answer").arg(m_host));
        return false;
      case Outcome::Ok:
        if (message->type == type)
          return true;
        break;   // a service request, an answer on its way before the device clear
    }
  drop(tr("%1 does not answer").arg(m_host));
  return false;
}

bool HislipLink::openSession(const std::atomic<bool> &stop)
{
  m_sync.socket = TcpConnect::open(m_host, m_port, stop, &m_error);
  if (!m_sync.socket)
    return false;
  watch(m_sync.socket.get());
  Message m;
  if (!send(m_sync, kInitialize, 0, (quint32(kVersion) << 16) | kVendor, m_device.toLatin1())
      || !expect(m_sync, kInitializeResponse, stop, &m))
    return false;
  const quint32 session = m.parameter & 0xFFFFu;
  m_overlapped = m.control & 1;

  m_async.socket = TcpConnect::open(m_host, m_port, stop, &m_error);
  if (!m_async.socket)
  {
    m_sync.socket.reset();
    return false;
  }
  if (!send(m_async, kAsyncInitialize, 0, session) || !expect(m_async, kAsyncInitializeResponse, stop, &m)
      || !send(m_async, kAsyncMaximumMessageSize, 0, 0, Hislip::size(quint64(kMaxAnswer)))
      || !expect(m_async, kAsyncMaximumMessageSizeResponse, stop, &m))
    return false;
  if (m.payload.size() == 8)
  {
    // whether the header counts is read both ways: it does
    const quint64 most = qBound<quint64>(kHeaderSize + 1, qFromBigEndian<quint64>(m.payload.constData()), kHeaderSize + kMaxBlock);
    m_maxPayload = qsizetype(most) - kHeaderSize;
  }
  // it prefers overlapped mode: a device clear asks for the synchronized one
  return !m_overlapped || deviceClear(stop);
}

bool HislipLink::connected(const std::atomic<bool> &stop)
{
  if (m_sync.socket && m_async.socket && m_sync.socket->state() == QAbstractSocket::ConnectedState)
    return true;
  if (m_sync.socket)
    drop(m_sync.socket->errorString());
  if (m_wasConnected || !openSession(stop))
    return false;   // lost: MeterConnection opens again
  m_wasConnected = true;
  return true;
}

bool HislipLink::deviceClear(const std::atomic<bool> &stop)
{
  Message m;
  if (!send(m_async, kAsyncDeviceClear, 0, 0) || !expect(m_async, kAsyncDeviceClearAcknowledge, stop, &m)
      || !send(m_sync, kDeviceClearComplete, 0 /* synchronized */, 0) || !expect(m_sync, kDeviceClearAcknowledge, stop, &m))
    return false;
  m_overlapped = m.control & 1;
  m_nextId = kFirstId;
  m_answerEnded = false;
  return true;
}

bool HislipLink::write(const QByteArray &line, const std::atomic<bool> &stop)
{
  if (!connected(stop))
    return false;
  const QByteArray text = line + '\n';
  for (qsizetype at = 0; at < text.size(); at += m_maxPayload)
  {
    const QByteArray part = text.mid(at, m_maxPayload);
    const bool last = at + part.size() == text.size();
    if (!send(m_sync, last ? kDataEnd : kData, m_answerEnded ? 1 : 0, m_nextId, part))
      return false;
    m_answerEnded = false;
    m_nextId += 2;
  }
  return true;
}

// Of a question before the last one. A number never sent (an instrument that
// counts in its own way) is taken.
bool HislipLink::isLate(quint32 messageId) const
{
  if (m_overlapped || messageId == kAnyId)
    return false;
  const quint32 last = m_nextId - 2;
  return messageId - kFirstId < last - kFirstId;
}

QByteArray HislipLink::read(bool *gone, const std::atomic<bool> &stop)
{
  *gone = false;
  QByteArray answer;
  // neither the memory nor the time for an answer without end is unlimited
  QElapsedTimer total;
  total.start();
  while (!stop.load())
  {
    Message m;
    switch (receive(m_sync, m_timeoutMs, stop, &m))
    {
      case Outcome::Gone:
        *gone = true;
        return {};
      case Outcome::Timeout:
        return {};   // also one that stops halfway: noAnswer() clears the rest
      case Outcome::Ok:
        break;
    }
    if (m.type == kError)
      return {};   // it did not understand the message: no answer comes
    if (m.type == kInterrupted)
      answer.clear();
    else if ((m.type == kData || m.type == kDataEnd) && !isLate(m.parameter))
    {
      answer += m.payload;
      if (m.type == kDataEnd)
      {
        m_answerEnded = true;
        return answer;
      }
    }
    if (answer.size() > kMaxAnswer || total.hasExpired(10 * qint64(m_timeoutMs)))
    {
      drop(tr("The answer of %1 does not end").arg(m_host));
      *gone = true;
      return {};
    }
  }
  return {};
}

void HislipLink::noAnswer()
{
  // one that fails is gone, the next write finds it so
  const std::atomic<bool> stop { false };
  if (m_sync.socket && m_async.socket)
    deviceClear(stop);
}
