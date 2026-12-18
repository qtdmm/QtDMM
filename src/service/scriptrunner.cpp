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
  m_killTimer->setTimerType(Qt::PreciseTimer); // a coarse timer may fire up to 5 % early
  m_killTimer->setInterval(kStopGraceMs);
  connect(m_killTimer, &QTimer::timeout, m_process, &QProcess::kill);
  connect(m_process, &QProcess::readyReadStandardOutput, this, [this]
  {
    if (!m_lineMode)
    {
      Q_EMIT output(QString::fromUtf8(m_process->readAllStandardOutput()), false);
      return;
    }
    // a logic node's answers: whole lines, its prints go to stderr
    m_lineBuffer += m_process->readAllStandardOutput();
    for (qsizetype end = m_lineBuffer.indexOf('\n'); end >= 0; end = m_lineBuffer.indexOf('\n'))
    {
      const QByteArray line = m_lineBuffer.left(end).trimmed();
      m_lineBuffer.remove(0, end + 1);
      if (!line.isEmpty())
        Q_EMIT lineReceived(line);
    }
  });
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
  // QtDMM's package first: the one that fits this QtDMM; then the folders
  // the script may import from
  QStringList path;
  const QString package = m_packageDir.isEmpty() ? packageDir() : m_packageDir;
  if (!package.isEmpty())
    path << QDir::toNativeSeparators(package);
  for (const QString &dir : m_importDirs)
    path << QDir::toNativeSeparators(dir);
  const QString before = env.value("PYTHONPATH");
  if (!before.isEmpty())
    path << before;
  if (!path.isEmpty())
    env.insert("PYTHONPATH", path.join(QDir::listSeparator()));
  env.insert("PYTHONSAFEPATH", "1");    // Python 3.11+: no script folder, no cwd on sys.path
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

QStringList ScriptRunner::pythonArguments(const QString &script)
{
  // run through runpy from -c: no script folder on sys.path; -c puts the
  // working directory there as "" (before 3.11, which has PYTHONSAFEPATH)
  static const QString bootstrap = QStringLiteral(
    "import sys, runpy\n"
    "sys.argv = sys.argv[1:]\n"
    "sys.path[:] = [p for p in sys.path if p not in ('', '.')]\n"
    "try:\n"
    "    runpy.run_path(sys.argv[0], run_name='__main__')\n"
    "except (SystemExit, KeyboardInterrupt):\n"
    "    raise\n"
    "except BaseException as e:\n"
    // the traceback from the script on, as if it had been started directly
    "    tb = e.__traceback__\n"
    "    while tb and tb.tb_frame.f_code.co_filename != sys.argv[0]:\n"
    "        tb = tb.tb_next\n"
    "    if tb:\n"
    "        e = e.with_traceback(tb)\n"
    "    sys.excepthook(type(e), e, e.__traceback__)\n"
    "    sys.exit(1)\n");
  return { "-u", "-c", bootstrap, QFileInfo(script).absoluteFilePath() };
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
  m_process->setArguments(command.mid(1) + pythonArguments(m_script) + arguments);
  m_lineBuffer.clear();
  m_process->start();
  return true;
}

void ScriptRunner::send(const QByteArray &line)
{
  if (isRunning())
    m_process->write(line.endsWith('\n') ? line : line + '\n');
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
