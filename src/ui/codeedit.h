// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPlainTextEdit>

/// The text of a script in the script editor: line numbers at the left, the
/// current line marked, Tab as four spaces (Shift+Tab back), a new line
/// indented as the one before (one step more after a ':'), Ctrl+/ comments
/// the selected lines in or out.
class CodeEdit : public QPlainTextEdit
{
  Q_OBJECT
public:
  explicit CodeEdit(QWidget *parent = nullptr);

  static constexpr int kIndent = 4;

  int         lineNumberWidth() const;
  /// Puts the cursor at the start of line @p line (1 = the first) and shows it.
  void        goToLine(int line);
  /// Ctrl+/: comments the lines of the selection (or the cursor's) in or out.
  void        toggleComment();
  /// Indents (or with @p back: unindents) the selected lines by one step.
  void        indentLines(bool back);

protected:
  void        keyPressEvent(QKeyEvent *event) override;
  void        resizeEvent(QResizeEvent *event) override;

private:
  friend class LineNumberArea;
  void        paintNumbers(QPaintEvent *event);
  void        markCurrentLine();

  QWidget    *m_numbers;
};
