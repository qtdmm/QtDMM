// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scriptservice.h"

#include "logic/scriptnode.h"

#include "core/projectfolder.h"
#include "core/settings.h"
#include "service/scpidevice.h"
#include "service/scpiserver.h"
#include "service/scriptlibrary.h"
#include "service/scriptrunner.h"

#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTimer>

ScriptService::ScriptService(ScpiServer *scpi, QObject *parent)
  : QObject(parent)
  , m_scpi(scpi)
{
  // a script node's process: the interpreter, package and folders of the
  // scripts, the connection with a token of its own; no outputs (S2: the
  // node's permission)
  // a refusal may start with a brief first line (ScriptNode::problemBrief())
  ScriptNode::setRunnerSetup([self = QPointer<ScriptService>(this)](ScriptRunner &runner, const QString &script) -> QString
  {
    if (!self)
      return QString();
    // blocks next to it: their Python first, as a run from the menu writes it
    // (not over a hand-changed x.py, which runs as it is)
    if (const QString blocks = script.endsWith(QLatin1String(".py")) ? script.chopped(3) + QStringLiteral(".blocks.json") : QString();
        self->m_blocksWriter && !blocks.isEmpty() && QFileInfo::exists(blocks)
        && (!QFileInfo::exists(script) || ScriptLibrary::isGeneratedFromBlocks(script)))
      if (const QString why = self->m_blocksWriter(blocks); !why.isEmpty())
        return why;
    // as a script from the menu: a project's only once trusted
    bool outputs = false;
    if (self->m_settings)
    {
      ScriptLibrary library(self->m_settings);
      const ScriptLibrary::Entry entry = self->entryOf(script);
      if (!library.isTrusted(entry))
        // a brief first line for the display, then the whole sentence (R4-1)
        return library.wasTrusted(entry.path)
                 ? tr("Script changed") + '\n' + tr("The script %1 was changed outside QtDMM: allow it again in the node's settings.").arg(entry.name)
                 : tr("Script not allowed") + '\n' + tr("The script %1 came with the project and is not trusted yet: allow it in the node's settings.").arg(entry.name);
      outputs = library.mayUseOutputs(entry.path);
    }
    runner.setInterpreter(self->m_interpreter);
    if (!self->m_packageDir.isEmpty())
      runner.setPackageDir(self->m_packageDir);
    runner.setProject(ProjectFolder::current());
    runner.setImportDirs(self->importDirs());
    if (self->m_scpi && self->m_scpi->startLocal())
    {
      runner.setServer(QStringLiteral("127.0.0.1"), self->m_scpi->localPort());
      const QString token = self->m_scpi->addToken(outputs);
      QProcessEnvironment extra;
      extra.insert("QTDMM_TOKEN", token);
      runner.setExtraEnvironment(extra);
      // valid while it runs
      QObject::connect(&runner, &ScriptRunner::finished, self.data(), [self, token]
      {
        if (self && self->m_scpi)
          self->m_scpi->removeToken(token);
      });
      QObject::connect(&runner, &QObject::destroyed, self.data(), [self, token]
      {
        if (self && self->m_scpi)
          self->m_scpi->removeToken(token);
      });
    }
    return QString();
  });
}

ScriptService::~ScriptService()
{
  // the runners kill their scripts as they go (ScriptRunner's destructor);
  // their finished() must not reach ended() any more
  const QList<ScriptRunner *> runners = std::exchange(m_runners, {});
  for (ScriptRunner *r : runners)
    r->disconnect(this);
  qDeleteAll(runners);
}

ScriptRunner *ScriptService::run(const QString &script, const QStringList &arguments, bool outputs, QString *error,
                                 const QProcessEnvironment &env)
{
  // one run per script: a second would fight the first over the devices
  if (runnerOf(script))
  {
    if (error)
      *error = tr("The script is running already.");
    return nullptr;
  }
  if (!m_scpi->startLocal())
  {
    if (error)
      *error = tr("QtDMM could not open the connection for scripts.");
    return nullptr;
  }
  auto *runner = new ScriptRunner(this);
  runner->setInterpreter(m_interpreter);
  if (!m_packageDir.isEmpty())
    runner->setPackageDir(m_packageDir);
  runner->setServer(QStringLiteral("127.0.0.1"), m_scpi->localPort());
  runner->setProject(ProjectFolder::current());
  runner->setImportDirs(importDirs());
  const QString token = m_scpi->addToken(outputs);
  QProcessEnvironment extra = env;
  extra.insert("QTDMM_TOKEN", token);
  runner->setExtraEnvironment(extra);
  // what it prints and how it ends, for QTDMM:SCRipt:STATe? and :OUTPut?
  const QString path = QFileInfo(script).absoluteFilePath();
  m_last[path] = Last{};
  connect(runner, &ScriptRunner::output, this, [this, path](const QString &text, bool)
  {
    QString &out = m_last[path].output;
    out += text;
    if (out.size() > kOutputKeep)
      out = out.right(kOutputKeep);
  });
  connect(runner, &ScriptRunner::finished, this, [this, path](int code, bool crashed)
  {
    m_last[path].exit = crashed ? -1 : code;
  });
  // finished: also for one that could not start
  connect(runner, &ScriptRunner::finished, this, [this, runner, token] { ended(runner, token); });
  m_runners << runner;
  m_tokens.insert(runner, token);
  if (!runner->start(script, arguments))
  {
    if (error)
      *error = runner->error();
    ended(runner, token);
    return nullptr;
  }
  Q_EMIT runningChanged(int(m_runners.size()));
  return runner;
}

