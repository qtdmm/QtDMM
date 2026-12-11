// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/tcpconnect.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QTcpSocket>
#include <QTimer>

std::unique_ptr<QTcpSocket> TcpConnect::open(const QString &host, quint16 port, const std::atomic<bool> &stop, QString *error)
{
  constexpr int kSliceMs = 100;   // stop is looked at this often
  auto socket = std::make_unique<QTcpSocket>();
  socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
  socket->connectToHost(host, port);
  // waitForConnected() gives the attempt up when its time is over, so not
  // in slices: a loop of its own ends on connected, an error, kConnectMs,
  // or stop (close() must not wait for seconds)
  QEventLoop loop;
  QObject::connect(socket.get(), &QTcpSocket::connected, &loop, &QEventLoop::quit);
  QObject::connect(socket.get(), &QTcpSocket::errorOccurred, &loop, &QEventLoop::quit);
  QTimer tick;
  QObject::connect(&tick, &QTimer::timeout, &loop, [&loop, &stop] { if (stop.load()) loop.quit(); });
  tick.start(kSliceMs);
  QTimer::singleShot(kConnectMs, &loop, &QEventLoop::quit);
  if (socket->state() != QAbstractSocket::ConnectedState && socket->state() != QAbstractSocket::UnconnectedState)
    loop.exec();
  if (socket->state() == QAbstractSocket::ConnectedState)
    return socket;
  if (socket->error() == QAbstractSocket::UnknownSocketError)
    socket->abort();   // given up: kConnectMs over or stopped
  *error = QCoreApplication::translate("InstrumentDevice", "No connection to %1:%2: %3")
             .arg(host).arg(port).arg(socket->errorString());
  return nullptr;
}
