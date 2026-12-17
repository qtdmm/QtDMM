// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/blockitem.h"
#include "automation/core/blocktexts.h"

#include "automation/ui/blockmetrics.h"
#include "automation/core/block.h"
#include "automation/core/blockdefinition.h"

#include <QCoreApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <QStyleOptionGraphicsItem>

using namespace BlockMetrics;

namespace
{

  QString label(const QString &text)
  {
    return BlockTexts::tr(text);
  }

  QString label(const BlockElement &e)
  {
    return BlockTexts::tr(e.text, e.textContext);
  }

  bool isStatementsRow(const QVector<BlockElement> &row)
  {
    for (const auto &e : row)
      if (e.kind == BlockElement::Statements)
        return true;
    return false;
  }

}

BlockItem::BlockItem(Block *block, BlockItemHost *host, QGraphicsItem *parent)
  : QGraphicsItem(parent), m_block(block), m_host(host)
{
  setFlag(ItemIsSelectable);
  setCursor(Qt::OpenHandCursor);
}

QString BlockItem::fieldText(const Block *block, const BlockElement &e)
{
  const QString v = block->field(e.name);
  if (e.fieldKind == BlockElement::Dropdown)
  {
    for (const auto &o : e.options)
      if (o.second == v)
        return label(o.first) + QStringLiteral(" ▾");
    return v + QStringLiteral(" ▾");
  }
  if (e.fieldKind == BlockElement::Variable || e.fieldKind == BlockElement::Reference)
    return v + QStringLiteral(" ▾");
  return v.isEmpty() ? QStringLiteral(" ") : v;
}

QRectF BlockItem::boundingRect() const
{
  const qreal top = m_block->def->shape == BlockDefinition::Hat ? HatH * 1.4 : 0;
  return QRectF(-TabW - 2, -top - 2, m_w + TabW + 4, m_h + NotchDepth + top + 4);
}

qreal BlockItem::stackHeight() const
{
  qreal h = m_h;
  if (m_block->next)
    if (BlockItem *n = m_host->itemFor(m_block->next))
      h += n->stackHeight();
  return h;
}

void BlockItem::layout()
{
  const BlockDefinition *def = m_block->def;
  const bool isValue = def->shape == BlockDefinition::Value;
  const QFontMetricsF fm(font());

  // children first: their size decides ours
  for (Block *c : std::as_const(m_block->inputs))
    if (BlockItem *ci = m_host->itemFor(c))
      ci->layout();
  for (Block *c : std::as_const(m_block->statements))
    if (BlockItem *ci = m_host->itemFor(c))
      ci->layout();

  // the left arm of a C block is as wide as its widest statement label
  qreal arm = ArmMinW;
  for (const auto &row : def->rows)
    for (const auto &e : row)
      if (e.kind == BlockElement::Statements && !e.text.isEmpty())
        arm = qMax(arm, PadX + fm.horizontalAdvance(label(e)) + Gap);

  prepareGeometryChange();
  m_parts.clear();
  qreal y = 0, w = isValue ? 2 * PadX : NotchX3 + 2 * PadX;
  bool endsWithMouth = false;
  for (const auto &row : def->rows)
  {
    if (isStatementsRow(row))
    {
      if (endsWithMouth)
        y += MouthGap;   // a bar between two statement inputs (do / else)
      const BlockElement &e = row.first();
      BlockItem *body = m_host->itemFor(m_block->statements.value(e.name));
      const qreal h = qMax(MouthMinH, body ? body->stackHeight() : 0);
      m_parts.append({&e, QRectF(arm, y, 0, h)});
      if (body)
        body->setPos(arm, y);
      y += h;
      w = qMax(w, arm + NotchX3 + PadX);
      endsWithMouth = true;
      continue;
    }
    // measure the row, then centre everything in it
    QVector<QSizeF> sizes;
    qreal rowH = isValue ? ValueRowMinH : RowMinH;
    for (const auto &e : row)
    {
      QSizeF s;
      switch (e.kind)
      {
        case BlockElement::Label:
          s = QSizeF(fm.horizontalAdvance(label(e)), fm.height());
          break;
        case BlockElement::Field:
          s = QSizeF(qMax(FieldMinW, fm.horizontalAdvance(fieldText(m_block, e)) + 2 * FieldPadX), FieldH);
          break;
        case BlockElement::Input:
          if (BlockItem *ci = m_host->itemFor(m_block->inputs.value(e.name)))
            s = QSizeF(ci->width() + TabW, ci->height());
          else
            s = QSizeF(EmptyInputW, EmptyInputH);
          break;
        case BlockElement::Statements:
          break;
      }
      sizes << s;
      rowH = qMax(rowH, s.height() + 2 * RowPadY);
    }
    qreal x = PadX;
    for (int i = 0; i < row.size(); ++i)
    {
      const QRectF r(x, y + (rowH - sizes[i].height()) / 2, sizes[i].width(), sizes[i].height());
      m_parts.append({&row[i], r});
      if (row[i].kind == BlockElement::Input)
        if (BlockItem *ci = m_host->itemFor(m_block->inputs.value(row[i].name)))
          ci->setPos(r.x() + TabW, r.y());
      x += sizes[i].width() + Gap;
    }
    w = qMax(w, x - Gap + PadX);
    y += rowH;
    endsWithMouth = false;
  }
  if (endsWithMouth)
    y += BottomBarH;
  m_w = w;
  m_h = y;
  m_path = buildPath();

  if (m_block->next)
    if (BlockItem *n = m_host->itemFor(m_block->next))
    {
      n->layout();
      n->setPos(0, m_h);
    }
  update();
}

