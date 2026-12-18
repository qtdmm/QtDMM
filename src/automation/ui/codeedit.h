// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPlainTextEdit>

/// The text of a script in the script editor: line numbers at the left, the
/// current line marked, Tab as four spaces (Shift+Tab back), a new line
/// indented as the one before (one step more after a ':'), Ctrl+/ comments
/// the selected lines in or out. Marks the bracket that belongs to the one at
/// the cursor and every place of the text searched for.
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
  /// Moves the selected lines (or the cursor's) one line up or down.
  void        moveLines(bool up);
  /// Copies the selected lines (or the cursor's) below themselves.
  void        duplicateLines();

  /// The font of the text and the line numbers; the tab width follows.
  void        setCodeFont(const QFont &font);
  void        setShowWhitespace(bool on);
  void        setShowLineNumbers(bool on);
  void        setMarkCurrentLine(bool on);
  /// A thin line after @p column characters; 0 for none.
  void        setMarginColumn(int column);
  /// Removes the blanks at the ends of the lines, one step to undo.
  void        trimLines();
  /// Marks every place of @p text; empty marks none.
  void        setSearch(const QString &text, bool caseSensitive);
  int         searchHits() const { return int(m_hits.size()); }
  /// The position of the bracket belonging to the one at @p position; -1
  /// for none. Brackets in strings and comments do not count.
  int         matchingBracket(int position) const;

Q_SIGNALS:
  /// Ins was pressed: insert or overwrite (the window sets it for all tabs).
  void        overwriteToggled();
  /// Ctrl and the mouse wheel: @p steps up (larger) or down.
  void        zoomRequested(int steps);

protected:
  void        keyPressEvent(QKeyEvent *event) override;
  void        paintEvent(QPaintEvent *event) override;
  void        resizeEvent(QResizeEvent *event) override;
  void        wheelEvent(QWheelEvent *event) override;

private:
  friend class LineNumberArea;
  void        paintNumbers(QPaintEvent *event);
  void        updateMargins();
  /// Searches again (the text or what is searched for changed).
  void        updateHits();
  /// The marks: current line, places found, the pair of brackets.
  void        updateMarks();

  QWidget    *m_numbers;
  QString     m_search;
  bool        m_searchCase = false;
  bool        m_markLine = true;
  int         m_margin = 0;
  QList<QTextCursor> m_hits;
};
