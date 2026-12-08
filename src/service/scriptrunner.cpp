// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scriptrunner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

ScriptRunner::ScriptRunner(QObject *parent)
  : QObject(parent)
  , m_process(new QProcess(this))
  , m_killTimer(new QTimer(this))
{
  m_killTimer->setSingleShot(true);
  m_killTimer->setInterval(kStopGraceMs);
  connect(m_killTimer, &QTimer::timeout, m_process, &QProcess::kill);
  connect(m_process, &QProcess::readyReadStandardOutput, this,
          [this] { Q_EMIT output(QString::fromUtf8(m_process->readAllStandardOutput()), false); });
  connect(m_process, &QProcess::readyReadStandardError, this,
          [this] { Q_EMIT output(QString::fromUtf8(m_process->readAllStandardError()), true); });
  connect(m_process, &QProcess::started, this, &ScriptRunner::started);
  connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status)
  {
    m_killTimer->stop();
    Q_EMIT finished(code, status == QProcess::CrashExit);
  });
  connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e)
  {
    // a script that could not start does not finish: say so as it would
    if (e == QProcess::FailedToStart)
    {
      m_error = m_process->errorString();
      Q_EMIT output(m_error + '\n', true);
      Q_EMIT finished(-1, true);
    }
  });
}

ScriptRunner::~ScriptRunner()
{
  // QtDMM closes: the script goes too (its connection drops, outputs off)
  if (isRunning())
  {
    m_process->kill();
    m_process->waitForFinished(1000);
  }
}

QString ScriptRunner::packageDir()
{
  const QString app = QCoreApplication::applicationDirPath();
  for (const QString &dir : { app + "/../share/qtdmm/python", app + "/../Resources/python", app + "/python" })
    if (QFileInfo::exists(dir + "/qtdmm/__init__.py"))
      return QDir::cleanPath(dir);
  return {};
}

QStringList ScriptRunner::defaultInterpreter()
{
  // python3 on Linux, macOS, BSD; on Windows the launcher py, else python
  if (const QString p = QStandardPaths::findExecutable("python3"); !p.isEmpty())
    return { p };
  if (const QString p = QStandardPaths::findExecutable("py"); !p.isEmpty())
    return { p, "-3" };
  if (const QString p = QStandardPaths::findExecutable("python"); !p.isEmpty())
    return { p };
  return {};
}

void ScriptRunner::setServer(const QString &host, quint16 port)
{
  m_host = host;
  m_port = port;
}

QProcessEnvironment ScriptRunner::environment() const
{
  QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
  const QString package = m_packageDir.isEmpty() ? packageDir() : m_packageDir;
  if (!package.isEmpty())
  {
    // QtDMM's package first: the one that fits this QtDMM
    const QString before = env.value("PYTHONPATH");
    env.insert("PYTHONPATH", QDir::toNativeSeparators(package)
                               + (before.isEmpty() ? QString() : QDir::listSeparator() + before));
  }
  env.insert("QTDMM_HOST", m_host);
  env.insert("QTDMM_PORT", QString::number(m_port));
  env.insert("QTDMM_RUNNER", "1");
  if (!m_project.isEmpty())
    env.insert("QTDMM_PROJECT", QDir::toNativeSeparators(m_project));
  env.insert("PYTHONUNBUFFERED", "1");    // output as it comes
  env.insert("PYTHONIOENCODING", "utf-8");
  for (const QString &key : m_extra.keys())
    env.insert(key, m_extra.value(key));
  return env;
}

bool ScriptRunner::start(const QString &script, const QStringList &arguments)
{
  m_error.clear();
  if (isRunning())
  {
    m_error = tr("The script is running already.");
    return false;
  }
  const QStringList command = m_interpreter.isEmpty() ? defaultInterpreter() : m_interpreter;
  if (command.isEmpty())
  {
    m_error = tr("No Python found: install Python 3 or set the interpreter in the settings.");
    return false;
  }
  const QFileInfo fi(script);
  m_script = fi.absoluteFilePath();
  m_process->setProcessEnvironment(environment());
  m_process->setWorkingDirectory(fi.absolutePath());
  m_process->setProgram(command.first());
  m_process->setArguments(command.mid(1) + QStringList{ "-u", m_script } + arguments);
  m_process->start();
  return true;
}

void ScriptRunner::stop()
{
  if (!isRunning())
    return;
  // the package turns the closed stdin into KeyboardInterrupt
  m_process->closeWriteChannel();
  m_killTimer->start();
}

bool ScriptRunner::isRunning() const
{
  return m_process->state() != QProcess::NotRunning;
}
