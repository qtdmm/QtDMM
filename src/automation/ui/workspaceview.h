// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "automation/ui/blockitem.h"

#include <QGraphicsView>
#include <QHash>
#include <QJsonObject>
#include <QPointer>

#include <functional>

class BlockModel;
class QGraphicsPathItem;
struct Block;

/// The workspace: shows a BlockModel and turns mouse and keyboard into
/// model changes. Every finished change is reported with committed() and
/// the model's state before it, for the undo stack.
class WorkspaceView : public QGraphicsView, public BlockItemHost
{
  Q_OBJECT
public:
  explicit WorkspaceView(BlockModel *model, QWidget *parent = nullptr);

  BlockModel *model() const
  {
    return m_model;
  }

  BlockItem *itemFor(const Block *block) const override
  {
    return m_items.value(block);
  }

  /// A block dragged in from the flyout: created now, follows the mouse
  /// (global positions) until finishSpawn().
  void startSpawn(const QString &type, const QHash<QString, QString> &fields, QPoint globalPos, QPointF grabOffset);
  void moveSpawn(QPoint globalPos);
  void finishSpawn(QPoint globalPos);

  /// Asks for a name and declares a new variable.
  void createVariable();

  void zoomBy(qreal factor);
  void resetZoom();
  /// Puts all root stacks below each other at the left.
  void cleanUp();
  /// What the trash is for: a click on it shows it, as hovering does.
  static QString trashTip();
  /// Scrolls so the blocks are in view.
  void showBlocks();
  /// Selects the block with @p id and scrolls to it; false if there is none.
  bool showBlock(int id);

  /// The names a host offers for a field with "suggest" (its kind, such as
  /// "device"); typing something else stays possible.
  using Suggestions = std::function<QStringList(const QString &kind)>;
  void setSuggestions(Suggestions suggestions)
  {
    m_suggestions = std::move(suggestions);
  }

signals:
  void committed(const QJsonObject &before, const QString &text);

protected:
  void drawBackground(QPainter *painter, const QRectF &rect) override;
  void drawForeground(QPainter *painter, const QRectF &rect) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void mouseDoubleClickEvent(QMouseEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;
  void scrollContentsBy(int dx, int dy) override;
  bool eventFilter(QObject *watched, QEvent *event) override;
  bool viewportEvent(QEvent *event) override;

private:
  struct Snap
  {
    enum Kind { None, Next, Statement, Input, Above };
    Kind kind = None;
    Block *target = nullptr;
    QString name;
    QPointF at;   ///< scene position of the connection, for the marker
  };

  void addItem(Block *b);
  void removeItem(Block *b);
  void sync();
  BlockItem *blockItemAt(QPoint viewPos) const;
  void beginDrag();
  void dragTo(QPointF scenePos);
  void drop(QPoint viewPos);
  Snap findSnap(Block *b) const;
  void showSnap(const Snap &s);
  bool overTrash(QPoint viewPos) const;
  QRectF trashRect() const;
  /// The round buttons above the trash, bottom up: zoom out, zoom in, reset.
  enum ZoomButton { NoZoomButton = -1, ZoomOutButton, ZoomInButton, ZoomResetButton, ZoomButtonCount };
  QRectF zoomButtonRect(int button) const;
  int zoomButtonAt(QPoint viewPos) const;
  /// A click on a zoom button does its zoom; false when there is none.
  bool pressZoomButton(QPoint viewPos);
  void paintZoomButtons(QPainter *p) const;
  void editField(BlockItem *item, const struct BlockElement *e, QPoint globalPos);
  enum EditMode { EditValue, NewVariable, RenameVariable };
  void startInlineEdit(BlockItem *item, const struct BlockElement *e, EditMode mode = EditValue);
  void referenceMenu(BlockItem *item, const struct BlockElement *e, QPoint globalPos);
  void variableMenu(BlockItem *item, const struct BlockElement *e, QPoint globalPos);
  void placeEditor();
  /// Ends inline editing; keep: the typed value stays (if valid), else the old one comes back.
  void finishInlineEdit(bool keep);
  void select(Block *b);
  void deleteBlock(Block *b);
  void commit(const QString &text);

  BlockModel *m_model;
  QHash<const Block *, BlockItem *> m_items;
  QGraphicsPathItem *m_marker;

  // the press, and the drag that may follow it
  Block *m_pressed = nullptr;
  QPointF m_pressScene;
  QPointF m_grabOffset;
  QPoint m_pressView;
  bool m_dragging = false;
  bool m_spawned = false;
  QJsonObject m_before;
  Block *m_selected = nullptr;
  bool m_trashClicked = false;
  qreal m_topZ = 1;
  bool m_trashHot = false;

  // inline field editor, over the field it edits
  QPointer<class QLineEdit> m_editor;
  Block *m_editBlock = nullptr;
  const BlockElement *m_editElement = nullptr;
  QString m_editOld;
  EditMode m_editMode = EditValue;
  Suggestions m_suggestions;
};