void ScriptService::ended(ScriptRunner *runner, const QString &token)
{
  m_scpi->removeToken(token);
  m_tokens.remove(runner);
  if (!m_runners.removeOne(runner))
    return;
  runner->deleteLater();
  // the way in only while scripts run
  if (m_runners.isEmpty())
    m_scpi->stopLocal();
  Q_EMIT runningChanged(int(m_runners.size()));
}

int ScriptService::stopAll(const QString &except)
{
  int n = 0;
  const QList<ScriptRunner *> runners = m_runners;
  for (ScriptRunner *r : runners)
    if (except.isEmpty() || m_tokens.value(r) != except)
    {
      r->stop();
      ++n;
    }
  return n;
}

QStringList ScriptService::deviceNames() const
{
  return m_scpi->instrumentNames();
}

QStringList ScriptService::alarmNames() const
{
  QStringList names;
  for (const QPointer<ScpiDevice> &d : m_scpi->devices())
    if (d)
      names << d->alarmNames();
  names.removeDuplicates();
  names.sort(Qt::CaseInsensitive);
  return names;
}

QList<ScriptArgs::Instrument> ScriptService::instruments() const
{
  const QStringList ids = m_scpi->instrumentNames();
  const QList<QPointer<ScpiDevice>> devices = m_scpi->devices();
  QList<ScriptArgs::Instrument> out;
  for (int i = 0; i < ids.size() && i < devices.size(); ++i)
  {
    const ScpiDevice *d = devices[i];
    if (!d || ids[i].isEmpty())
      continue;
    out << ScriptArgs::Instrument{ ids[i], d->name(), d->connected(), d->powerSupply() != nullptr,
                                   d->functionGenerator() != nullptr, d->hasUnit(QStringLiteral("V")) };
  }
  return out;
}

std::optional<ScriptArgs> ScriptService::prepareDescribe(const QString &script, QProcess &p, QString *hash)
{
  *hash = ScriptLibrary::hashOf(script);
  if (hash->isEmpty())
    return ScriptArgs();
  if (const auto it = m_described.constFind(*hash); it != m_described.cend())
    return *it;
  // started only when the package can stop it at parse_args(): a script
  // with argparse but without qtdmm would run through
  {
    QFile f(script);
    if (!f.open(QIODevice::ReadOnly))
      return ScriptArgs();
    static const QRegularExpression usesPackage(R"((^|\n)\s*(import\s+([\w.]+(\s+as\s+\w+)?\s*,\s*)*qtdmm\b|from\s+qtdmm\b))");
    const QString text = QString::fromUtf8(f.readAll());
    if (!text.contains("ArgumentParser") || !text.contains(usesPackage))
    {
      m_described.insert(*hash, {});
      return ScriptArgs();
    }
  }
  const QStringList command = m_interpreter.isEmpty() ? ScriptRunner::defaultInterpreter() : m_interpreter;
  if (command.isEmpty())
    return ScriptArgs();
  // the runner's interpreter and environment, without a connection
  ScriptRunner runner;
  runner.setInterpreter(m_interpreter);
  if (!m_packageDir.isEmpty())
    runner.setPackageDir(m_packageDir);
  runner.setImportDirs(importDirs());
  QProcessEnvironment env = runner.environment();
  env.insert("QTDMM_DESCRIBE", "1");
  env.remove("QTDMM_RUNNER");
  env.remove("QTDMM_TOKEN");
  env.insert("QTDMM_PORT", "1");   // should it still connect: to nothing
  p.setProcessEnvironment(env);
  p.setWorkingDirectory(QFileInfo(script).absolutePath());
  p.setProgram(command.first());
  p.setArguments(command.mid(1) + ScriptRunner::pythonArguments(script));
  p.setStandardInputFile(QProcess::nullDevice());
  return std::nullopt;
}

ScriptArgs ScriptService::describe(const QString &script, int timeoutMs)
{
  QProcess p;
  QString hash;
  if (const std::optional<ScriptArgs> now = prepareDescribe(script, p, &hash))
    return *now;
  p.start();
  if (!p.waitForFinished(timeoutMs))
  {
    // a script without the package runs on: not ours to wait for
    p.kill();
    p.waitForFinished(1000);
    return {};
  }
  const ScriptArgs args = ScriptArgs::fromOutput(p.readAllStandardOutput());
  m_described.insert(hash, args);
  return args;
}