QPainterPath BlockItem::buildPath() const
{
  const qreal W = m_w, H = m_h;
  QPainterPath p;
  if (m_block->def->shape == BlockDefinition::Value)
  {
    const qreal mid = (TabTop + TabBottom) / 2;
    p.moveTo(Corner, 0);
    p.lineTo(W - Corner, 0);
    p.quadTo(W, 0, W, Corner);
    p.lineTo(W, H - Corner);
    p.quadTo(W, H, W - Corner, H);
    p.lineTo(Corner, H);
    p.quadTo(0, H, 0, H - Corner);
    p.lineTo(0, TabBottom);
    p.cubicTo(-3, TabBottom, -TabW, TabBottom - 2, -TabW, mid);
    p.cubicTo(-TabW, TabTop + 2, -3, TabTop, 0, TabTop);
    p.lineTo(0, Corner);
    p.quadTo(0, 0, Corner, 0);
    p.closeSubpath();
    return p;
  }
  if (m_block->def->shape == BlockDefinition::Hat)
  {
    p.moveTo(0, 0);
    p.cubicTo(22, -HatH * 1.3, 72, -HatH * 1.3, 94, 0);
  }
  else
  {
    p.moveTo(0, Corner);
    p.quadTo(0, 0, Corner, 0);
    p.lineTo(NotchX0, 0);
    p.lineTo(NotchX1, NotchDepth);
    p.lineTo(NotchX2, NotchDepth);
    p.lineTo(NotchX3, 0);
  }
  p.lineTo(W - Corner, 0);
  p.quadTo(W, 0, W, Corner);
  for (const Part &part : m_parts)
  {
    if (part.element->kind != BlockElement::Statements)
      continue;
    const qreal a = part.rect.x(), y0 = part.rect.top(), y1 = part.rect.bottom();
    p.lineTo(W, y0);
    p.lineTo(a + NotchX3, y0);
    p.lineTo(a + NotchX2, y0 + NotchDepth);
    p.lineTo(a + NotchX1, y0 + NotchDepth);
    p.lineTo(a + NotchX0, y0);
    p.lineTo(a, y0);
    p.lineTo(a, y1);
    p.lineTo(W, y1);
  }
  p.lineTo(W, H - Corner);
  p.quadTo(W, H, W - Corner, H);
  p.lineTo(NotchX3, H);
  p.lineTo(NotchX2, H + NotchDepth);
  p.lineTo(NotchX1, H + NotchDepth);
  p.lineTo(NotchX0, H);
  p.lineTo(Corner, H);
  p.quadTo(0, H, 0, H - Corner);
  p.closeSubpath();
  return p;
}

