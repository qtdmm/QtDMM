// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/instrumentlink.h"

#include <QTcpSocket>

void InstrumentLink::watch(QTcpSocket *socket)
{
  QObject::connect(socket, &QTcpSocket::disconnected, socket, [this, socket]
  {
    if (m_lost)
      m_lost(socket->errorString());
  });
}
