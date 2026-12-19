// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "service/scriptlibrary.h"

#include <QMenu>
#include <QSet>
#include <functional>

struct ScriptArgs;
class ScriptConsole;
class ScriptEditor;
class ScriptRunner;
class ScriptService;
class Settings;

/// The menu of the toolbar button Scripts: the scripts of the project, one's
/// own and the examples, each to run (with its arguments), to let switch
/// outputs or not, to open in an editor; the running ones to stop; a new
/// script, the folders and the Python interpreter. Built anew each time it
/// opens: the folders may have changed.
class ScriptsMenu : public QMenu
{
  Q_OBJECT
public:
  /// The property of a button action that is on the toolbar (not key only).
  static constexpr char kToolbarProperty[] = "scriptOnToolbar";
  static constexpr char kNameProperty[] = "scriptName";
  static constexpr char kRunTipProperty[] = "scriptRunTip";

  /// @p project: the open project's folder now (empty for none).
  ScriptsMenu(ScriptService *service, Settings *settings, std::function<QString()> project, QWidget *parent);

  /// Runs @p entry: asks first for a project's script not trusted yet and
  /// whether it may switch outputs (once per script), then its form.
  /// @p started gets the runner, null when it did not start; perhaps later
  /// (the script is asked for its arguments without waiting). Its output
  /// goes to the console unless @p toConsole is false (the editor shows it).
  void        run(const ScriptLibrary::Entry &entry, bool toConsole = true,
                  std::function<void(ScriptRunner *)> started = {});
  /// The entry of @p path: project, own or example by its folder (own for another).
  ScriptLibrary::Entry entryFor(const QString &path) const;
  /// Opens @p path in the script editor.
  void        edit(const QString &path);
  /// The scripts with a button or a key, as actions (rebuilt by
  /// updateButtons()): those on the toolbar flagged "toolbar".
  QList<QAction *> buttons() const { return m_buttons; }
  /// Builds buttons() anew from the settings and the folders (the project changed).
  void        updateButtons();
  /// Run or stop icon on each script button, as its script runs.
  void        updateButtonStates();
  ScriptConsole *console() const { return m_console; }
  ScriptEditor *editor() const { return m_editor; }
  /// Where new and copied scripts go: scripts/ of the open project (the
  /// default one too), else one's own folder.
  QString     targetDir() const;
  /// Copies the example into targetDir() (asks before replacing) and opens it.
  void        copyExample(const ScriptLibrary::Entry &entry);
  /// The setting Scripts/interpreter to the service (at the start, after a change).
  void        applyInterpreter();
  /// The settings were applied: interpreter and editor take them.
  void        applySettings();

  /// The logic nodes running @p path started anew, their number (a node's
  /// script runs as a node, not from the menu or F5).
  void        setNodeRestart(std::function<int(const QString &path)> restart) { m_restartNodes = std::move(restart); }
  /// Whether @p path is a logic node's script (it imports qtdmm.node).
  static bool isNodeScript(const QString &path);

Q_SIGNALS:
  /// buttons() changed: the toolbar takes them again.
  void        buttonsChanged();
  /// The page "Scripts" of the settings is wanted (interpreter, editor).
  void        settingsRequested();
  /// A script was written into or removed from @p dir (the project's view
  /// shows a folder made only now).
  void        scriptsChanged(const QString &dir);

private:
  std::function<int(const QString &)> m_restartNodes;
  static QString changedMeanwhile();
  /// run() once the arguments it asks for are known: the form, the start.
  ScriptRunner *runWithForm(const ScriptLibrary::Entry &entry, const ScriptArgs &form, bool toConsole);
  void        rebuild();
  void        addEntries(QMenu *menu, const QString &title, const QList<ScriptLibrary::Entry> &entries);
  /// Asks for a name over @p window, writes the script and opens it.
  void        newScript(QWidget *window);
  /// Moves the script to the trash after asking; its button and key go.
  void        remove(const ScriptLibrary::Entry &entry);
  void        chooseShortcut(const ScriptLibrary::Entry &entry);

  ScriptService *m_service;
  Settings   *m_settings;
  std::function<QString()> m_project;
  ScriptLibrary m_library;
  ScriptConsole *m_console;
  ScriptEditor *m_editor;
  QList<QAction *> m_buttons;
  QSet<QString> m_describing;   ///< scripts asked for their arguments now
  bool m_savingTrusted = false; ///< the file the editor writes now was trusted before
};
