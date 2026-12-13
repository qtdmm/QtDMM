// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/instancechannel.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>
#include <QVariant>

namespace
{
const QByteArray kRaise = "raise";
const QByteArray kOpen = "open";   // before "raise": a file to open, one per line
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
        while (socket->canReadLine())
        {
          const QByteArray line = socket->readLine().trimmed();
          const qsizetype space = line.indexOf(' ');
          const QByteArray word = line.left(space < 0 ? line.size() : space);
          const QString rest = space < 0 ? QString() : QString::fromUtf8(line.mid(space + 1));
          QStringList files = socket->property("files").toStringList();
          if (word == kOpen && !rest.isEmpty())
          {
            socket->setProperty("files", files << rest);
            continue;
          }
          if (word != kRaise)
            continue;
          socket->write("ok\n");
          socket->flush();
          socket->setProperty("files", QVariant());
          // the asking side closes once it has the answer: on Windows closing
          // here throws away what it has not read yet. One that does not is
          // closed after a while
          QTimer::singleShot(kLingerMs, socket, &QLocalSocket::disconnectFromServer);
          // not from here: the handler may show a dialog, and in its event
          // loop the asking side closes and the socket is deleted (R28-01)
          QTimer::singleShot(0, this, [this, token = rest, files]
          {
            if (m_onRaise)
              m_onRaise(token, files);
          });
        }
      });
    }
  });
  return true;
}

bool InstanceChannel::requestRaise(const QString &settingsFile, const QString &token, int timeoutMs, const QStringList &files,
                                   bool *delivered)
{
  if (delivered)
    *delivered = false;
  QLocalSocket socket;
  socket.connectToServer(serverName(settingsFile));
  if (!socket.waitForConnected(timeoutMs))
    return false;
  for (const QString &file : files)
    if (!file.contains('\n'))
      socket.write(kOpen + ' ' + file.toUtf8() + '\n');
  socket.write(kRaise + (token.isEmpty() ? QByteArray() : ' ' + token.toUtf8()) + '\n');
  if (!socket.waitForBytesWritten(timeoutMs))
    return false;
  if (delivered)
    *delivered = true;
  while (!socket.canReadLine())
    // closed by the other side: what came before that counts
    if (!socket.waitForReadyRead(timeoutMs) && !socket.canReadLine())
      return false;
  return socket.readLine().trimmed() == "ok";
}
