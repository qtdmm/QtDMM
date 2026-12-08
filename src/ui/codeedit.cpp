// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/codeedit.h"

#include <QFontDatabase>
#include <QRegularExpression>
#include <QPainter>
#include <QTextBlock>

#include <climits>

/// The strip with the line numbers left of a CodeEdit.
class LineNumberArea : public QWidget
{
public:
  explicit LineNumberArea(CodeEdit *edit) : QWidget(edit), m_edit(edit) {}
  QSize sizeHint() const override { return { m_edit->lineNumberWidth(), 0 }; }

protected:
  void paintEvent(QPaintEvent *event) override { m_edit->paintNumbers(event); }

private:
  CodeEdit *m_edit;
};

CodeEdit::CodeEdit(QWidget *parent)
  : QPlainTextEdit(parent)
  , m_numbers(new LineNumberArea(this))
{
  setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  setLineWrapMode(QPlainTextEdit::NoWrap);
  setTabStopDistance(fontMetrics().horizontalAdvance(' ') * kIndent);
  connect(this, &QPlainTextEdit::blockCountChanged, this, [this] { setViewportMargins(lineNumberWidth(), 0, 0, 0); });
  connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy)
  {
    if (dy)
      m_numbers->scroll(0, dy);
    else
      m_numbers->update(0, rect.y(), m_numbers->width(), rect.height());
  });
  connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEdit::markCurrentLine);
  setViewportMargins(lineNumberWidth(), 0, 0, 0);
  markCurrentLine();
}

int CodeEdit::lineNumberWidth() const
{
  int digits = 1;
  for (int n = qMax(1, blockCount()); n >= 10; n /= 10)
    ++digits;
  return 8 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits);
}

void CodeEdit::resizeEvent(QResizeEvent *event)
{
  QPlainTextEdit::resizeEvent(event);
  const QRect r = contentsRect();
  m_numbers->setGeometry(r.left(), r.top(), lineNumberWidth(), r.height());
}

void CodeEdit::paintNumbers(QPaintEvent *event)
{
  QPainter p(m_numbers);
  const QPalette pal = palette();
  p.fillRect(event->rect(), pal.color(QPalette::AlternateBase));
  QTextBlock block = firstVisibleBlock();
  int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
  const int current = textCursor().blockNumber();
  while (block.isValid() && top <= event->rect().bottom())
  {
    const int bottom = top + qRound(blockBoundingRect(block).height());
    if (block.isVisible() && bottom >= event->rect().top())
    {
      p.setPen(block.blockNumber() == current ? pal.color(QPalette::Text) : pal.color(QPalette::PlaceholderText));
      p.drawText(0, top, m_numbers->width() - 4, fontMetrics().height(), Qt::AlignRight,
                 QString::number(block.blockNumber() + 1));
    }
    block = block.next();
    top = bottom;
  }
}

void CodeEdit::markCurrentLine()
{
  QTextEdit::ExtraSelection line;
  QColor c = palette().color(QPalette::Highlight);
  c.setAlpha(40);
  line.format.setBackground(c);
  line.format.setProperty(QTextFormat::FullWidthSelection, true);
  line.cursor = textCursor();
  line.cursor.clearSelection();
  setExtraSelections({ line });
  m_numbers->update();
}

void CodeEdit::goToLine(int line)
{
  const QTextBlock block = document()->findBlockByNumber(qMax(0, line - 1));
  if (!block.isValid())
    return;
  QTextCursor c(block);
  setTextCursor(c);
  centerCursor();
  setFocus();
}

namespace
{
/// The blocks of the selection (or the cursor's), first and last.
std::pair<QTextBlock, QTextBlock> selectedBlocks(const QTextCursor &c, QTextDocument *doc)
{
  QTextBlock first = doc->findBlock(c.selectionStart());
  QTextBlock last = doc->findBlock(c.selectionEnd());
  // a selection that ends at the start of a line leaves that line out
  if (c.hasSelection() && last != first && c.selectionEnd() == last.position())
    last = last.previous();
  return { first, last };
}
}

void CodeEdit::toggleComment()
{
  const auto [first, last] = selectedBlocks(textCursor(), document());
  // all commented: out; else in, at the smallest indent
  bool all = true;
  int indent = INT_MAX;
  for (QTextBlock b = first; b.isValid(); b = b.next())
  {
    const QString t = b.text();
    if (!t.trimmed().isEmpty())
    {
      all = all && t.trimmed().startsWith('#');
      indent = qMin(indent, int(t.size() - QString(t).remove(QRegularExpression("^\\s+")).size()));
    }
    if (b == last)
      break;
  }
  if (indent == INT_MAX)
    return;
  QTextCursor c(document());
  c.beginEditBlock();
  for (QTextBlock b = first; b.isValid(); b = b.next())
  {
    const QString t = b.text();
    if (!t.trimmed().isEmpty())
    {
      if (all)
      {
        const int at = int(t.indexOf('#'));
        c.setPosition(b.position() + at);
        c.setPosition(b.position() + at + (t.mid(at, 2) == "# " ? 2 : 1), QTextCursor::KeepAnchor);
        c.removeSelectedText();
      }
      else
      {
        c.setPosition(b.position() + indent);
        c.insertText("# ");
      }
    }
    if (b == last)
      break;
  }
  c.endEditBlock();
}

void CodeEdit::indentLines(bool back)
{
  const auto [first, last] = selectedBlocks(textCursor(), document());
  QTextCursor c(document());
  c.beginEditBlock();
  for (QTextBlock b = first; b.isValid(); b = b.next())
  {
    c.setPosition(b.position());
    if (back)
    {
      int n = 0;
      while (n < kIndent && n < b.text().size() && b.text()[n] == ' ')
        ++n;
      c.setPosition(b.position() + n, QTextCursor::KeepAnchor);
      c.removeSelectedText();
    }
    else
      c.insertText(QString(kIndent, ' '));
    if (b == last)
      break;
  }
  c.endEditBlock();
}

void CodeEdit::keyPressEvent(QKeyEvent *event)
{
  QTextCursor c = textCursor();
  if (event->key() == Qt::Key_Slash && (event->modifiers() & Qt::ControlModifier))
  {
    toggleComment();
    return;
  }
  if (event->key() == Qt::Key_Backtab || (event->key() == Qt::Key_Tab && c.hasSelection()))
  {
    indentLines(event->key() == Qt::Key_Backtab);
    return;
  }
  if (event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier)
  {
    // to the next step of four
    const int column = c.positionInBlock();
    c.insertText(QString(kIndent - column % kIndent, ' '));
    return;
  }
  if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && !(event->modifiers() & Qt::ShiftModifier))
  {
    // the indent of this line, one more after a ':'
    const QString line = c.block().text().left(c.positionInBlock());
    int indent = 0;
    while (indent < line.size() && line[indent] == ' ')
      ++indent;
    QString code = line;
    code.remove(QRegularExpression("#.*$"));
    if (code.trimmed().endsWith(':'))
      indent += kIndent;
    c.insertText("\n" + QString(indent, ' '));
    ensureCursorVisible();
    return;
  }
  if (event->key() == Qt::Key_Backspace && !c.hasSelection())
  {
    // in the indent: back to the step before
    const QString before = c.block().text().left(c.positionInBlock());
    if (!before.isEmpty() && before.trimmed().isEmpty())
    {
      const int remove = (before.size() - 1) % kIndent + 1;
      c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, remove);
      c.removeSelectedText();
      return;
    }
  }
  QPlainTextEdit::keyPressEvent(event);
}
