// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>
#include <QPointer>
#include <functional>

class QMenu;
class CodeEdit;
class QCheckBox;
class QFileSystemWatcher;
class QLineEdit;
class QTabWidget;
class QTextBrowser;
class ScriptRunner;
class Settings;

/// The script editor: a window of its own (not in the bench), a tab per
/// file. Python highlighted, line numbers, find and replace; Run (F5) saves
/// and starts the script through the Scripts menu (trust, outputs), its
/// output below the text with the lines of a traceback as links to the line.
/// A file changed outside is read again (asked when changed here too).
class ScriptEditor : public QMainWindow
{
  Q_OBJECT
public:
  /// Starts the saved file @p path (its form first, if it asks for one) and
  /// calls back with the runner, null when it did not start; perhaps later.
  using Runner = std::function<void(const QString &path, std::function<void(ScriptRunner *)> started)>;

  ScriptEditor(Settings *settings, Runner runner, std::function<QStringList()> deviceNames, QWidget *parent);

  /// Opens @p path in a tab (the one it has already); false when it cannot be read.
  bool        open(const QString &path);
  /// Closes the tab of @p path without asking (the file was deleted).
  void        discard(const QString &path);
  /// Saves the current tab; false when it could not.
  bool        save();
  /// Runs the current tab's script (saved first).
  void        run();
  void        stop();

  /// For tests: the editor of the current tab, its output, the tabs.
  CodeEdit   *currentEdit() const;
  QTextBrowser *currentOutput() const;
  int         fileCount() const;
  QString     currentPath() const;
  /// The line of a traceback that names @p file: its line number, else 0.
  static int  tracebackLine(const QString &line, const QString &file);
  /// Opens @p path in the system's editor; false when none opened it. On
  /// Windows a .py opens with "Edit" (else Notepad): opening it would run it.
  static bool openExternally(const QString &path);

Q_SIGNALS:
  /// A file was saved here: written by the user (ScriptLibrary::trust()).
  void        saved(const QString &path);

protected:
  void        closeEvent(QCloseEvent *event) override;

private:
  struct Tab;
  Tab        *tabOf(int index) const;
  Tab        *current() const;
  bool        saveTab(Tab *tab);
  /// Asks to save a changed tab; false when the user cancelled.
  bool        maySave(Tab *tab);
  void        closeTab(int index);
  void        updateTitle(Tab *tab);
  void        fileChanged(const QString &path);
  void        find(bool backwards);
  void        replace(bool all);
  void        showFind(bool replace);
  void        appendOutput(Tab *tab, const QString &text, bool isError);
  /// Shows the output of @p runner, started for @p path, in @p t.
  void        attachRun(Tab *t, const QString &path, ScriptRunner *runner);
  /// The open devices in @p menu: one inserts qd.device("<name>").
  void        fillDeviceMenu(QMenu *menu);

  Settings   *m_settings;
  Runner      m_runner;
  std::function<QStringList()> m_deviceNames;
  QTabWidget *m_tabs;
  QList<Tab *> m_open;
  QFileSystemWatcher *m_watcher;
  QWidget    *m_findBar;
  QLineEdit  *m_find;
  QLineEdit  *m_replace;
  QWidget    *m_replaceRow;
  QCheckBox  *m_case;
  QAction    *m_runAction;
  QAction    *m_stopAction;
};
