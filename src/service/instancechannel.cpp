// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/instancechannel.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>

namespace
{
const QByteArray kRaise = "raise";
constexpr int kLingerMs = 5000;   // for the asking side to read the answer
}

InstanceChannel::InstanceChannel(QObject *parent) : QObject(parent) {}

QString InstanceChannel::serverName(const QString &settingsFile)
{
  const QByteArray path = QFileInfo(settingsFile).absoluteFilePath().toUtf8();
  return "qtdmm-" + QString::fromLatin1(QCryptographicHash::hash(path, QCryptographicHash::Sha1).toHex().left(16));
}

bool InstanceChannel::listen(const QString &settingsFile, RaiseHandler onRaise)
{
  m_onRaise = std::move(onRaise);
  delete m_server;
  m_server = new QLocalServer(this);
  m_server->setSocketOptions(QLocalServer::UserAccessOption);
  const QString name = serverName(settingsFile);
  // a socket file left by a crashed instance: the settings lock (main.cpp) says no one else runs
  QLocalServer::removeServer(name);
  if (!m_server->listen(name))
    return false;
  connect(m_server, &QLocalServer::newConnection, this, [this]
  {
    while (QLocalSocket *socket = m_server->nextPendingConnection())
    {
      connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
      connect(socket, &QLocalSocket::readyRead, this, [this, socket]
      {
        if (!socket->canReadLine())
          return;
        const QByteArray line = socket->readLine().trimmed();
        const qsizetype space = line.indexOf(' ');
        if (line.left(space < 0 ? line.size() : space) == kRaise)
        {
          socket->write("ok\n");
          socket->flush();
          if (m_onRaise)
            m_onRaise(space < 0 ? QString() : QString::fromUtf8(line.mid(space + 1)));
        }
        // the asking side closes once it has the answer: on Windows closing
        // here throws away what it has not read yet. One that does not is
        // closed after a while
        QTimer::singleShot(kLingerMs, socket, &QLocalSocket::disconnectFromServer);
      });
    }
  });
  return true;
}

bool InstanceChannel::requestRaise(const QString &settingsFile, const QString &token, int timeoutMs)
{
  QLocalSocket socket;
  socket.connectToServer(serverName(settingsFile));
  if (!socket.waitForConnected(timeoutMs))
    return false;
  socket.write(kRaise + (token.isEmpty() ? QByteArray() : ' ' + token.toUtf8()) + '\n');
  if (!socket.waitForBytesWritten(timeoutMs))
    return false;
  while (!socket.canReadLine())
    // closed by the other side: what came before that counts
    if (!socket.waitForReadyRead(timeoutMs) && !socket.canReadLine())
      return false;
  return socket.readLine().trimmed() == "ok";
}
