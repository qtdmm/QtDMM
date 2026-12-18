// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QVector>
#include <QWidget>

#include <functional>

class BlockModel;
class CodeEdit;
class BlockRegistry;
class FlyoutView;
class PythonHighlighter;
class QListWidget;
class QPlainTextEdit;
class QStackedWidget;
class QUndoStack;
class WorkspaceView;

/// One script of the editor, one tab of AutomationWindow: categories,
/// flyout, workspace and the generated Python side by side; or, for a
/// script written in Python, just its code. A script goes from blocks to
/// Python (convertToPython()), never back. Owns its model and undo stack.
class AutomationDocument : public QWidget
{
  Q_OBJECT
public:
  explicit AutomationDocument(const BlockRegistry *registry, QWidget *parent = nullptr);
  ~AutomationDocument() override;

  /// What the document holds.
  enum class Mode { Blocks, Python };
  Mode mode() const
  {
    return m_mode;
  }
  QUndoStack *undoStack() const
  {
    return m_undo;
  }
  WorkspaceView *workspace() const
  {
    return m_workspace;
  }
  /// The text of a script in Python (Python mode).
  CodeEdit *pythonEdit() const
  {
    return m_python;
  }
  /// Names to pick in fields with "suggest" (devices, alarms): the host's.
  void setSuggestions(std::function<QStringList(const QString &kind)> suggestions);
  /// Zoom: the blocks, or the Python's font; @p factor 0 resets.
  void zoomBy(double factor);
  /// The file, empty while there is none (new, converted, sample).
  QString fileName() const
  {
    return m_fileName;
  }
  /// The tab's text: the file's name or "untitled".
  QString title() const;
  bool isModified() const;
  /// New and untouched: a file opened may take its place.
  bool isPristine() const;

  /// A .blocks.json as blocks, anything else as Python; a resource
  /// (":/…", the samples) gets no file name.
  bool openFile(const QString &fileName);
  /// Empty blocks, or a Python script with the import and connect lines.
  void newScript(Mode mode);
  bool save();
  bool saveAs();
  /// Saves under @p path, which the document then has (a host's own Save as).
  bool saveTo(const QString &path);
  /// What save() writes: the blocks as JSON, or the Python.
  QByteArray contents() const;
  /// The Python of the blocks (Blocks mode), or the text (Python mode).
  QString python() const;
  /// Blocks mode: the Python and, in @p lineBlocks, the block id of each of
  /// its lines (0: none); see PythonGenerator::lineBlocks().
  QString python(QVector<int> *lineBlocks) const;
  /// Asks to save when modified; false if the user cancelled.
  bool maybeSave();
  void exportPython();
  /// "Edit as Python": blocks become their Python, the blocks are gone
  /// (the file saved stays as it was); without @p ask no question first.
  bool convertToPython(bool ask = true);

signals:
  /// Title or modified state changed.
  void titleChanged();
  /// Blocks or Python: the window shows its actions for it.
  void modeChanged();

private:
  void updateCode();
  void setMode(Mode mode);
  void setUnmodified();

  BlockModel *m_model;
  QUndoStack *m_undo;
  WorkspaceView *m_workspace;
  FlyoutView *m_flyout;
  QListWidget *m_categories;
  QPlainTextEdit *m_code;
  CodeEdit *m_python;                ///< the script in Python mode, editable
  PythonHighlighter *m_highlighter;
  QStackedWidget *m_pages;           ///< the blocks, or the Python
  Mode m_mode = Mode::Blocks;
  QString m_fileName;
  int m_pythonZoom = 100;           ///< percent of the font's size
  QString m_suggested;               ///< the name Save as offers while there is no file (x.py for x.blocks.json)
};
