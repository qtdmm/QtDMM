// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "service/scriptargs.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>

class ScpiServer;
class ScriptRunner;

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

  /// Starts @p script; @p outputs: it may switch supplies and generators.
  /// The runner (output, finished) or null and why in @p error. It goes by
  /// itself once the script has ended (deleteLater after finished).
  ScriptRunner *run(const QString &script, const QStringList &arguments, bool outputs, QString *error = nullptr);
  /// The scripts running now.
  QList<ScriptRunner *> running() const { return m_runners; }
  /// What @p script asks on its command line, for the form before it runs:
  /// the script started with QTDMM_DESCRIBE=1 (the package answers and ends
  /// it before it does anything), at most @p timeoutMs. Kept by the file's
  /// contents; empty for a script without arguments or that does not say.
  ScriptArgs  describe(const QString &script, int timeoutMs = 5000);
  /// The names scripts reach the open devices by (INSTrument:CATalog?).
  QStringList deviceNames() const;
  /// Asks every script to end (ScriptRunner::stop()).
  void        stopAll();

Q_SIGNALS:
  void        runningChanged(int count);

private:
  void        ended(ScriptRunner *runner, const QString &token);

  ScpiServer *m_scpi;
  QList<ScriptRunner *> m_runners;
  QStringList m_interpreter;
  QString     m_packageDir;
  QHash<QString, ScriptArgs> m_described;   ///< by the script's SHA-256
};
