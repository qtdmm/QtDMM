// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/codeedit.h"

#include "automation/ui/pythonhighlighter.h"

#include <QFontDatabase>
#include <QRegularExpression>
#include <QPainter>
#include <QTextBlock>
#include <QTextLayout>
#include <QWheelEvent>

#include <algorithm>
#include <climits>

namespace
{
constexpr int kMaxHits = 2000;   ///< places marked at most
}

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
  setLineWrapMode(QPlainTextEdit::NoWrap);
  setCodeFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEdit::updateMargins);
  connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &rect, int dy)
  {
    if (dy)
      m_numbers->scroll(0, dy);
    else
      m_numbers->update(0, rect.y(), m_numbers->width(), rect.height());
  });
  connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEdit::updateMarks);
  connect(this, &QPlainTextEdit::textChanged, this, [this]
  {
    if (!m_search.isEmpty())
      updateHits();
  });
  updateMarks();
}

void CodeEdit::setCodeFont(const QFont &font)
{
  setFont(font);
  setTabStopDistance(fontMetrics().horizontalAdvance(' ') * kIndent);
  updateMargins();
}

void CodeEdit::setShowWhitespace(bool on)
{
  QTextOption option = document()->defaultTextOption();
  option.setFlags(option.flags().setFlag(QTextOption::ShowTabsAndSpaces, on));
  document()->setDefaultTextOption(option);
}

void CodeEdit::updateMargins()
{
  setViewportMargins(lineNumberWidth(), 0, 0, 0);
  const QRect r = contentsRect();
  m_numbers->setGeometry(r.left(), r.top(), lineNumberWidth(), r.height());
}

void CodeEdit::setShowLineNumbers(bool on)
{
  m_numbers->setVisible(on);
  updateMargins();
}

void CodeEdit::setMarkCurrentLine(bool on)
{
  m_markLine = on;
  updateMarks();
}

void CodeEdit::setMarginColumn(int column)
{
  m_margin = column;
  viewport()->update();
}

void CodeEdit::paintEvent(QPaintEvent *event)
{
  QPlainTextEdit::paintEvent(event);
  if (m_margin <= 0)
    return;
  const QFontMetricsF metrics(font());
  const int x = qRound(contentOffset().x() + document()->documentMargin() + metrics.horizontalAdvance(' ') * m_margin);
  QColor c = palette().color(QPalette::Text);
  c.setAlpha(50);
  QPainter p(viewport());
  p.setPen(c);
  p.drawLine(x, event->rect().top(), x, event->rect().bottom());
}

void CodeEdit::trimLines()
{
  QTextCursor c(document());
  c.beginEditBlock();
  for (QTextBlock b = document()->begin(); b.isValid(); b = b.next())
  {
    const QString text = b.text();
    int end = int(text.size());
    while (end > 0 && text[end - 1].isSpace())
      --end;
    if (end == text.size())
      continue;
    c.setPosition(b.position() + end);
    c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    c.removeSelectedText();
  }
  c.endEditBlock();
}

int CodeEdit::lineNumberWidth() const
{
  // isHidden(): also right before the window is shown
  if (m_numbers->isHidden())
    return 0;
  int digits = 1;
  for (int n = qMax(1, blockCount()); n >= 10; n /= 10)
    ++digits;
  return 8 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * qMax(3, digits);
}

void CodeEdit::resizeEvent(QResizeEvent *event)
{
  QPlainTextEdit::resizeEvent(event);
  updateMargins();
}

