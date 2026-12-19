// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "logic/logicnode.h"
#include "service/scriptrunner.h"

#include <QElapsedTimer>
#include <QPointer>

class QTimer;

/// A logic node whose computation is a Python script (qtdmm.node): its
/// inputs as in a formula node (v1, v1.2 ...), its outputs what the
/// script's step() returns. The script runs as a process of its own while
/// the node runs; each computation is one JSON line to it and one back
/// (the protocol in tools/qtdmm-py/qtdmm/node.py).
///
/// - **Later:** evaluate() asks, the answer comes through deliverLater()
///   at the time asked for. While one is asked, a newer computation waits
///   and only the newest is asked next: a slow script falls behind by
///   leaving out readings, not by a queue.
/// - **Time limit:** no answer within timeoutMs(): a gap, problem() says
///   so; the late answer is dropped.
/// - **Errors:** an exception in step(): a gap and the error as problem(),
///   the script goes on. The script ending: problem(), its LED off;
///   "restart" (a key of its front panel) starts it again.
/// - **Outputs:** the names and units the script announces (node.run(outputs=...)),
///   kept in the parameters, so they are there before the script starts.
class ScriptNode : public LogicNode
{
public:
  static constexpr const char *kType = "script";
  static constexpr int kDefaultTimeoutMs = 200;

  ScriptNode();
  ~ScriptNode() override;

  QString type() const override { return QString::fromLatin1(kType); }
  QList<Output> outputs() const override { return m_outputs; }
  Values evaluate(const Context &ctx) override;
  bool takesDevices() const override { return true; }
  bool deliversLater() const override { return true; }
  void setRunning(bool running) override;
  void reset() override;
  QString problem() const override { return m_problem; }
  QString problemBrief() const override { return m_brief; }
  QList<Control> controls() const override;
  bool checked(const QString &id) const override;
  void press(const QString &id) override;
  QJsonObject parameters() const override;
  /// Without the outputs: what the script announces is no other set-up.
  QJsonObject setUpParameters() const override;
  void setParameters(const QJsonObject &p) override;

  /// The script, absolute or relative to the open project's scripts.
  QString     script() const { return m_script; }
  void        setScript(const QString &path) { m_script = path; }
  /// The script's path as it runs: relative ones in the project's scripts.
  QString     scriptPath() const;
  /// @p path as stored: relative when it is in the open project's scripts
  /// (the project may move), else as it is.
  static QString storedPath(const QString &path);
  /// A template to start a node script from: its file in the templates,
  /// what it does (translated) and a name for the new script.
  struct Template
  {
    QString file;
    QString title;
    QString name;
  };
  static QList<Template> templates();
  /// The text of the template @p file (tools/qtdmm-py/examples/nodes, in
  /// the binary); a switch with hysteresis on v1 when there is none.
  /// The Python of template @p file, for a user's script: without the
  /// copyright header, its docstring in the user's language.
  static QString templateScript(const QString &file = QStringLiteral("thermostat.py"));
  /// A new script of blocks for a node: the start block Logic node.
  static QString blocksTemplate();
  int         timeoutMs() const { return m_timeoutMs; }
  void        setTimeoutMs(int ms) { m_timeoutMs = qMax(10, ms); }
  void        setOutputs(const QList<Output> &outputs) { m_outputs = outputs; }
  /// Whether its process runs (the LED).
  bool        isAlive() const;
  /// The process, for its output (the script console); null while none.
  ScriptRunner *runner() const { return m_runner; }

  /// How a node's process for @p script is set up (interpreter, package,
  /// connection, token): set once by the script service; without, the
  /// defaults. Empty: set up; else why it may not run (not trusted).
  using RunnerSetup = std::function<QString(ScriptRunner &runner, const QString &script)>;
  static void setRunnerSetup(RunnerSetup setup);
  /// Called when a node's process starts, to show its output (the console).
  using Started = std::function<void(ScriptRunner *runner, const QString &script)>;
  static void setStarted(Started started);

private:
  void        start();
  void        stop();
  void        ask(const Context &ctx);
  void        onLine(const QByteArray &line);
  void        onTimeout();
  void        setProblem(const QString &problem, const QString &brief = QString());

  QString     m_script;
  int         m_timeoutMs = kDefaultTimeoutMs;
  QList<Output> m_outputs;
  QString     m_problem;
  QString     m_brief;
  QPointer<ScriptRunner> m_runner;
  std::unique_ptr<QObject> m_owner;   ///< parent of the runner and the timer
  QTimer     *m_timer = nullptr;
  bool        m_ready = false;        ///< its outputs announced
  bool        m_running = false;      ///< the runner wants it
  qint64      m_seq = 0;
  std::optional<qint64> m_start;      ///< t of its first computation
  /// The computation asked now (seq, t, wall), and the newest waiting.
  struct Asked
  {
    qint64 seq;
    qint64 t;
    qint64 wall;
  };
  std::optional<Asked> m_asked;
  std::optional<Context> m_waiting;
};
