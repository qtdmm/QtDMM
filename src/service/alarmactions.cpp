// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/alarmactions.h"

#include <QProcess>
#include <QTimer>

#include "ui/engnumbervalidator.h"

AlarmActions::AlarmActions(const Hooks &hooks, QObject *parent)
  : QObject(parent)
  , m_hooks(hooks)
  , m_external(new QProcess(this))
{
  // an alarm's program that had the port to itself has ended: the meter again
  connect(m_external, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus)
  {
    Q_EMIT info(tr("%1 ended with exit code %2").arg(m_external->program()).arg(exitCode));
    if (m_reopenAfter)
    {
      m_reopenAfter = false;
      m_hooks.releasePort(false);
    }
  });
}

void AlarmActions::raised(const Alarm &alarm, double value, const QString &unit)
{
  QString why;
  if (alarm.recorder == Alarm::RecorderStart && m_hooks.mayStartRecording(&why))
    Q_EMIT recordingRequested(true);
  else if (alarm.recorder == Alarm::RecorderStart)
    Q_EMIT info(tr("%1: %2").arg(Alarm::title(alarm.name), why));
  else if (alarm.recorder == Alarm::RecorderStop)
    Q_EMIT recordingRequested(false);
  if (alarm.markGraph || alarm.markTable)
    Q_EMIT markRequested(alarm.color, Alarm::title(alarm.name), alarm.markGraph, alarm.markTable);
  if (!alarm.command.isEmpty())
    runCommand(alarm, value, unit);
}

void AlarmActions::runCommand(const Alarm &alarm, double value, const QString &unit)
{
  QString cmd = alarm.command;
  cmd.replace("%v", EngNumberValidator::engText(value)).replace("%u", unit).replace("%n", alarm.name);
  QStringList args = QProcess::splitCommand(cmd);
  if (args.isEmpty())
    return;
  const QString program = args.takeFirst();
  const QString title = Alarm::title(alarm.name);
  if (!alarm.disconnect)
  {
    if (!QProcess::startDetached(program, args))
      Q_EMIT error(tr("%1: could not run %2").arg(title, program));
  }
  else if (m_externalPending || m_external->state() != QProcess::NotRunning)
    Q_EMIT error(tr("%1: %2 is still running").arg(title, m_external->program()));
  else
    runWithPort(title, program, args);
}

// "Disconnect first": the program has the port to itself, the meter comes
// back when it has ended. Not at once: the alarm raised while the reader is
// still on the frame of the port that would close.
void AlarmActions::runWithPort(const QString &title, const QString &program, const QStringList &args)
{
  m_externalPending = true;   // a second alarm in the meantime waits for it
  m_external->setProgram(program);
  QTimer::singleShot(0, this, [this, title, program, args]
  {
    m_externalPending = false;
    m_reopenAfter = m_hooks.portOpen();
    if (m_reopenAfter)
      m_hooks.releasePort(true);
    m_external->start(program, args);
    if (!m_external->waitForStarted(3000))
    {
      Q_EMIT error(tr("%1: could not run %2").arg(title, program));
      if (m_reopenAfter)
      {
        m_reopenAfter = false;
        m_hooks.releasePort(false);
      }
    }
  });
}
