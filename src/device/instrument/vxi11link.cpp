// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/vxi11link.h"

#include "device/instrument/tcpconnect.h"
#include "service/rpcclient.h"
#include "service/xdr.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QTcpSocket>

namespace
{
constexpr quint32 kCoreProgram = 395183;
constexpr quint32 kCoreVersion = 1;
// core procedures (no typed enum: lupdate loses the tr() texts after one)
constexpr quint32 CreateLink = 10;
constexpr quint32 DeviceWrite = 11;
constexpr quint32 DeviceRead = 12;
constexpr quint32 DeviceClear = 15;
constexpr quint32 DestroyLink = 23;

constexpr quint32 kFlagEnd = 0x08;     // device_write: the message ends with this block
constexpr quint32 kReasonEnd = 0x04;   // device_read: the message ends with this block
constexpr quint32 kReadSize = 64 * 1024;
constexpr qsizetype kMaxBlock = 64 * 1024;
constexpr qsizetype kMinBlock = 1024;   // what every instrument has to take (VXI-11, B.6.3)

constexpr qint32 kErrTimeout = 15;

constexpr int kSetupMs = 3000;
constexpr int kWriteMs = 5000;      // an instrument may still be busy with the command before
constexpr int kReplyMarginMs = 2000; // the reply to a read comes after its timeout
constexpr int kGoodbyeMs = 300;
}   // namespace

QString Vxi11Link::errorText(qint32 code)
{
  switch (code)
  {
    case 3:  return tr("the device is not accessible");
    case 4:  return tr("the instrument has closed the link");
    case 9:  return tr("the instrument takes no further connection");
    case 11: return tr("locked by another program");
    case kErrTimeout: return tr("the instrument did not take the command in time");
    case 17: return tr("I/O error");
    case 21: return tr("invalid device name");
    default: return tr("VXI-11 error %1").arg(code);
  }
}

Vxi11Link::Vxi11Link(QString host, QString device, int timeoutMs, quint16 portmapperPort)
  : m_host(std::move(host)), m_device(std::move(device)), m_timeoutMs(timeoutMs), m_portmapperPort(portmapperPort)
{
}

Vxi11Link::~Vxi11Link()
{
  if (!m_rpc || m_socket->state() != QAbstractSocket::ConnectedState)
    return;
  // some instruments keep a link until it is destroyed, and have few
  XdrWriter a;
  a.i32(m_link);
  m_rpc->call(kCoreProgram, kCoreVersion, DestroyLink, a.data(), kGoodbyeMs);
}

void Vxi11Link::drop(const QString &why)
{
  m_error = why;
  m_rpc.reset();
  m_socket.reset();
}

quint16 Vxi11Link::corePort(const std::atomic<bool> &stop)
{
  const std::unique_ptr<QTcpSocket> socket = TcpConnect::open(m_host, m_portmapperPort, stop, &m_error);
  if (!socket)
    return 0;
  XdrWriter a;
  a.u32(kCoreProgram);
  a.u32(kCoreVersion);
  a.u32(6);   // TCP
  a.u32(0);
  RpcClient portmapper(socket.get());
  quint32 port = 0;
  if (portmapper.call(100000, 2, 3 /* GETPORT */, a.data(), kSetupMs, &stop) == RpcClient::Outcome::Ok)
    port = XdrReader(portmapper.result()).u32();
  if (port == 0 || port > 0xFFFF)
  {
    m_error = tr("%1 offers no VXI-11").arg(m_host);
    return 0;
  }
  return quint16(port);
}

bool Vxi11Link::createLink(const std::atomic<bool> &stop)
{
  XdrWriter a;
  a.i32(qint32(QRandomGenerator::global()->bounded(1, 0x7FFFFFFF)));   // our name, for the instrument's log
  a.u32(0);   // no lock
  a.u32(0);
  a.opaque(m_device.toLatin1());
  if (!call(CreateLink, a.data(), kSetupMs, stop))
    return false;
  XdrReader r(m_rpc->result());
  const qint32 error = r.i32();
  m_link = r.i32();
  r.u32();   // the port of the abort channel
  const quint32 maxWrite = r.u32();
  if (!r.ok() || error != 0)
  {
    // no link to destroy
    drop(r.ok() ? tr("%1 at %2: %3").arg(m_device, m_host, errorText(error)) : tr("%1 sent no VXI-11 answer").arg(m_host));
    return false;
  }
  m_maxWrite = qBound<qsizetype>(kMinBlock, maxWrite, kMaxBlock);
  return true;
}

