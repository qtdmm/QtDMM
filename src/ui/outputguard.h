// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QStringList>

#include <functional>

class DeviceSession;
class ElidedLabel;
class MeterController;
class QStatusBar;
class QToolButton;

/// Sees to it that outputs go off, and says so only when they are: the
/// emergency off with its key in the status bar and Ctrl+Pause in every
/// window, the off of what a SCPI client that left had switched on, the red
/// field with the devices that have not confirmed it, and the off before a
/// device is closed.
///
/// - **No questions here:** what to ask the user (MainWindow::removeFromBench())
///   and how to warn of a device closed unconfirmed is the window's.
/// - **Waiting:** offBeforeClose(), closeDevice() and endRemoteControl() run
///   the event loop, without input, until the devices answered or their time
///   is over. Devices may come and go meanwhile.
/// - **Lifetime:** it belongs to the status bar, as its two fields do. The
///   devices close after that, and what they still say must not reach a
///   field that is gone.
class OutputGuard : public QObject
{
  Q_OBJECT
public:
  /// The key and the red field are made on @p bar, but not placed.
  OutputGuard(DeviceSession *session, QStatusBar *bar);

  /// The emergency off, shown while a device with outputs is open.
  QToolButton *button() const { return m_button; }
  /// The devices that did not confirm it, red; hidden while there are none.
  ElidedLabel *warning() const { return m_warning; }

  /// Switches the outputs of @p devices off and waits for their answer,
  /// kWaitMs at most, before they are closed: closing drops a command still
  /// on its way. Returns the names of those that did not confirm it.
  static QStringList offBeforeClose(const QList<MeterController *> &devices, bool everyOne = false);
  /// Closes device @p id; an output asked off and not confirmed yet gets
  /// kWaitMs first. Returns its name when it did not confirm in time, the
  /// outputs in @p channels.
  QStringList closeDevice(const QString &id, QList<int> *channels = nullptr);
  /// The scripts end, what they, the SCPI clients and alarms switched on
  /// goes off, before the devices close with the program. Returns the names of the
  /// devices that did not confirm it.
  QStringList endRemoteControl();
  /// The outputs of @p ctl that are on and not asked off yet, by name; one
  /// hidden in the settings says so.
  static QStringList onNames(const MeterController *ctl);

  static constexpr int kWaitMs = 2000;

public Q_SLOTS:
  /// The emergency off: every output of every device. Also ends the scripts
  /// that run; "All outputs off" is said once the devices have confirmed it.
  void    allOff();
  /// Takes what was said of it last out of the status bar.
  void    endMessage();

Q_SIGNALS:
  /// An emergency off, here or over SCPI, ended scripts: how many, as a sentence.
  void    scriptsStopped(const QString &text);

private:
  /// In the status bar until an output is asked on again.
  void    showMessage(const QString &text, int ms, bool remote = false);
  /// The red field with the devices that have not said "off".
  void    showPending();
  /// The names in the sidebar of @p devices (OutputDevice).
  QStringList namesOf(const QList<QObject *> &devices) const;
  /// Runs the event loop, without input, until @p done or @p ms are over.
  static bool waitUntil(const std::function<bool()> &done, int ms);

  DeviceSession *m_session;
  QStatusBar    *m_bar;
  QToolButton   *m_button;
  ElidedLabel   *m_warning;
  QString        m_message;   ///< the last showMessage()
  bool           m_remote = false;   ///< it is about a client that left, not the emergency off
};
