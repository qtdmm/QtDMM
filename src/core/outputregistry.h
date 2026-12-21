// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>

class OutputDevice;
class QTimer;

/// The devices with outputs that are open now - power supplies and
/// function generators, simulated or real - for the emergency off: one
/// key (MainWindow's E-Stop in the status bar, Ctrl+Pause) switches every
/// output off at once. A device is added where it starts to run (the
/// simulated ones by their NodeRunner, which lives as long as the device
/// is open), not where it is only made: a copy in a settings dialog is no
/// device with outputs. It leaves on its own when it is destroyed.
class OutputRegistry : public QObject
{
  Q_OBJECT
public:
  /// The one of the process.
  static OutputRegistry &instance();

  void    add(OutputDevice *device);
  void    remove(QObject *device);
  /// Devices with outputs open now.
  int     count() const;
  /// Every output off: each device's allOff(true) - the channels shown, also
  /// those set from outside (EXT) and relays exempted from All off; channels hidden in the settings stay
  /// untouched, as always. Returns how many devices were asked.
  /// The devices say with allOffConfirmed() when their outputs are off; one
  /// that does not within kConfirmMs is named by allOffLate(), and the
  /// command goes on being repeated (OffKeeper). Nobody says so when an
  /// output was asked on meanwhile or a device closed unconfirmed.
  int     allOff();
  /// The emergency off of @p device alone (the E-Stop on its card):
  /// stopConfirmed() when it is off, allOffLate() when it does not say so.
  void    stop(OutputDevice *device);
  /// The devices with an output asked off and not confirmed yet.
  QList<QObject *> offPending() const;
  static constexpr int kConfirmMs = 2500;
  /// The devices whose off is sent only, never confirmed
  /// (OutputDevice::confirmsOff()); allOffConfirmed() counts them too.
  QList<QObject *> unconfirming() const;

Q_SIGNALS:
  /// Every output of allOff() read back as off, of @p devices devices.
  void    allOffConfirmed(int devices);
  /// stop(): every output of @p device read back as off.
  void    stopConfirmed(QObject *device);
  /// An output was asked on: what was said of "all off" is over.
  void    switchedOn();
  /// Not confirmed in time by offPending(): they may still be on.
  void    allOffLate();
  /// offPending() may have changed.
  void    offPendingChanged();
  /// A device came or went.
  void    changed();

private:
  OutputRegistry();
  void    forget(QObject *device);
  void    check();

  int     m_asked = 0;       ///< devices asked by the allOff() under way, 0: none
  bool    m_allOff = false;  ///< none of them asked on again or closed unconfirmed
  QSet<const QObject *> m_unconfirmed;   ///< of them, to compare only: they may be gone
  QSet<const QObject *> m_stopping;      ///< stop() asked them, not confirmed yet
  QTimer *m_late = nullptr;

  QList<QPointer<OutputDevice>> m_devices;   ///< in the order they were added
};
