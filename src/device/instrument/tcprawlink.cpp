// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/tcprawlink.h"

#include "device/instrument/tcpconnect.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QTcpSocket>

namespace
{
constexpr int kSliceMs = 100;   ///< a wait looks at stop() this often
constexpr int kDrainMs = 50;    ///< after a question without answer: what still comes
constexpr int kLateMs = 200;    ///< after the answer that may be a late one: for the one behind it
}

TcpRawLink::TcpRawLink(QString host, quint16 port, int timeoutMs)
  : m_host(std::move(host)), m_port(port), m_timeoutMs(timeoutMs)
{
}

TcpRawLink::~TcpRawLink() = default;

bool TcpRawLink::connected(const std::atomic<bool> &stop)
{
  if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState)
    return true;
  if (m_socket)
  {
    // it was connected and is no more: gone, MeterConnection opens again
    m_error = m_socket->errorString();
    m_socket.reset();
    return false;
  }
  if (m_wasConnected)
    return false;
  // made here, in the worker's thread, where it is used
  m_socket = TcpConnect::open(m_host, m_port, stop, &m_error);
  if (!m_socket)
    return false;
  watch(m_socket.get());
  m_pending.clear();
  m_late = 0;
  m_cutShort = false;
  m_wasConnected = true;
  return true;
}

bool TcpRawLink::write(const QByteArray &line, const std::atomic<bool> &stop)
{
  if (!connected(stop))
    return false;
  // what came unasked - the late answer of a question given up - goes: it
  // must not answer this one (a question only is read after)
  if (m_socket->bytesAvailable() > 0 || m_socket->waitForReadyRead(0))
    m_pending += m_socket->readAll();
  dropLate();
  if (m_socket->state() != QAbstractSocket::ConnectedState)
  {
    m_error = m_socket->errorString();
    m_socket.reset();
    return false;
  }
  m_socket->write(line + '\n');
  while (m_socket->bytesToWrite() > 0)
    if (!m_socket->waitForBytesWritten(m_timeoutMs))
    {
      m_error = m_socket->errorString();
      m_socket.reset();
      return false;
    }
  return true;
}

QByteArray TcpRawLink::read(bool *gone, const std::atomic<bool> &stop)
{
  *gone = false;
  if (!m_socket)
  {
    *gone = true;
    return {};
  }
  // an instrument that sends on and on without an end: neither the memory
  // nor the time for it is unlimited (an answer may come in many pieces)
  QElapsedTimer total;
  total.start();
  for (int waited = 0; !stop.load(); )
  {
    if (const qsizetype end = m_pending.indexOf('\n'); end >= 0)
    {
      QByteArray answer = m_pending.left(end + 1);
      m_pending.remove(0, end + 1);
      // a question before got no answer in time: this may be it, and the
      // one asked for right behind it (a network that stalled). One given up
      // only because a command came is no silent one: this is its answer, and
      // the other takes as long as any (R36-14)
      for (; m_late > 0; --m_late)
      {
        QDeadlineTimer wait(m_cutShort ? m_timeoutMs : kLateMs);
        while (!m_pending.contains('\n') && m_pending.size() <= kMaxAnswer && !wait.hasExpired() && !stop.load()
               && m_socket->state() == QAbstractSocket::ConnectedState)
          if (m_socket->waitForReadyRead(int(qMin(qint64(kSliceMs), wait.remainingTime()))))
            m_pending += m_socket->readAll();
        const qsizetype next = m_pending.indexOf('\n');
        if (next < 0 && stop.load())
        {
          // a command again: whose answer this is stays open, one is still to come
          --m_late;
          m_cutShort = true;
          return {};
        }
        if (next < 0)
          break;
        answer = m_pending.left(next + 1);
        m_pending.remove(0, next + 1);
      }
      m_late = 0;
      m_cutShort = false;
      return answer;
    }
    if (m_pending.size() > kMaxAnswer || total.hasExpired(10 * qint64(m_timeoutMs)))
    {
      m_error = QCoreApplication::translate("InstrumentDevice", "The answer of %1:%2 does not end").arg(m_host).arg(m_port);
      m_pending.clear();
      m_socket->abort();
      m_socket.reset();
      *gone = true;
      return {};
    }
    if (waited >= m_timeoutMs)
      break;
    if (m_socket->waitForReadyRead(kSliceMs))
      m_pending += m_socket->readAll();
    else if (m_socket->state() != QAbstractSocket::ConnectedState)
    {
      // the instrument closed the connection
      m_error = m_socket->errorString();
      m_socket.reset();
      *gone = true;
      return {};
    }
    else
      waited += kSliceMs;
  }
  m_cutShort |= stop.load();
  return {};
}

void TcpRawLink::noAnswer()
{
  // no device clear in raw SCPI: a late answer arriving now goes, and
  // what came without its LF
  ++m_late;
  if (m_socket && m_socket->waitForReadyRead(kDrainMs))
    m_pending += m_socket->readAll();
  dropLate();
}

void TcpRawLink::dropLate()
{
  m_late = qMax(0, m_late - int(m_pending.count('\n')));
  m_pending.clear();
  if (m_late == 0)
    m_cutShort = false;
}
