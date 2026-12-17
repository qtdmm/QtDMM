// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <functional>

#include "core/alarm.h"

class QProcess;

/// What a raised alarm does besides its message: start or stop the recording,
/// mark the graph and the table, switch an output, run a program. Without UI; the banner, the
/// sound and the popup stay with the window.
///
/// MeterController owns it and passes on its signals. What the actions need
/// from the session comes through Hooks, so this class knows neither the
/// recorder nor the port.
class AlarmActions : public QObject
{
  Q_OBJECT

public:
  struct Hooks
  {
    /// may a recording start now; the reason if not
    std::function<bool(QString *why)> mayStartRecording;
    /// is the meter's port open (a program that wants it closes it first)
    std::function<bool()> portOpen;
    /// hand the port to a program (true) or take it back (false)
    std::function<void(bool released)> releasePort;
    /// start the approved script @p name with more environment @p env;
    /// empty, or why it did not start
    std::function<QString(const QString &name, const QProcessEnvironment &env)> runScript;
  };

  explicit AlarmActions(const Hooks &hooks, QObject *parent);

  /// Runs the actions of a raised alarm. \a value is the reading that raised
  /// it, \a unit its unit.
  void raised(const Alarm &alarm, double value, const QString &unit);

  /// Runs the actions of an alarm that cleared (its clear script).
  void cleared(const Alarm &alarm, const QString &unit);

  /// The environment an alarm's script gets: QTDMM_ALARM (the name),
  /// QTDMM_ALARM_STATE (raised, cleared), QTDMM_ALARM_VALUE (the reading
  /// that raised it, empty when it cleared), QTDMM_ALARM_UNIT.
  static QProcessEnvironment scriptEnvironment(const Alarm &alarm, bool raised, double value, const QString &unit);

  /// an alarm's program has the port: a gap now is a pause, not a lost connection
  bool hasPort() const { return m_reopenAfter; }

Q_SIGNALS:
  void error(const QString &text);
  void info(const QString &text);
  void recordingRequested(bool start);
  void markRequested(const QColor &color, const QString &name, bool graph, bool table);
  /// switch the output @p channel (-1 all shown) of the device @p source
  void outputRequested(const QString &source, int channel, bool on, const QString &alarmTitle);

private:
  void runCommand(const Alarm &alarm, double value, const QString &unit);
  void runScript(const Alarm &alarm, const QString &script, const QProcessEnvironment &env);
  void runWithPort(const QString &title, const QString &program, const QStringList &args);

  Hooks     m_hooks;
  QProcess *m_external;                 ///< an alarm's program that wanted the port: one at a time
  bool      m_reopenAfter = false;      ///< it closed an open port: open it again when it ends
  bool      m_externalPending = false;  ///< planned, not started yet
};
