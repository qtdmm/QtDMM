// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QTabWidget;
class ScriptRunner;

/// The output of the scripts QtDMM runs, in a window of its own (not in
/// the bench): a tab per run with what the script printed (errors in red),
/// how it ended, and Stop while it runs. A tab stays after the script
/// ended until it is closed.
class ScriptConsole : public QWidget
{
  Q_OBJECT
public:
  explicit ScriptConsole(QWidget *parent = nullptr);

  /// A tab for @p runner, named @p name; the window comes to the front
  /// unless @p show is false (a script node: it starts with the bench; its
  /// restart replaces its tab).
  void        addRun(ScriptRunner *runner, const QString &name, bool show = true);
  /// Tabs, for tests.
  int         runCount() const;
  QString     textOf(int index) const;

private:
  QTabWidget *m_tabs;
};