bool Vxi11Link::connected(const std::atomic<bool> &stop)
{
  if (m_socket && m_socket->state() == QAbstractSocket::ConnectedState)
    return true;
  if (m_socket)
    drop(m_socket->errorString());
  if (m_wasConnected)
    return false;   // gone: MeterConnection opens again
  const quint16 port = corePort(stop);
  if (port == 0)
    return false;
  m_socket = TcpConnect::open(m_host, port, stop, &m_error);
  if (!m_socket)
    return false;
  m_rpc = std::make_unique<RpcClient>(m_socket.get(), QRandomGenerator::global()->generate());
  if (!createLink(stop))
    return false;
  watch(m_socket.get());
  m_wasConnected = true;
  return true;
}

bool Vxi11Link::call(quint32 proc, const QByteArray &args, int timeoutMs, const std::atomic<bool> &stop)
{
  switch (m_rpc->call(kCoreProgram, kCoreVersion, proc, args, timeoutMs, &stop))
  {
    case RpcClient::Outcome::Ok:
      return true;
    case RpcClient::Outcome::Timeout:
      // stopped: the link is still there, the destructor says goodbye
      if (stop.load())
        m_error = tr("stopped");
      else
        drop(tr("%1 does not answer").arg(m_host));
      return false;
    case RpcClient::Outcome::Refused:
      drop(tr("%1 refused a VXI-11 call").arg(m_host));
      return false;
    case RpcClient::Outcome::Gone:
      drop(m_socket->state() == QAbstractSocket::ConnectedState ? tr("%1 sent no VXI-11 answer").arg(m_host)
                                                                : m_socket->errorString());
      return false;
  }
  return false;
}

bool Vxi11Link::write(const QByteArray &line, const std::atomic<bool> &stop)
{
  if (!connected(stop))
    return false;
  const QByteArray message = line + '\n';
  for (qsizetype at = 0; at < message.size(); )
  {
    const QByteArray block = message.mid(at, m_maxWrite);
    XdrWriter a;
    a.i32(m_link);
    a.u32(kWriteMs);
    a.u32(0);   // lock_timeout: not waited for
    a.u32(at + block.size() == message.size() ? kFlagEnd : 0);
    a.opaque(block);
    if (!call(DeviceWrite, a.data(), kWriteMs + kReplyMarginMs, stop))
      return false;
    XdrReader r(m_rpc->result());
    const qint32 error = r.i32();
    const quint32 taken = r.u32();
    if (!r.ok() || error != 0 || taken == 0 || taken > quint32(block.size()))
    {
      // the rest of a message half sent must not become a command: a new link
      m_error = r.ok() && error != 0 ? errorText(error) : tr("%1 sent no VXI-11 answer").arg(m_host);
      return false;
    }
    at += taken;
  }
  return true;
}

QByteArray Vxi11Link::read(bool *gone, const std::atomic<bool> &stop)
{
  *gone = false;
  QByteArray answer;
  // neither the memory nor the time for an answer without end is unlimited
  QElapsedTimer total;
  total.start();
  while (!stop.load())
  {
    if (!m_rpc)
    {
      *gone = true;
      return {};
    }
    XdrWriter a;
    a.i32(m_link);
    a.u32(kReadSize);
    a.u32(quint32(m_timeoutMs));
    a.u32(0);   // lock_timeout
    a.u32(0);   // flags: no termination character, the END mark ends it
    a.u32(0);
    if (!call(DeviceRead, a.data(), m_timeoutMs + kReplyMarginMs, stop))
    {
      *gone = !stop.load();
      return {};
    }
    XdrReader r(m_rpc->result());
    const qint32 error = r.i32();
    const quint32 reason = r.u32();
    const QByteArray block = r.opaque();
    if (r.ok() && error == kErrTimeout)
      return {};   // also one that stops halfway: noAnswer() clears the rest
    if (!r.ok() || error != 0)
    {
      m_error = r.ok() ? errorText(error) : tr("%1 sent no VXI-11 answer").arg(m_host);
      *gone = true;
      return {};
    }
    answer += block;
    if (reason & kReasonEnd)
      return answer;
    if (answer.size() > kMaxAnswer || total.hasExpired(10 * qint64(m_timeoutMs)))
    {
      m_error = tr("The answer of %1 does not end").arg(m_host);
      *gone = true;
      return {};
    }
  }
  return {};
}

void Vxi11Link::noAnswer()
{
  if (!m_rpc)
    return;
  XdrWriter a;
  a.i32(m_link);
  a.u32(0);   // flags
  a.u32(0);   // lock_timeout
  a.u32(quint32(m_timeoutMs));
  // one that cannot clear (an error in the reply) goes on without; one that
  // does not reply at all is dropped, the next write finds it gone
  const std::atomic<bool> stop { false };
  call(DeviceClear, a.data(), m_timeoutMs, stop);
}
