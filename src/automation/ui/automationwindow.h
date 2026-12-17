// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMainWindow>

class BlockModel;
class BlockRegistry;
class FlyoutView;
class QListWidget;
class PythonHighlighter;
class QAction;
class QPlainTextEdit;
class QStackedWidget;
class QUndoStack;
class WorkspaceView;

/// Categories, flyout, workspace and the generated Python side by side;
/// or, for a script written in Python, just its code. A script goes from
/// blocks to Python (convertToPython()), never back.
class AutomationWindow : public QMainWindow
{
  Q_OBJECT
public:
  explicit AutomationWindow(const BlockRegistry *registry, QWidget *parent = nullptr);

  /// What the window edits.
  enum class Mode { Blocks, Python };

  /// A .blocks.json in blocks mode, anything else as Python.
  bool openFile(const QString &fileName);
  Mode mode() const
  {
    return m_mode;
  }
  /// Blocks become their Python, the blocks are gone from the window (the
  /// file saved stays as it was); without @p ask no question first.
  bool convertToPython(bool ask = true);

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
  void newScript();
  void setMode(Mode mode);
  bool isModified() const;
  void setUnmodified();
  void exportPython();
  void loadSample(const QString &resource);

  BlockModel *m_model;
  QUndoStack *m_undo;
  WorkspaceView *m_workspace;
  FlyoutView *m_flyout;
  QListWidget *m_categories;
  QPlainTextEdit *m_code;
  QPlainTextEdit *m_python;          ///< the script in Python mode, editable
  PythonHighlighter *m_highlighter;
  QStackedWidget *m_pages;           ///< the blocks, or the Python
  QAction *m_undoAct = nullptr, *m_redoAct = nullptr;
  QList<QAction *> m_blockActions;   ///< only for blocks: zoom, clean up, samples, export, convert
  Mode m_mode = Mode::Blocks;
  QString m_fileName;
  QString m_suggested;               ///< the name Save as offers while there is no file (x.py for x.blocks.json)
};
