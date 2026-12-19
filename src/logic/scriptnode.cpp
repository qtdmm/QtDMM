// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "logic/scriptnode.h"

#include "core/projectfolder.h"
#include "core/siprefix.h"
#include "logic/formulanode.h"
#include "service/scriptlibrary.h"
#include "service/scriptrunner.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QTimer>

#include <cmath>

namespace
{
ScriptNode::RunnerSetup &runnerSetup()
{
  static ScriptNode::RunnerSetup setup;
  return setup;
}

ScriptNode::Started &startedHook()
{
  static ScriptNode::Started started;
  return started;
}
}

void ScriptNode::setRunnerSetup(RunnerSetup setup)
{
  runnerSetup() = std::move(setup);
}

void ScriptNode::setStarted(Started started)
{
  startedHook() = std::move(started);
}

ScriptNode::ScriptNode()
  : m_owner(std::make_unique<QObject>())
{
  m_timer = new QTimer(m_owner.get());
  m_timer->setSingleShot(true);
  QObject::connect(m_timer, &QTimer::timeout, m_owner.get(), [this] { onTimeout(); });
}

ScriptNode::~ScriptNode()
{
  m_running = false;
  stop();
}

QString ScriptNode::scriptPath() const
{
  if (m_script.isEmpty() || QFileInfo(m_script).isAbsolute())
    return m_script;
  return QDir(ScriptLibrary::projectDir(ProjectFolder::current())).absoluteFilePath(m_script);
}

QString ScriptNode::storedPath(const QString &path)
{
  const QString dir = ScriptLibrary::projectDir(ProjectFolder::current());
  if (path.isEmpty() || dir.isEmpty())
    return path;
  const QString relative = QDir(dir).relativeFilePath(path);
  return relative.startsWith(QLatin1String("..")) || QFileInfo(relative).isAbsolute() ? path : relative;
}

QList<ScriptNode::Template> ScriptNode::templates()
{
  return {
    { "thermostat.py", QCoreApplication::translate("ScriptNode", "Two-point control (hysteresis)"), QCoreApplication::translate("ScriptNode", "thermostat", "file name of a new script") },
    { "counter.py", QCoreApplication::translate("ScriptNode", "Counter: how often above a level"), QCoreApplication::translate("ScriptNode", "counter", "file name of a new script") },
    { "dewpoint.py", QCoreApplication::translate("ScriptNode", "Dew point from temperature and humidity"), QCoreApplication::translate("ScriptNode", "dewpoint", "file name of a new script") },
    { "moving_average.py", QCoreApplication::translate("ScriptNode", "Moving average, minimum and maximum"), QCoreApplication::translate("ScriptNode", "moving_average", "file name of a new script") },
    { "charge_phase.py", QCoreApplication::translate("ScriptNode", "Charge and discharge phase of a battery"), QCoreApplication::translate("ScriptNode", "charge_phase", "file name of a new script") },
  };
}

QString ScriptNode::blocksTemplate()
{
  return QStringLiteral("{\n  \"format\": 1,\n  \"blocks\": [\n    {\"type\": \"qtdmm_node\", \"x\": 40, \"y\": 60}\n  ]\n}\n");
}

QString ScriptNode::templateScript(const QString &file)
{
  if (QFile f(":/NodeTemplates/" + file); f.open(QIODevice::ReadOnly))
  {
    QString text = QString::fromUtf8(f.readAll());
    // the user's script: no copyright header of QtDMM's
    while (text.startsWith(QLatin1String("# Copyright")) || text.startsWith(QLatin1String("# SPDX")))
      text.remove(0, text.indexOf('\n') + 1);
    // the docstring: what it does in the user's language, the rest as a short help
    if (text.startsWith(QLatin1String("\"\"\"")))
    {
      const qsizetype end = text.indexOf(QLatin1String("\"\"\""), 3);
      QString title = file;
      for (const Template &t : templates())
        if (t.file == file)
          title = t.title;
      if (end > 0)
        text = "\"\"\"" + title + "\n\n"
               + QCoreApplication::translate("ScriptNode",
                   "QtDMM calls step(v, t) with every reading of the leading input.\n"
                   "v.v1 is the first input's main value, v.v1_2 its second value, v.v2 the\n"
                   "second input's ... (None when there is none); t is the time in s.\n"
                   "step() returns the outputs; a missing or None value is a gap.\n"
                   "print() goes to the script console.")
               + "\n" + text.mid(end);
    }
    return text;
  }
  return QStringLiteral(
    "\"\"\"A logic node: QtDMM calls step() with every reading of the leading input.\n"
    "\n"
    "v.v1 is the first input's main value, v.v1_2 its second value ... (None\n"
    "when there is none); t is the time in s since the node started. The\n"
    "outputs are the dict step() returns; one missing or None is a gap.\n"
    "\"\"\"\n"
    "import qtdmm.node as node\n"
    "\n"
    "ON_ABOVE = 25.5\n"
    "OFF_BELOW = 24.5\n"
    "state = {\"on\": False}\n"
    "\n"
    "\n"
    "@node.step\n"
    "def step(v, t):\n"
    "    if v.v1 is None:\n"
    "        return {}\n"
    "    if v.v1 > ON_ABOVE:\n"
    "        state[\"on\"] = True\n"
    "    elif v.v1 < OFF_BELOW:\n"
    "        state[\"on\"] = False\n"
    "    return {\"on\": 1.0 if state[\"on\"] else 0.0}\n"
    "\n"
    "\n"
    "node.run(outputs={\"on\": \"\"})\n");
}

