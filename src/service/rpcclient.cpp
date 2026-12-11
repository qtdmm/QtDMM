// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/rpcclient.h"

#include "service/xdr.h"

#include <QAbstractSocket>
#include <QElapsedTimer>
#include <QLocalSocket>

namespace
{
constexpr int kSliceMs = 100;   ///< a wait looks at stop this often

bool isConnected(const QIODevice *device)
{
  if (const auto *tcp = qobject_cast<const QAbstractSocket *>(device))
    return tcp->state() == QAbstractSocket::ConnectedState;
  if (const auto *local = qobject_cast<const QLocalSocket *>(device))
    return local->state() == QLocalSocket::ConnectedState;
  return device->isOpen();
}
}   // namespace

class RpcClient::Wait
{
public:
  Wait(int timeoutMs, const std::atomic<bool> *stop) : m_timeoutMs(timeoutMs), m_stop(stop) { m_timer.start(); }
  /// The next slice in ms, 0: over.
  int slice() const
  {
    const qint64 left = m_timeoutMs - m_timer.elapsed();
    return left <= 0 || (m_stop && m_stop->load()) ? 0 : int(qMin<qint64>(left, kSliceMs));
  }

private:
  QElapsedTimer m_timer;
  int m_timeoutMs;
  const std::atomic<bool> *m_stop;
};

RpcClient::Outcome RpcClient::readExact(qsizetype n, const Wait &wait, QByteArray *out)
{
  while (m_device->bytesAvailable() < n)
  {
    const int ms = wait.slice();
    if (ms == 0)
      return Outcome::Timeout;
    if (!m_device->waitForReadyRead(ms) && !isConnected(m_device) && m_device->bytesAvailable() < n)
      return Outcome::Gone;
  }
  *out = m_device->read(n);
  return out->size() == n ? Outcome::Ok : Outcome::Gone;
}

// Record marking: fragments, each with its length, the last one marked.
RpcClient::Outcome RpcClient::readRecord(const Wait &wait, QByteArray *record)
{
  for (;;)
  {
    QByteArray bytes;
    if (m_fragmentLeft == 0 && !m_lastFragment)
    {
      if (const Outcome o = readExact(4, wait, &bytes); o != Outcome::Ok)
        return o;
      const quint32 mark = qFromBigEndian<quint32>(bytes.constData());
      m_fragmentLeft = mark & 0x7FFFFFFFu;
      m_lastFragment = mark & 0x80000000u;
      if (m_fragmentLeft > kMaxReply || m_record.size() + qsizetype(m_fragmentLeft) > kMaxReply)
        return Outcome::Gone;
    }
    while (m_fragmentLeft > 0)
    {
      // what is there already, at least a byte: a big answer is taken as it comes
      const qsizetype n = qBound<qsizetype>(1, m_device->bytesAvailable(), m_fragmentLeft);
      if (const Outcome o = readExact(n, wait, &bytes); o != Outcome::Ok)
        return o;
      m_record += bytes;
      m_fragmentLeft -= quint32(n);
    }
    if (!m_lastFragment)
      continue;
    m_lastFragment = false;
    *record = std::exchange(m_record, {});
    return Outcome::Ok;
  }
}

RpcClient::Outcome RpcClient::call(quint32 program, quint32 version, quint32 proc, const QByteArray &args, int timeoutMs,
                                   const std::atomic<bool> *stop)
{
  m_result.clear();
  if (!isConnected(m_device))
    return Outcome::Gone;
  const quint32 xid = m_xid++;
  XdrWriter message;
  message.u32(xid);
  message.u32(0);   // CALL
  message.u32(2);   // the version of RPC
  message.u32(program);
  message.u32(version);
  message.u32(proc);
  for (int i = 0; i < 4; ++i)
    message.u32(0);   // credentials and verifier: AUTH_NONE, empty
  message.raw(args);
  XdrWriter record;
  record.u32(0x80000000u | quint32(message.data().size()));
  record.raw(message.data());

  const Wait wait(timeoutMs, stop);
  m_device->write(record.data());
  while (m_device->bytesToWrite() > 0)
  {
    const int ms = wait.slice();
    if (!isConnected(m_device))
      return Outcome::Gone;
    if (ms == 0)
      return Outcome::Timeout;
    m_device->waitForBytesWritten(ms);
  }

  for (;;)
  {
    QByteArray reply;
    if (const Outcome o = readRecord(wait, &reply); o != Outcome::Ok)
      return o;
    XdrReader r(reply);
    const quint32 gotXid = r.u32();
    const bool isReply = r.u32() == 1;
    if (!r.ok() || !isReply)
      return Outcome::Gone;
    if (gotXid != xid)
      continue;   // the late reply of a call given up
    if (r.u32() != 0)   // MSG_DENIED
      return Outcome::Refused;
    r.u32();   // the verifier
    const QByteArray verifier = r.opaque();
    const quint32 accepted = r.u32();
    if (!r.ok())
      return Outcome::Gone;
    if (accepted != 0)
      return Outcome::Refused;
    m_result = reply.mid(5 * 4 + (verifier.size() + 3) / 4 * 4 + 4);
    return Outcome::Ok;
  }
}
