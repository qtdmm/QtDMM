// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QGraphicsItem>
#include <QPainterPath>
#include <QVector>

struct Block;
struct BlockElement;
class BlockItem;

/// What a BlockItem needs from the view it lives in: the items of its child blocks.
class BlockItemHost
{
public:
  virtual ~BlockItemHost() = default;
  virtual BlockItem *itemFor(const Block *block) const = 0;
};

/// Draws one Block. Child blocks (inputs, statement inputs, the next block)
/// are child items, so a stack moves as one. The item only draws and knows
/// its geometry; all changes go through BlockModel.
class BlockItem : public QGraphicsItem
{
public:
  enum { Type = UserType + 1 };

  /// Geometry of one row element after layout().
  struct Part
  {
    const BlockElement *element = nullptr;
    QRectF rect;   ///< label text, field pill, input slot, or statement mouth (x = arm width)
  };

  BlockItem(Block *block, BlockItemHost *host, QGraphicsItem *parent = nullptr);

  int type() const override
  {
    return Type;
  }
  QRectF boundingRect() const override;
  QPainterPath shape() const override
  {
    return m_path;
  }
  void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

  Block *block() const
  {
    return m_block;
  }
  /// Lays out this block and everything hanging on it; children first.
  void layout();
  qreal width() const
  {
    return m_w;
  }
  qreal height() const
  {
    return m_h;
  }
  /// Height of this block and its next chain.
  qreal stackHeight() const;

  const QVector<Part> &parts() const
  {
    return m_parts;
  }
  /// The field under pos (item coordinates), or nullptr.
  const BlockElement *fieldAt(QPointF pos) const;
  /// Where a value block plugged into input name sits (item coordinates).
  QPointF inputPoint(const QString &name) const;
  /// Where the first block of statement input name sits (item coordinates).
  QPointF statementPoint(const QString &name) const;

  void setHighlighted(bool on);

  /// The text shown for a field (dropdown: the option's label).
  static QString fieldText(const Block *block, const BlockElement &e);

private:
  QPainterPath buildPath() const;
  void paintInputSlot(QPainter *p, const QRectF &r) const;

  Block *m_block;
  BlockItemHost *m_host;
  QVector<Part> m_parts;
  QPainterPath m_path;
  qreal m_w = 0, m_h = 0;
  bool m_highlighted = false;
};
