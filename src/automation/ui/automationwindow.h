// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>

class BlockModel;
class BlockRegistry;
class FlyoutView;
class QListWidget;
class QPlainTextEdit;
class QUndoStack;
class WorkspaceView;

/// Categories, flyout, workspace and the generated Python side by side.
class AutomationWindow : public QMainWindow
{
  Q_OBJECT
public:
  explicit AutomationWindow(const BlockRegistry *registry, QWidget *parent = nullptr);

  bool openFile(const QString &fileName);

protected:
  void closeEvent(QCloseEvent *e) override;

private:
  void buildActions();
  void updateCode();
  void updateTitle();
  bool maybeSave();
  bool save();
  bool saveAs();
  void open();
  void newWorkspace();
  void exportPython();
  void loadSample(const QString &resource);

  BlockModel *m_model;
  QUndoStack *m_undo;
  WorkspaceView *m_workspace;
  FlyoutView *m_flyout;
  QListWidget *m_categories;
  QPlainTextEdit *m_code;
  QString m_fileName;
};