bool ScriptNode::isAlive() const
{
  return m_runner && m_runner->isRunning();
}

void ScriptNode::setRunning(bool running)
{
  m_running = running;
  if (running)
    start();
  else
    stop();
}

void ScriptNode::start()
{
  stop();
  m_ready = false;
  m_asked.reset();
  m_waiting.reset();
  const QString path = scriptPath();
  if (path.isEmpty())
  {
    setProblem(QCoreApplication::translate("ScriptNode", "No script chosen."), QCoreApplication::translate("ScriptNode", "No script"));
    return;
  }
  auto *runner = new ScriptRunner(m_owner.get());
  // the setup first: it writes x.py of blocks that has none yet (R29-07)
  if (const QString refused = runnerSetup() ? runnerSetup()(*runner, path) : QString(); !refused.isEmpty())
  {
    delete runner;
    // the setup's refusal: a brief first line, then the whole sentence
    const qsizetype nl = refused.indexOf('\n');
    setProblem(nl < 0 ? refused : refused.mid(nl + 1), nl < 0 ? QString() : refused.left(nl));
    return;
  }
  if (!QFileInfo::exists(path))
  {
    delete runner;
    setProblem(QCoreApplication::translate("ScriptNode", "The script %1 is not there.").arg(QDir::toNativeSeparators(path)), QCoreApplication::translate("ScriptNode", "Script missing"));
    return;
  }
  runner->setLineMode(true);
  // only what the node adds: a copy of the whole environment would fix
  // PYTHONPATH and the rest at the time of the copy
  QProcessEnvironment extra = runner->extraEnvironment();
  extra.insert("QTDMM_NODE", "1");
  runner->setExtraEnvironment(extra);
  QObject::connect(runner, &ScriptRunner::lineReceived, m_owner.get(), [this](const QByteArray &line) { onLine(line); });
  QObject::connect(runner, &ScriptRunner::finished, m_owner.get(), [this, runner](int code, bool crashed)
  {
    if (runner != m_runner)
      return;
    m_timer->stop();
    m_ready = false;
    if (m_running)
    {
      setProblem(crashed ? QCoreApplication::translate("ScriptNode", "The script crashed.") : QCoreApplication::translate("ScriptNode", "The script ended (exit code %1).").arg(code),
                 QCoreApplication::translate("ScriptNode", "Script ended"));
      // what was asked: a gap
      if (const std::optional<Asked> asked = std::exchange(m_asked, std::nullopt))
        deliverLater({}, asked->t, asked->wall);
    }
  });
  m_runner = runner;
  setProblem(QCoreApplication::translate("ScriptNode", "The script starts..."));
  if (!runner->start(path))
  {
    setProblem(QCoreApplication::translate("ScriptNode", "The script does not start: %1").arg(runner->error()), QCoreApplication::translate("ScriptNode", "Script does not start"));
    return;
  }
  if (startedHook())
    startedHook()(runner, path);
}

void ScriptNode::stop()
{
  m_timer->stop();
  if (ScriptRunner *runner = m_runner)
  {
    m_runner = nullptr;
    runner->stop();
    // it goes when it ended (stop() kills it after its grace)
    QObject::connect(runner, &ScriptRunner::finished, runner, &QObject::deleteLater);
    if (!runner->isRunning())
      runner->deleteLater();
  }
  m_ready = false;
}

void ScriptNode::reset()
{
  // its state is the script's: a reset starts it anew
  m_start.reset();
  if (m_running)
    start();
}

LogicNode::Values ScriptNode::evaluate(const Context &ctx)
{
  if (!m_start)
    m_start = ctx.t;
  if (!m_ready || m_asked)
  {
    m_waiting = ctx;   // only the newest waits
    return {};
  }
  ask(ctx);
  return {};
}

