// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/rpcbindclient.h"

#include "service/rpcclient.h"
#include "service/xdr.h"

#include <QFileInfo>
#include <QHostAddress>
#include <QLocalSocket>
#include <QTcpSocket>

namespace
{
constexpr quint32 kPmapProg = 100000;
constexpr quint32 kPmapVers = 2;
constexpr quint32 kProtTcp = 6;
} // namespace

RpcbindClient::RpcbindClient(quint16 tcpPort, int timeoutMs)
  : m_paths({ QStringLiteral("/run/rpcbind.sock"), QStringLiteral("/var/run/rpcbind.sock") })
  , m_port(tcpPort)
  , m_timeoutMs(timeoutMs)
{
}

bool RpcbindClient::call(quint32 proc, const QByteArray &args, quint32 *firstResult)
{
  if (m_via == Via::UnixSocket)
  {
    QLocalSocket sock;
    sock.connectToServer(m_path);
    return sock.waitForConnected(m_timeoutMs) && callOn(sock, proc, args, firstResult);
  }
  QTcpSocket sock;
  sock.connectToHost(QHostAddress::LocalHost, m_port);
  return sock.waitForConnected(m_timeoutMs) && callOn(sock, proc, args, firstResult);
}

bool RpcbindClient::callOn(QIODevice &dev, quint32 proc, const QByteArray &args, quint32 *firstResult)
{
  RpcClient rpc(&dev, ++m_xid);
  if (rpc.call(kPmapProg, kPmapVers, proc, args, m_timeoutMs) != RpcClient::Outcome::Ok)
    return false;
  if (!firstResult)
    return true;
  XdrReader r(rpc.result());
  *firstResult = r.u32();
  return r.ok();
}

bool RpcbindClient::isAvailable()
{
  for (const QString &path : std::as_const(m_paths))
  {
    if (!QFileInfo::exists(path))
      continue;
    m_via = Via::UnixSocket;
    m_path = path;
    if (call(0, {}, nullptr))
      return true;
  }
  m_via = Via::Tcp;
  if (call(0, {}, nullptr))
    return true;
  m_via = Via::None;
  return false;
}

bool RpcbindClient::set(quint32 prog, quint32 vers, quint16 tcpPort)
{
  XdrWriter a;
  a.u32(prog);
  a.u32(vers);
  a.u32(kProtTcp);
  a.u32(tcpPort);
  quint32 ok = 0;
  return call(1, a.data(), &ok) && ok != 0;
}

bool RpcbindClient::unset(quint32 prog, quint32 vers)
{
  XdrWriter a; // like pmap_unset(): protocol and port are 0
  a.u32(prog);
  a.u32(vers);
  a.u32(0);
  a.u32(0);
  quint32 ok = 0;
  return call(2, a.data(), &ok) && ok != 0;
}

quint16 RpcbindClient::getPort(quint32 prog, quint32 vers)
{
  XdrWriter a;
  a.u32(prog);
  a.u32(vers);
  a.u32(kProtTcp);
  a.u32(0);
  quint32 port = 0;
  if (!call(3, a.data(), &port))
    return 0;
  return quint16(port);
}