void ScriptService::describeAsync(const QString &script, QObject *context, std::function<void(const ScriptArgs &)> done,
                                  int timeoutMs)
{
  auto *p = new QProcess(this);
  QString hash;
  if (const std::optional<ScriptArgs> now = prepareDescribe(script, *p, &hash))
  {
    delete p;
    done(*now);
    return;
  }
  // the answer when it comes, nothing after timeoutMs: the window goes on meanwhile
  auto *timer = new QTimer(p);
  timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, p, &QProcess::kill);
  const QPointer<QObject> guard(context);
  const auto finish = [this, p, hash, guard, done = std::move(done)](bool ok)
  {
    ScriptArgs args;
    if (ok)
    {
      args = ScriptArgs::fromOutput(p->readAllStandardOutput());
      m_described.insert(hash, args);
    }
    p->deleteLater();
    if (guard)
      done(args);
  };
  connect(p, &QProcess::finished, this, [finish, timer](int, QProcess::ExitStatus status)
  {
    finish(timer->isActive() && status == QProcess::NormalExit);
  });
  connect(p, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e)
  {
    if (e == QProcess::FailedToStart)
      finish(false);
  });
  timer->start(timeoutMs);
  p->start();
}

QStringList ScriptService::importDirs() const
{
  // one's own folder: its scripts import their neighbours, any script one's
  // own modules. Not a project's folder: it may come from anyone, and its
  // neighbours are not what was trusted
  if (!m_settings)
    return {};
  return { ScriptLibrary::ownDir(m_settings->configDir()) };
}

void ScriptService::setContext(Settings *settings, std::function<QString()> project)
{
  m_settings = settings;
  m_project = std::move(project);
}

QList<ScriptLibrary::Entry> ScriptService::catalog() const
{
  if (!m_settings)
    return {};
  // blocks only once their Python is written (F5 or the Scripts menu):
  // without a window nobody could be asked before replacing a file
  QList<ScriptLibrary::Entry> all = ScriptLibrary::list(m_project ? m_project() : QString(), m_settings->configDir());
  all.removeIf([](const ScriptLibrary::Entry &e) { return !e.blocks.isEmpty() && !QFileInfo::exists(e.path); });
  return all;
}

ScriptLibrary::Entry ScriptService::entryOf(const QString &path) const
{
  const QFileInfo fi(path);
  for (const ScriptLibrary::Entry &e : catalog())
    if (QFileInfo(e.path) == fi)
      return e;
  return { fi.absoluteFilePath(), fi.completeBaseName(), ScriptLibrary::Project };
}

ScriptLibrary::Entry ScriptService::find(const QString &name) const
{
  QString wanted = name.trimmed();
  if (wanted.endsWith(".py", Qt::CaseInsensitive))
    wanted.chop(3);
  std::optional<ScriptLibrary::Origin> origin;
  static const std::pair<const char *, ScriptLibrary::Origin> prefixes[] = {
    { "project/", ScriptLibrary::Project }, { "own/", ScriptLibrary::Own }, { "example/", ScriptLibrary::Example } };
  for (const auto &[prefix, o] : prefixes)
    if (wanted.startsWith(QLatin1String(prefix), Qt::CaseInsensitive))
    {
      origin = o;
      wanted = wanted.mid(int(qstrlen(prefix)));
    }
  // the list is project, own, examples: the first that fits
  for (const ScriptLibrary::Entry &e : catalog())
    if ((!origin || e.origin == *origin) && e.name.compare(wanted, Qt::CaseInsensitive) == 0)
      return e;
  return {};
}

ScriptService::Start ScriptService::runApproved(const ScriptLibrary::Entry &entry,
                                                const std::optional<QStringList> &arguments, QString *error,
                                                const QProcessEnvironment &env)
{
  if (entry.path.isEmpty() || !m_settings)
    return Start::Unknown;
  const ScriptLibrary library(m_settings);
  // only what was approved on the screen: nobody may be there to ask
  if (!library.isTrusted(entry) || !library.outputsDecided(entry.path))
    return Start::NotApproved;
  if (runnerOf(entry.path))
    return Start::Running;
  // nobody started it by hand: no outputs while the emergency off holds
  const bool outputs = library.mayUseOutputs(entry.path) && !m_scpi->remoteLocked();
  ScriptRunner *runner = run(entry.path, arguments ? *arguments : library.arguments(entry.path), outputs, error, env);
  if (!runner)
    return Start::Failed;
  Q_EMIT remoteStarted(runner, entry.name);
  return Start::Started;
}

ScriptRunner *ScriptService::runnerOf(const QString &path) const
{
  const QString abs = QFileInfo(path).absoluteFilePath();
  for (ScriptRunner *r : m_runners)
    if (r->script() == abs && r->isRunning())
      return r;
  return nullptr;
}

std::optional<int> ScriptService::lastExit(const QString &path) const
{
  return m_last.value(QFileInfo(path).absoluteFilePath()).exit;
}

QString ScriptService::lastOutput(const QString &path) const
{
  return m_last.value(QFileInfo(path).absoluteFilePath()).output;
}
