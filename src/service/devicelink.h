// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>

#include <functional>

#include "device/meterconnection.h"

class QTimer;

/// Tells a real supply or generator (an OutputDevice) whether its device
/// can be reached, from the link state of its MeterConnection: at once when
/// made and with every change.
///
/// A supply settling on a new setpoint may not answer for a while. With
/// @p settleMs a timeout that soon after sent() is no lost link: the device
/// counts as connected, its front stays live, until the time is over. The
/// generators answer at once and go without.
class DeviceLink : public QObject
{
  Q_OBJECT
public:
  /// @p setConnected: the device's setConnected(connected, linkUp); linkUp
  /// is false also while it settles. settleMs 0: a timeout
  /// is a lost link at once.
  DeviceLink(MeterConnection *connection, const std::function<void(bool, bool)> &setConnected, int settleMs, QObject *parent);

  /// A supply's settleMs.
  static constexpr int kSupplySettleMs = 5000;

  /// A command went to the device: it may settle from now on.
  void    sent() { m_sent.start(); }

private:
  void    follow(MeterConnection::LinkState state);

  std::function<void(bool, bool)> m_setConnected;
  int     m_settleMs;
  MeterConnection::LinkState m_state = MeterConnection::LinkState::Closed;
  QElapsedTimer m_sent;   ///< since the last command
  QTimer *m_settled;      ///< looks again: the link says only when it changes (R26-14)
};