void BlockItem::paintInputSlot(QPainter *p, const QRectF &r) const
{
  const qreal x = r.x() + TabW, y = r.y(), mid = y + (TabTop + TabBottom) / 2;
  QPainterPath slot;
  slot.moveTo(x, y);
  slot.lineTo(r.right(), y);
  slot.lineTo(r.right(), r.bottom());
  slot.lineTo(x, r.bottom());
  slot.lineTo(x, y + TabBottom);
  slot.cubicTo(x - 3, y + TabBottom, x - TabW, y + TabBottom - 2, x - TabW, mid);
  slot.cubicTo(x - TabW, y + TabTop + 2, x - 3, y + TabTop, x, y + TabTop);
  slot.closeSubpath();
  const QColor c(m_block->def->colour);
  p->setPen(Qt::NoPen);
  p->setBrush(c.darker(125));
  p->drawPath(slot);
  p->setBrush(QColor(255, 255, 255, 35));
  p->drawRoundedRect(QRectF(x + 2, y + 2, qMax<qreal>(6, r.right() - x - 4), r.height() - 4), 4, 4);
}

void BlockItem::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
  p->setRenderHint(QPainter::Antialiasing);
  const QColor c(m_block->def->colour);
  p->setPen(QPen(c.darker(145), 1.2));
  p->setBrush(c);
  p->drawPath(m_path);

  const QFont f = font();
  p->setFont(f);
  for (const Part &part : std::as_const(m_parts))
  {
    const BlockElement &e = *part.element;
    switch (e.kind)
    {
      case BlockElement::Label:
        p->setPen(Qt::white);
        p->drawText(part.rect, Qt::AlignLeft | Qt::AlignVCenter, label(e));
        break;
      case BlockElement::Field:
        p->setPen(QPen(c.darker(155), 1));
        p->setBrush(QColor(255, 255, 255, 235));
        p->drawRoundedRect(part.rect, 5, 5);
        p->setPen(fieldTextColour());
        p->drawText(part.rect, Qt::AlignCenter, fieldText(m_block, e));
        break;
      case BlockElement::Input:
        if (!m_block->inputs.value(e.name))
          paintInputSlot(p, part.rect);
        break;
      case BlockElement::Statements:
        if (!e.text.isEmpty())
        {
          p->setPen(Qt::white);
          const qreal rowH = qMin(part.rect.height(), RowMinH);
          p->drawText(QRectF(PadX, part.rect.top(), part.rect.x() - PadX, rowH),
                      Qt::AlignLeft | Qt::AlignVCenter, label(e));
        }
        break;
    }
  }
  if (m_highlighted || isSelected())
  {
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(highlightColour(), 2.5));
    p->drawPath(m_path);
  }
}

const BlockElement *BlockItem::fieldAt(QPointF pos) const
{
  for (const Part &part : m_parts)
    if (part.element->kind == BlockElement::Field && part.rect.contains(pos))
      return part.element;
  return nullptr;
}

QPointF BlockItem::inputPoint(const QString &name) const
{
  for (const Part &part : m_parts)
    if (part.element->kind == BlockElement::Input && part.element->name == name)
      return part.rect.topLeft() + QPointF(TabW, 0);
  return {};
}

QPointF BlockItem::statementPoint(const QString &name) const
{
  for (const Part &part : m_parts)
    if (part.element->kind == BlockElement::Statements && part.element->name == name)
      return part.rect.topLeft();
  return {};
}

void BlockItem::setHighlighted(bool on)
{
  if (m_highlighted != on)
  {
    m_highlighted = on;
    update();
  }
}
