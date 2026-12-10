// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/tcprawlink.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTcpSocket>
#include <QTimer>

namespace
{
constexpr int kSliceMs = 100;   ///< a wait looks at stop() this often
constexpr int kDrainMs = 50;    ///< after a question without answer: what still comes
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
  m_socket = std::make_unique<QTcpSocket>();
  m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
  m_socket->connectToHost(m_host, m_port);
  // waitForConnected() gives the attempt up when its time is over, so not
  // in slices: a loop of its own ends on connected, an error, kConnectMs,
  // or stop (looked at every kSliceMs; close() must not wait for seconds)
  QEventLoop loop;
  QObject::connect(m_socket.get(), &QTcpSocket::connected, &loop, &QEventLoop::quit);
  QObject::connect(m_socket.get(), &QTcpSocket::errorOccurred, &loop, &QEventLoop::quit);
  QTimer tick;
  QObject::connect(&tick, &QTimer::timeout, &loop, [&loop, &stop] { if (stop.load()) loop.quit(); });
  tick.start(kSliceMs);
  QTimer::singleShot(kConnectMs, &loop, &QEventLoop::quit);
  if (m_socket->state() != QAbstractSocket::ConnectedState && m_socket->state() != QAbstractSocket::UnconnectedState)
    loop.exec();
  if (!m_socket)
    return false;   // the loop ran something that dropped the socket
  if (m_socket->state() != QAbstractSocket::ConnectedState && m_socket->error() == QAbstractSocket::UnknownSocketError)
    m_socket->abort();   // given up: kConnectMs over or stopped
  if (m_socket->state() == QAbstractSocket::ConnectedState)
  {
    m_pending.clear();
    m_wasConnected = true;
    return true;
  }
  m_error = QCoreApplication::translate("InstrumentDevice", "No connection to %1:%2: %3")
              .arg(m_host).arg(m_port).arg(m_socket->errorString());
  m_socket.reset();
  return false;
}

bool TcpRawLink::write(const QByteArray &line, const std::atomic<bool> &stop)
{
  if (!connected(stop))
    return false;
  // what came unasked - the late answer of a question given up - goes: it
  // must not answer this one (a question only is read after)
  if (m_socket->bytesAvailable() > 0 || m_socket->waitForReadyRead(0))
    m_socket->readAll();
  m_pending.clear();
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
      const QByteArray answer = m_pending.left(end + 1);
      m_pending.remove(0, end + 1);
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
  return {};
}

void TcpRawLink::noAnswer()
{
  // no device clear in raw SCPI: a late answer arriving now goes, and
  // what came without its LF
  if (m_socket && m_socket->waitForReadyRead(kDrainMs))
    m_socket->readAll();
  m_pending.clear();
}
