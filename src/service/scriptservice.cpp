// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scriptservice.h"

#include "core/projectfolder.h"
#include "service/scpiserver.h"
#include "service/scriptrunner.h"

#include <QProcessEnvironment>

ScriptService::ScriptService(ScpiServer *scpi, QObject *parent)
  : QObject(parent)
  , m_scpi(scpi)
{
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

ScriptRunner *ScriptService::run(const QString &script, const QStringList &arguments, bool outputs, QString *error)
{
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
  const QString token = m_scpi->addToken(outputs);
  QProcessEnvironment extra;
  extra.insert("QTDMM_TOKEN", token);
  runner->setExtraEnvironment(extra);
  // finished: also for one that could not start
  connect(runner, &ScriptRunner::finished, this, [this, runner, token] { ended(runner, token); });
  m_runners << runner;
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
  if (!m_runners.removeOne(runner))
    return;
  runner->deleteLater();
  // the way in only while scripts run
  if (m_runners.isEmpty())
    m_scpi->stopLocal();
  Q_EMIT runningChanged(int(m_runners.size()));
}

void ScriptService::stopAll()
{
  for (ScriptRunner *r : std::as_const(m_runners))
    r->stop();
}

QStringList ScriptService::deviceNames() const
{
  return m_scpi->instrumentNames();
}