void ScriptNode::ask(const Context &ctx)
{
  QJsonObject v;
  const auto take = [&v](const QString &name, const Reading &r)
  {
    if (!r.noNumber() && std::isfinite(r.value))
      v.insert(name, r.value);
  };
  for (int i = 0; i < ctx.values.size(); ++i)
    for (auto it = ctx.values[i].cbegin(); it != ctx.values[i].cend(); ++it)
      take(FormulaNode::inputName(i, it.key()), it.value());
  if (ctx.values.isEmpty())
    for (int i = 0; i < ctx.inputs.size(); ++i)
      if (ctx.inputs[i])
        take(FormulaNode::inputName(i), *ctx.inputs[i]);
  const qint64 seq = ++m_seq;
  const QJsonObject message { { "seq", seq }, { "t", (ctx.t - m_start.value_or(ctx.t)) / 1000.0 }, { "v", v } };
  m_asked = Asked { seq, ctx.t, ctx.wall };
  m_runner->send(QJsonDocument(message).toJson(QJsonDocument::Compact));
  m_timer->start(m_timeoutMs);
}

void ScriptNode::onLine(const QByteArray &line)
{
  const QJsonObject o = QJsonDocument::fromJson(line).object();
  if (o.contains("outputs"))
  {
    QList<Output> outputs;
    for (const QJsonValue &pair : o["outputs"].toArray())
      outputs << Output { pair.toArray().at(0).toString(), canonicalUnit(pair.toArray().at(1).toString()) };
    m_outputs = outputs;
    m_ready = true;
    setProblem(QString());
    if (std::optional<Context> waiting = std::exchange(m_waiting, std::nullopt))
      ask(*waiting);
    return;
  }
  if (!m_asked || o["seq"].toInteger() != m_asked->seq)
    return;   // too late: given up on already
  m_timer->stop();
  const Asked asked = *std::exchange(m_asked, std::nullopt);
  Values values;
  if (o.contains("error"))
    setProblem(QCoreApplication::translate("ScriptNode", "Error in the script: %1").arg(o["error"].toString()), QCoreApplication::translate("ScriptNode", "Script error"));
  else
  {
    setProblem(QString());
    const QJsonObject y = o["y"].toObject();
    for (const Output &out : std::as_const(m_outputs))
    {
      const QJsonValue value = y.value(out.name);
      // in the base unit of the output's unit, as a formula's
      const double factor = SiPrefix::factor(SiPrefix::split(out.unit).prefix);
      values << (value.isDouble() ? std::optional(value.toDouble() / factor) : std::nullopt);
    }
  }
  deliverLater(values, asked.t, asked.wall);
  if (std::optional<Context> waiting = std::exchange(m_waiting, std::nullopt))
    ask(*waiting);
}

void ScriptNode::onTimeout()
{
  const std::optional<Asked> asked = std::exchange(m_asked, std::nullopt);
  if (!asked)
    return;
  setProblem(QCoreApplication::translate("ScriptNode", "No answer from the script within %1 ms.").arg(m_timeoutMs), QCoreApplication::translate("ScriptNode", "Script too slow"));
  deliverLater({}, asked->t, asked->wall);
  if (std::optional<Context> waiting = std::exchange(m_waiting, std::nullopt))
    ask(*waiting);
}

void ScriptNode::setProblem(const QString &problem, const QString &brief)
{
  m_problem = problem;
  m_brief = brief;
}

QList<LogicNode::Control> ScriptNode::controls() const
{
  return { { QStringLiteral("alive"), QString(), QCoreApplication::translate("ScriptNode", "Lit while the script runs"), Control::Kind::Led },
           { QStringLiteral("restart"), QCoreApplication::translate("ScriptNode", "Restart"), QCoreApplication::translate("ScriptNode", "Starts the script anew: its state goes"), Control::Kind::Key } };
}

bool ScriptNode::checked(const QString &id) const
{
  return id == QLatin1String("alive") && isAlive();
}

void ScriptNode::press(const QString &id)
{
  if (id == QLatin1String("restart"))
    reset();
}

QJsonObject ScriptNode::parameters() const
{
  QJsonArray outputs;
  for (const Output &out : m_outputs)
    outputs << QJsonObject { { "name", out.name }, { "unit", out.unit } };
  return { { "script", m_script }, { "timeoutMs", m_timeoutMs }, { "outputs", outputs } };
}

QJsonObject ScriptNode::setUpParameters() const
{
  QJsonObject p = parameters();
  p.remove("outputs");
  return p;
}

void ScriptNode::setParameters(const QJsonObject &p)
{
  m_script = p["script"].toString();
  setTimeoutMs(p["timeoutMs"].toInt(kDefaultTimeoutMs));
  m_outputs.clear();
  for (const QJsonValue &v : p["outputs"].toArray())
    m_outputs << Output { v["name"].toString(), v["unit"].toString() };
}
