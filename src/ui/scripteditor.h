// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>
#include <QPointer>
#include <functional>
#include <memory>

#include "ui/editoroptions.h"

class QMenu;
class CodeEdit;
class AutomationDocument;
class BlockRegistry;
class FindBar;
class QFileSystemWatcher;
class QLabel;
class QTabWidget;
class QToolButton;
class QTextBrowser;
class ScriptRunner;
class Settings;

/// The script editor: a window of its own (not in the bench), a tab per
/// file. Python highlighted, line numbers, find and replace, a status line
/// (cursor, insert or overwrite, line ends, zoom); Run (F5) saves
/// and starts the script through the Scripts menu (trust, outputs), its
/// output below the text with the lines of a traceback as links to the line.
/// A file changed outside is read again (asked when changed here too).
/// A .blocks.json opens as blocks (AutomationDocument of the automation
/// editor); its "Edit as Python" makes a Python tab of it, x.py next to it.
class ScriptEditor : public QMainWindow
{
  Q_OBJECT
public:
  /// Starts the saved file @p path (its form first, if it asks for one) and
  /// calls back with the runner, null when it did not start; perhaps later.
  using Runner = std::function<void(const QString &path, std::function<void(ScriptRunner *)> started)>;

  ScriptEditor(Settings *settings, Runner runner, std::function<QStringList()> deviceNames, QWidget *parent);
  ~ScriptEditor() override;

  /// Opens @p path in a tab (the one it has already); false when it cannot be read.
  bool        open(const QString &path);
  /// Closes the tab of @p path without asking (the file was deleted).
  void        discard(const QString &path);
  /// Saves the current tab; false when it could not.
  bool        save();
  /// Saves the current tab as @p path, which the tab then shows.
  bool        saveAs(const QString &path);
  /// Saves every changed tab; false when one could not.
  bool        saveAll();
  /// The names of the alarms, offered in the alarm fields of blocks.
  void        setAlarmNames(std::function<QStringList()> names) { m_alarmNames = std::move(names); }
  /// The folder Open starts in without a file open.
  void        setFolder(std::function<QString()> folder) { m_folder = std::move(folder); }
  /// Typing replaces the text (Ins), in every tab.
  void        setOverwrite(bool on);
  /// The size of the text in percent of the font's, kept in the settings.
  void        setZoom(int percent);
  int         zoom() const { return m_zoom; }
  /// Takes the settings (EditorOptions) anew, for every tab.
  void        applyOptions();
  /// Runs the current tab's script (saved first).
  void        run();
  void        stop();

