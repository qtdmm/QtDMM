// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "automation/ui/automationdocument.h"

#include <QMainWindow>

class BlockRegistry;
class FindBar;
class QAction;
class QTabWidget;
class QUndoGroup;

/// The editor: one AutomationDocument per tab, one toolbar for the
/// current tab. Undo and redo follow the current tab (QUndoGroup).
class AutomationWindow : public QMainWindow
{
  Q_OBJECT
public:
  explicit AutomationWindow(const BlockRegistry *registry, QWidget *parent = nullptr);

  /// Opens @p fileName in a tab; a file open already gets its tab shown.
  bool openFile(const QString &fileName);
  /// The tab shown; there is always one.
  AutomationDocument *current() const;
  int count() const;

protected:
  void closeEvent(QCloseEvent *e) override;

private:
  void buildActions();
  AutomationDocument *addDocument();
  /// The current tab if it is new and untouched, else a new one.
  AutomationDocument *freeDocument();
  bool closeTab(int index);
  void updateTab(AutomationDocument *doc);
  void updateActions();
  void open();
  void newScript();
  void chooseLine();

  const BlockRegistry *m_registry;
  QTabWidget *m_tabs;
  QUndoGroup *m_undoGroup;
  FindBar *m_findBar = nullptr;
  QAction *m_undoAct = nullptr, *m_redoAct = nullptr;
  QList<QAction *> m_blockActions;   ///< only for blocks: undo, redo, clean up, samples, export, edit as Python
  QList<QAction *> m_pythonActions;  ///< only for Python: find, replace, go to line
};