void CodeEdit::wheelEvent(QWheelEvent *event)
{
  if (!(event->modifiers() & Qt::ControlModifier))
  {
    QPlainTextEdit::wheelEvent(event);
    return;
  }
  if (const int dy = event->angleDelta().y(); dy != 0)
    Q_EMIT zoomRequested(dy > 0 ? 1 : -1);
  event->accept();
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

void CodeEdit::setSearch(const QString &text, bool caseSensitive)
{
  m_search = text;
  m_searchCase = caseSensitive;
  updateHits();
}

void CodeEdit::updateHits()
{
  m_hits.clear();
  if (!m_search.isEmpty())
  {
    QTextDocument::FindFlags flags;
    if (m_searchCase)
      flags |= QTextDocument::FindCaseSensitively;
    for (QTextCursor hit = document()->find(m_search, 0, flags); !hit.isNull() && m_hits.size() < kMaxHits;
         hit = document()->find(m_search, hit, flags))
      m_hits << hit;
  }
  updateMarks();
}

namespace
{
/// Whether the character at @p column of @p block is in a string or comment.
bool isLiteral(const QTextBlock &block, int column)
{
  const QList<QTextLayout::FormatRange> formats = block.layout()->formats();
  return std::any_of(formats.cbegin(), formats.cend(), [column](const QTextLayout::FormatRange &r)
  {
    return column >= r.start && column < r.start + r.length && r.format.boolProperty(PythonHighlighter::kLiteralProperty);
  });
}
}

int CodeEdit::matchingBracket(int position) const
{
  static const QString kOpen = QStringLiteral("([{"), kClose = QStringLiteral(")]}");
  QTextBlock block = document()->findBlock(position);
  int column = position - block.position();
  if (!block.isValid() || column >= block.text().size() || isLiteral(block, column))
    return -1;
  const QChar own = block.text()[column];
  const bool forward = kOpen.contains(own);
  const int kind = int(forward ? kOpen.indexOf(own) : kClose.indexOf(own));
  if (kind < 0)
    return -1;
  const QChar other = forward ? kClose[kind] : kOpen[kind];
  int depth = 0;
  while (block.isValid())
  {
    const QString text = block.text();
    for (int i = column; i >= 0 && i < text.size(); i += forward ? 1 : -1)
    {
      if ((text[i] != own && text[i] != other) || isLiteral(block, i))
        continue;
      depth += text[i] == own ? 1 : -1;
      if (depth == 0)
        return block.position() + i;
    }
    block = forward ? block.next() : block.previous();
    column = forward ? 0 : int(block.text().size()) - 1;
  }
  return -1;
}

void CodeEdit::updateMarks()
{
  QTextEdit::ExtraSelection line;
  QColor c = palette().color(QPalette::Highlight);
  c.setAlpha(40);
  line.format.setBackground(c);
  line.format.setProperty(QTextFormat::FullWidthSelection, true);
  line.cursor = textCursor();
  line.cursor.clearSelection();
  QList<QTextEdit::ExtraSelection> marks;
  if (m_markLine)
    marks << line;
  QTextEdit::ExtraSelection mark;
  mark.format.setBackground(QColor(255, 200, 0, 90));
  for (const QTextCursor &hit : std::as_const(m_hits))
  {
    mark.cursor = hit;
    marks << mark;
  }
  // the bracket right of the cursor, else the one left of it
  const int at = textCursor().position();
  for (const int position : { at, at - 1 })
  {
    const int other = position >= 0 ? matchingBracket(position) : -1;
    if (other < 0)
      continue;
    mark.format.setBackground(QColor(80, 180, 80, 110));
    for (const int p : { position, other })
    {
      mark.cursor = textCursor();
      mark.cursor.setPosition(p);
      mark.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
      marks << mark;
    }
    break;
  }
  setExtraSelections(marks);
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
      static const QRegularExpression kLeadingSpace("^\\s+");
      indent = qMin(indent, int(t.size() - QString(t).remove(kLeadingSpace).size()));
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

void CodeEdit::moveLines(bool up)
{
  const QTextCursor before = textCursor();
  const auto [first, last] = selectedBlocks(before, document());
  const QTextBlock beside = up ? first.previous() : last.next();
  if (!beside.isValid())
    return;
  const int shift = up ? -beside.length() : beside.length();
  const int start = first.position();
  const int end = last.position() + last.length() - 1;   // without the line's end
  const QString text = beside.text();
  QTextCursor c(document());
  c.setPosition(start);
  c.setPosition(end, QTextCursor::KeepAnchor);
  const QString lines = c.selectedText();
  c.setPosition(up ? beside.position() : start);
  c.setPosition(up ? end : beside.position() + int(text.size()), QTextCursor::KeepAnchor);
  c.insertText(up ? lines + '\n' + text : text + '\n' + lines);
  // the selection goes along; one that ended at the next line's start may
  // now end at the document's
  const int max = document()->characterCount() - 1;
  QTextCursor after(document());
  after.setPosition(qMin(before.anchor() + shift, max));
  after.setPosition(qMin(before.position() + shift, max), QTextCursor::KeepAnchor);
  setTextCursor(after);
}

void CodeEdit::duplicateLines()
{
  const auto [first, last] = selectedBlocks(textCursor(), document());
  QTextCursor c(document());
  c.setPosition(first.position());
  c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
  const QString lines = c.selectedText();
  // above: the cursor stays in the lower copy
  c.setPosition(first.position());
  c.insertText(lines + '\n');
}

void CodeEdit::keyPressEvent(QKeyEvent *event)
{
  QTextCursor c = textCursor();
  if (event->key() == Qt::Key_Insert && !(event->modifiers() & ~Qt::KeypadModifier))
  {
    Q_EMIT overwriteToggled();
    return;
  }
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
    static const QRegularExpression kComment("#.*$");
    code.remove(kComment);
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
