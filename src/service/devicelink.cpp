// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/devicelink.h"

#include <QTimer>

DeviceLink::DeviceLink(MeterConnection *connection, const std::function<void(bool, bool)> &setConnected, int settleMs,
                       QObject *parent)
  : QObject(parent), m_setConnected(setConnected), m_settleMs(settleMs), m_settled(new QTimer(this))
{
  m_settled->setSingleShot(true);
  connect(m_settled, &QTimer::timeout, this, [this] { follow(m_state); });
  connect(connection, &MeterConnection::linkStateChanged, this, &DeviceLink::follow);
  follow(connection->linkState());
}

void DeviceLink::follow(MeterConnection::LinkState state)
{
  m_state = state;
  const bool settling = state == MeterConnection::LinkState::Timeout && m_sent.isValid() && m_sent.elapsed() < m_settleMs;
  if (settling)
    m_settled->start(int(m_settleMs - m_sent.elapsed()) + 50);
  else
    m_settled->stop();
  const bool up = state == MeterConnection::LinkState::Connected;
  m_setConnected(up || settling, up);
}
