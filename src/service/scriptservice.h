// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "service/scriptargs.h"
#include "service/scriptlibrary.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QProcessEnvironment>
#include <QStringList>

#include <functional>
#include <optional>

class QProcess;
class ScpiServer;
class ScriptRunner;
class Settings;

/// The scripts QtDMM runs (ServiceHost's): each a ScriptRunner that reaches
/// QtDMM through the SCPI server's local listener - open while a script
/// runs, whatever the settings say about the server itself - with a token
/// of its own. The token decides whether that script may switch outputs.
class ScriptService : public QObject
{
  Q_OBJECT
public:
  explicit ScriptService(ScpiServer *scpi, QObject *parent = nullptr);
  ~ScriptService() override;

  /// The interpreter for new scripts ("py", "-3"); empty: ScriptRunner's default.
  void        setInterpreter(const QStringList &command) { m_interpreter = command; }
  /// Overrides where the package qtdmm comes from (tests).
  void        setPackageDir(const QString &dir) { m_packageDir = dir; }

  /// Where the scripts and what is known of them are: the settings
  /// (ScriptLibrary) and the open project's folder now.
  void        setContext(Settings *settings, std::function<QString()> project);
  /// The scripts there are now (project, own, examples); empty without setContext().
  QList<ScriptLibrary::Entry> catalog() const;
  /// The entry @p name stands for: "name", or "project/name", "own/name",
  /// "example/name"; a bare name the project's first, then one's own, then
  /// the examples. Null path when there is none.
  ScriptLibrary::Entry find(const QString &name) const;
  /// The entry of the script at @p path: project, own or example by its
  /// folder; anywhere else a project's (asked about before it runs).
  ScriptLibrary::Entry entryOf(const QString &path) const;
  /// Writes the Python of the blocks at the path given, without asking
  /// anyone; why it could not, else empty. A script node runs x.py: brought up to date from x.blocks.json
  /// before it starts (R29-02). Set by the UI, which holds the blocks.
  using BlocksWriter = std::function<QString(const QString &blocksPath)>;
  void setBlocksWriter(BlocksWriter writer) { m_blocksWriter = std::move(writer); }

  /// How a start without asking anyone went (QTDMM:SCRipt:RUN).
  enum class Start { Started, Unknown, NotApproved, Running, Failed };
  /// Starts @p entry only as approved on the screen before: a project's
  /// script trusted as it is now, the question about outputs answered;
  /// nothing is asked. @p arguments: as given, else the last ones (the
  /// form's). remoteStarted() for the window that shows its output.
  /// @p env: more environment for the script (an alarm's QTDMM_ALARM...).
  Start       runApproved(const ScriptLibrary::Entry &entry, const std::optional<QStringList> &arguments,
                          QString *error = nullptr, const QProcessEnvironment &env = {});
  /// The script at @p path runs now.
  ScriptRunner *runnerOf(const QString &path) const;
  /// The exit code of its last run (-1 crashed or stopped), none before one.
  std::optional<int> lastExit(const QString &path) const;
  /// The end of what it printed in its last or current run (at most kOutputKeep).
  QString     lastOutput(const QString &path) const;
  static constexpr int kOutputKeep = 4096;

  /// Starts @p script; @p outputs: it may switch supplies and generators.
  /// The runner (output, finished) or null and why in @p error. It goes by
  /// itself once the script has ended (deleteLater after finished).
  ScriptRunner *run(const QString &script, const QStringList &arguments, bool outputs, QString *error = nullptr,
                    const QProcessEnvironment &env = {});
  /// The scripts running now.
  QList<ScriptRunner *> running() const { return m_runners; }
  /// What @p script asks on its command line, for the form before it runs:
  /// the script started with QTDMM_DESCRIBE=1 (the package answers and ends
  /// it before it does anything), at most @p timeoutMs. Kept by the file's
  /// contents; empty for a script without arguments or that does not say.
  ScriptArgs  describe(const QString &script, int timeoutMs = 5000);
  /// The same without waiting: @p done gets the answer, at once when it is
  /// known, else when the script answered (empty after @p timeoutMs);
  /// not when @p context is gone by then.
  void        describeAsync(const QString &script, QObject *context, std::function<void(const ScriptArgs &)> done,
                            int timeoutMs = 5000);
  /// The names scripts reach the open devices by (INSTrument:CATalog?).
  QStringList deviceNames() const;
  /// The names of the alarms of all devices, each once, sorted.
  QStringList alarmNames() const;
  /// The devices for a script's form: SCPI name, name, connected, kind.
  QList<ScriptArgs::Instrument> instruments() const;
  /// Asks every script to end (ScriptRunner::stop()), but for the one with
  /// the token @p except; how many.
  int         stopAll(const QString &except = {});

Q_SIGNALS:
  void        runningChanged(int count);
  /// A script was started without the menu (QTDMM:SCRipt:RUN): show its output.
  void        remoteStarted(ScriptRunner *runner, const QString &name);

private:
  BlocksWriter m_blocksWriter;
  /// Folders a script may import from (ScriptRunner::setImportDirs()).
  QStringList importDirs() const;
  /// describe()'s start: the answer when there is one without asking the
  /// script, else nullopt and @p p ready to start; @p hash the file's.
  std::optional<ScriptArgs> prepareDescribe(const QString &script, QProcess &p, QString *hash);
  void        ended(ScriptRunner *runner, const QString &token);

  ScpiServer *m_scpi;
  QList<ScriptRunner *> m_runners;
  QHash<const ScriptRunner *, QString> m_tokens;   ///< of those running
  QStringList m_interpreter;
  QString     m_packageDir;
  QHash<QString, ScriptArgs> m_described;   ///< by the script's SHA-256
  Settings   *m_settings = nullptr;
  std::function<QString()> m_project;
  struct Last
  {
    std::optional<int> exit;
    QString output;
  };
  QHash<QString, Last> m_last;               ///< by the script's path
};