  /// For tests: the editor of the current tab (null for blocks), the
  /// blocks of the current tab (null for Python), its output, the tabs.
  CodeEdit   *currentEdit() const;
  AutomationDocument *currentBlocks() const;
  QTextBrowser *currentOutput() const;
  int         fileCount() const;
  QString     currentPath() const;
  /// The Python of @p blocks as F5 writes it next to the blocks: a head
  /// saying so, with a hash of the code, then the code.
  static QString generatedPython(const QString &blocksName, const QString &code);
  /// @p path is a file generatedPython() wrote and nobody changed since.
  static bool isUntouchedGenerated(const QString &path);
  /// The Scripts menu runs blocks: x.py from the saved @p blocksPath, as F5
  /// writes it (asked before replacing a file that is not ours, on @p ask);
  /// empty when not written.
  /// With @p error: no message box and no question; why it failed goes
  /// there (a script node starting while a bench loads, R29-08).
  QString writeBlocksPython(const QString &blocksPath, QWidget *ask, QString *error = nullptr);
  /// The line of a traceback that names @p file: its line number, else 0.
  static int  tracebackLine(const QString &line, const QString &file);
  /// Opens @p path in the system's editor; false when none opened it. On
  /// Windows a .py opens with "Edit" (else Notepad): opening it would run it.
  static bool openExternally(const QString &path);

Q_SIGNALS:
  /// The tab's file @p path is written next, there or under a new name
  /// (saved()): is it trusted as it is now?
  void        saving(const QString &path);
  /// A file was saved here.
  void        saved(const QString &path);
  /// F5 on blocks wrote @p python, the Python of @p blocks (trusted as the
  /// blocks are).
  void        generated(const QString &blocks, const QString &python);
  /// File, New: a new script is wanted (ScriptsMenu asks for its name).
  void        newRequested();
  /// View, Editor settings: the page "Scripts" of the settings is wanted.
  void        settingsRequested();
  /// The View menu changed settings the page "Scripts" shows too.
  void        optionsChanged();

protected:
  void        closeEvent(QCloseEvent *event) override;
  void        changeEvent(QEvent *event) override;

private:
  struct Tab;
  void        buildToolBar();
  /// After the tool bar, whose actions the menus show too.
  void        buildMenus();
  void        buildStatusBar();
  /// An action of the menus that works on the current tab's text.
  QAction    *editAction(QMenu *menu, const QString &text, const QKeySequence &key, std::function<void(CodeEdit *)> work,
                         bool changes = true);
  /// A tab for @p abs, its text empty: Python, or with @p blocks the blocks.
  Tab        *addTab(const QString &abs, bool blocks);
  /// "Edit as Python" of a tab of blocks: a Python tab with the code,
  /// unsaved, x.py next to the blocks (a free name); the blocks tab goes.
  void        blocksToPython(Tab *tab);
  bool        isModified(const Tab *tab) const;
  /// F5 on blocks: x.py from x.blocks.json (asked before replacing a file
  /// that is not an untouched one of ours); empty when not written.
  QString     writePython(Tab *tab);
  /// x.py next to @p blocksPath with @p code and the head; generated() then.
  QString     writeGenerated(const QString &blocksPath, const QString &code, QWidget *ask, QString *error = nullptr);
  BlockRegistry *registry();
  /// Reads the file of @p tab into its editor; false when it cannot be read.
  bool        load(Tab *tab);
  /// Writes the text of @p tab to @p path.
  bool        write(const Tab *tab, const QString &path);
  /// What the window offers, as the current tab allows it.
  void        updateActions();
  void        updateStatus();
  /// Font and look of the settings on @p tab, at the zoom.
  void        applyView(const Tab *tab);
  void        chooseFile();
  void        chooseSaveAs();
  void        chooseLine();
  Tab        *tabOf(int index) const;
  Tab        *current() const;
  bool        saveTab(Tab *tab);
  /// Asks to save a changed tab; false when the user cancelled.
  bool        maySave(Tab *tab);
  void        closeTab(int index);
  void        updateTitle(Tab *tab);
  void        fileChanged(const QString &path);
  void        appendOutput(Tab *tab, const QString &text, bool isError);
  /// Shows the output of @p runner, started for @p path, in @p t.
  void        attachRun(Tab *t, const QString &path, ScriptRunner *runner);
  /// The open devices in @p menu: one inserts qd.device("<name>").
  void        fillDeviceMenu(QMenu *menu);

  Settings   *m_settings;
  Runner      m_runner;
  std::function<QStringList()> m_deviceNames;
  std::function<QStringList()> m_alarmNames;
  std::function<QString()> m_folder;
  EditorOptions m_options;
  QTabWidget *m_tabs;
  QList<Tab *> m_open;
  std::unique_ptr<BlockRegistry> m_registry;   ///< the blocks, loaded with the first tab of blocks
  QFileSystemWatcher *m_watcher;
  FindBar    *m_findBar = nullptr;
  QAction    *m_saveAction = nullptr;
  QAction    *m_findAction = nullptr;
  QAction    *m_externalAction = nullptr;
  QAction    *m_runAction = nullptr;
  QAction    *m_stopAction = nullptr;
  QAction    *m_outputAction = nullptr;
  QAction    *m_wrapAction = nullptr;
  QAction    *m_whitespaceAction = nullptr;
  QList<QAction *> m_tabActions;      ///< only with a tab
  QList<QAction *> m_changeActions;   ///< only with a tab that may be changed
  QList<QAction *> m_blockActions;    ///< of these, the ones a tab of blocks has too
  QToolButton *m_position = nullptr;
  QToolButton *m_insertMode = nullptr;
  QToolButton *m_zoomButton = nullptr;
  QLabel     *m_lineEnds = nullptr;
  QLabel     *m_encoding = nullptr;
  bool        m_overwrite = false;
  int         m_zoom = 100;
};
