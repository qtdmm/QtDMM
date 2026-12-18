// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/workspaceview.h"
#include "automation/core/blocktexts.h"

#include "automation/ui/blockmetrics.h"
#include "automation/core/blockdefinition.h"
#include "automation/core/blockmodel.h"
#include "automation/core/pythongenerator.h"

#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QGraphicsPathItem>
#include <QCompleter>
#include <QInputDialog>
#include <QLineEdit>
#include <QTimer>
#include <QToolTip>
#include <QHelpEvent>
#include <QStyle>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QtMath>

#include <algorithm>
#include <utility>
#include <cmath>

using namespace BlockMetrics;

namespace
{

  constexpr qreal SceneExtent = 6000;
  constexpr qreal DragThreshold = 4;
  constexpr qreal MinZoom = 0.3, MaxZoom = 3.0;
  constexpr int TrashSize = 44, TrashMargin = 18;
  constexpr int ZoomButtonSize = 32, ZoomButtonGap = 8;
  constexpr qreal ZoomStep = 1.2;

}

WorkspaceView::WorkspaceView(BlockModel *model, QWidget *parent)
  : QGraphicsView(parent), m_model(model)
{
  auto *scene = new QGraphicsScene(this);
  scene->setSceneRect(-SceneExtent / 2, -SceneExtent / 2, SceneExtent, SceneExtent);
  setScene(scene);
  setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
  setFrameShape(QFrame::NoFrame);
  setDragMode(NoDrag);
  setTransformationAnchor(AnchorUnderMouse);
  setViewportUpdateMode(FullViewportUpdate);   // the trash in drawForeground stays put while scrolling
  setFocusPolicy(Qt::StrongFocus);

  m_marker = new QGraphicsPathItem;
  m_marker->setPen(QPen(highlightColour(), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  m_marker->setZValue(1e6);
  m_marker->hide();
  scene->addItem(m_marker);

  connect(m_model, &BlockModel::blockAdded, this, &WorkspaceView::addItem);
  connect(m_model, &BlockModel::blockRemoved, this, &WorkspaceView::removeItem);
  connect(m_model, &BlockModel::changed, this, &WorkspaceView::sync);
  for (Block *b : m_model->blocks())
    addItem(b);
  sync();
  centerOn(QPointF(width() / 2.0 - 40, height() / 2.0 - 40));
}

void WorkspaceView::addItem(Block *b)
{
  auto *item = new BlockItem(b, this);
  scene()->addItem(item);
  item->setZValue(m_topZ++);
  m_items.insert(b, item);
}

void WorkspaceView::removeItem(Block *b)
{
  if (b == m_selected)
    m_selected = nullptr;
  if (b == m_editBlock)
  {
    m_editBlock = nullptr;   // undo or delete took it: nothing to write back
    finishInlineEdit(false);
  }
  if (b == m_pressed)
  {
    m_pressed = nullptr;
    m_dragging = false;
  }
  // the model removes children first, so this item has none left that are blocks
  delete m_items.take(b);
}

void WorkspaceView::sync()
{
  // the item tree follows the block tree; roots sit at their model position
  for (Block *b : m_model->blocks())
  {
    BlockItem *item = m_items.value(b);
    if (!item)
      continue;
    BlockItem *want = b->parent ? m_items.value(b->parent) : nullptr;
    if (item->parentItem() != want)
    {
      item->setParentItem(want);
      item->setZValue(want ? 0 : m_topZ++);
      if (!want)
        item->setPos(b->pos);   // detach() stored the scene position
    }
    if (!b->parent && !(m_dragging && b == m_pressed))
      item->setPos(b->pos);
  }
  for (Block *r : m_model->roots())
    if (BlockItem *item = m_items.value(r))
      item->layout();
  placeEditor();
  viewport()->update();
}

BlockItem *WorkspaceView::blockItemAt(QPoint viewPos) const
{
  for (QGraphicsItem *i : items(viewPos))
    if (auto *b = qgraphicsitem_cast<BlockItem *>(i))
      return b;
  return nullptr;
}

// ---- background, trash ------------------------------------------------------

void WorkspaceView::drawBackground(QPainter *p, const QRectF &rect)
{
  p->fillRect(rect, workspaceColour());
  // dotted grid, like Blockly's; thinned out when zoomed far out
  qreal step = GridStep;
  while (step * transform().m11() < 12)
    step *= 2;
  p->setPen(QPen(gridColour(), 1.5 / transform().m11(), Qt::SolidLine, Qt::RoundCap));
  const qreal left = std::floor(rect.left() / step) * step;
  const qreal top = std::floor(rect.top() / step) * step;
  QVector<QPointF> dots;
  for (qreal x = left; x < rect.right(); x += step)
    for (qreal y = top; y < rect.bottom(); y += step)
      dots << QPointF(x, y);
  p->drawPoints(dots.constData(), int(dots.size()));
}

QRectF WorkspaceView::trashRect() const
{
  const QRect v = viewport()->rect();
  return QRectF(v.right() - TrashSize - TrashMargin, v.bottom() - TrashSize - TrashMargin, TrashSize, TrashSize);
}

bool WorkspaceView::overTrash(QPoint viewPos) const
{
  return !viewport()->rect().contains(viewPos) || trashRect().adjusted(-8, -8, 8, 8).contains(viewPos);
}

QRectF WorkspaceView::zoomButtonRect(int button) const
{
  const QRectF t = trashRect();
  const qreal bottom = t.top() - 2 * ZoomButtonGap - button * (ZoomButtonSize + ZoomButtonGap);
  return QRectF(t.center().x() - ZoomButtonSize / 2.0, bottom - ZoomButtonSize, ZoomButtonSize, ZoomButtonSize);
}

int WorkspaceView::zoomButtonAt(QPoint viewPos) const
{
  for (int b = 0; b < ZoomButtonCount; ++b)
    if (zoomButtonRect(b).contains(viewPos))
      return b;
  return NoZoomButton;
}

void WorkspaceView::paintZoomButtons(QPainter *p) const
{
  const QColor c("#b8bec7");
  for (int b = 0; b < ZoomButtonCount; ++b)
  {
    const QRectF r = zoomButtonRect(b);
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    p->drawEllipse(r);
    p->setPen(QPen(workspaceColour(), 3, Qt::SolidLine, Qt::RoundCap));
    p->setBrush(Qt::NoBrush);
    const QPointF m = r.center();
    const qreal a = ZoomButtonSize * 0.25;
    if (b == ZoomResetButton)
    {
      // a target: back to 100 % with all blocks in view
      p->drawEllipse(m, a * 0.75, a * 0.75);
      p->drawLine(QPointF(m.x() - a * 1.35, m.y()), QPointF(m.x() - a * 0.75, m.y()));
      p->drawLine(QPointF(m.x() + a * 0.75, m.y()), QPointF(m.x() + a * 1.35, m.y()));
      p->drawLine(QPointF(m.x(), m.y() - a * 1.35), QPointF(m.x(), m.y() - a * 0.75));
      p->drawLine(QPointF(m.x(), m.y() + a * 0.75), QPointF(m.x(), m.y() + a * 1.35));
      continue;
    }
    p->drawLine(QPointF(m.x() - a, m.y()), QPointF(m.x() + a, m.y()));
    if (b == ZoomInButton)
      p->drawLine(QPointF(m.x(), m.y() - a), QPointF(m.x(), m.y() + a));
  }
}

QString WorkspaceView::trashTip()
{
  return tr("Drag blocks here to delete them");
}

bool WorkspaceView::pressZoomButton(QPoint viewPos)
{
  // around the middle of the view, as the buttons are not where one looks
  const QPointF middle = mapToScene(viewport()->rect().center());
  switch (zoomButtonAt(viewPos))
  {
    case ZoomOutButton:
      zoomBy(1 / ZoomStep);
      centerOn(middle);
      return true;
    case ZoomInButton:
      zoomBy(ZoomStep);
      centerOn(middle);
      return true;
    case ZoomResetButton:
      resetZoom();
      showBlocks();
      return true;
    default:
      return false;
  }
}

bool WorkspaceView::viewportEvent(QEvent *event)
{
  if (event->type() == QEvent::ToolTip)
  {
    const auto *help = static_cast<QHelpEvent *>(event);
    if (trashRect().contains(help->pos()))
    {
      QToolTip::showText(help->globalPos(), trashTip(), viewport());
      return true;
    }
    const int b = zoomButtonAt(help->pos());
    if (b != NoZoomButton)
    {
      const QString tips[] = { tr("Zoom out"), tr("Zoom in"), tr("Reset zoom") };
      QToolTip::showText(help->globalPos(), tips[b], viewport());
      return true;
    }
  }
  return QGraphicsView::viewportEvent(event);
}

void WorkspaceView::drawForeground(QPainter *p, const QRectF &)
{
  p->save();
  p->resetTransform();
  p->setRenderHint(QPainter::Antialiasing);
  const QRectF r = trashRect();
  const QColor c = m_trashHot ? QColor("#d9534f") : QColor("#b8bec7");
  p->setPen(Qt::NoPen);
  p->setBrush(c);
  const qreal lid = m_trashHot ? -6 : 0;
  p->drawRoundedRect(QRectF(r.left() + 2, r.top() + 4 + lid, r.width() - 4, 5), 2, 2);
  p->drawRect(QRectF(r.center().x() - 6, r.top() + lid, 12, 5));
  QPainterPath can;
  can.moveTo(r.left() + 6, r.top() + 12);
  can.lineTo(r.right() - 6, r.top() + 12);
  can.lineTo(r.right() - 9, r.bottom());
  can.lineTo(r.left() + 9, r.bottom());
  can.closeSubpath();
  p->drawPath(can);
  p->setPen(QPen(workspaceColour(), 2));
  for (int i = -1; i <= 1; ++i)
    p->drawLine(QPointF(r.center().x() + i * 8, r.top() + 18), QPointF(r.center().x() + i * 7, r.bottom() - 6));
  paintZoomButtons(p);
  p->restore();
}

// ---- dragging and snapping ---------------------------------------------------

void WorkspaceView::mousePressEvent(QMouseEvent *e)
{
  finishInlineEdit(true);
  setFocus();
  if (e->button() != Qt::LeftButton)
  {
    QGraphicsView::mousePressEvent(e);
    return;
  }
  if (pressZoomButton(e->pos()))
    return;
  // a click on the trash does nothing: on release it says what it is for
  // (a tooltip shown on press goes with the release)
  m_trashClicked = trashRect().contains(e->pos());
  if (m_trashClicked)
    return;
  BlockItem *item = blockItemAt(e->pos());
  if (!item)
  {
    select(nullptr);
    // drag on empty space scrolls the workspace
    setDragMode(ScrollHandDrag);
    QGraphicsView::mousePressEvent(e);
    return;
  }
  m_pressed = item->block();
  m_pressView = e->pos();
  m_pressScene = mapToScene(e->pos());
  m_dragging = false;
  m_spawned = false;
  e->accept();
}

void WorkspaceView::beginDrag()
{
  m_before = m_model->toJson();
  BlockItem *item = m_items.value(m_pressed);
  const QPointF scenePos = item->scenePos();
  m_dragging = true;
  if (m_pressed->parent)
    m_model->detach(m_pressed, scenePos);   // sync() makes it a root item at scenePos
  m_grabOffset = m_pressScene - scenePos;
  item->setZValue(1e5);
  item->setCursor(Qt::ClosedHandCursor);
}

void WorkspaceView::dragTo(QPointF scenePos)
{
  BlockItem *item = m_items.value(m_pressed);
  if (!item)
    return;
  item->setPos(scenePos - m_grabOffset);
  showSnap(findSnap(m_pressed));
}

void WorkspaceView::mouseMoveEvent(QMouseEvent *e)
{
  if (!m_pressed)
  {
    QGraphicsView::mouseMoveEvent(e);
    return;
  }
  if (!m_dragging)
  {
    if ((e->pos() - m_pressView).manhattanLength() < DragThreshold)
      return;
    beginDrag();
  }
  dragTo(mapToScene(e->pos()));
  const bool hot = overTrash(e->pos());
  if (hot != m_trashHot)
  {
    m_trashHot = hot;
    viewport()->update();
  }
}

void WorkspaceView::drop(QPoint viewPos)
{
  Block *b = m_pressed;
  m_pressed = nullptr;
  m_dragging = false;
  m_trashHot = false;
  m_marker->hide();
  BlockItem *item = m_items.value(b);
  if (!b || !item)
    return;
  item->setCursor(Qt::OpenHandCursor);
  if (overTrash(viewPos))
  {
    const bool spawned = m_spawned;
    m_model->remove(b);
    if (!spawned)   // a new block dropped back on the flyout is no change
      commit(tr("Delete block"));
    viewport()->update();
    return;
  }
  const Snap s = findSnap(b);
  m_model->setPos(b, item->pos());
  bool done = false;
  switch (s.kind)
  {
    case Snap::Next: done = m_model->connectNext(s.target, b); break;
    case Snap::Statement: done = m_model->connectStatement(s.target, s.name, b); break;
    case Snap::Input: done = m_model->connectInput(s.target, s.name, b); break;
    case Snap::Above:
    {
      // the dragged stack goes on top of a root stack: that root moves below it
      Block *tail = b->lastInChain();
      const QPointF topLeft = item->pos();
      done = m_model->connectNext(tail, s.target);
      m_model->setPos(b, topLeft);
      break;
    }
    case Snap::None: break;
  }
  if (!done)
  {
    item->setZValue(m_topZ++);
    m_model->setPos(b, item->pos());
    sync();
  }
  select(b);
  commit(m_spawned ? tr("Add block") : tr("Move block"));
}

void WorkspaceView::mouseReleaseEvent(QMouseEvent *e)
{
  if (std::exchange(m_trashClicked, false))
  {
    if (trashRect().contains(e->pos()))
      QToolTip::showText(e->globalPosition().toPoint(), trashTip(), viewport());
    return;
  }
  if (dragMode() == ScrollHandDrag)
  {
    QGraphicsView::mouseReleaseEvent(e);
    setDragMode(NoDrag);
    return;
  }
  if (!m_pressed)
    return;
  if (m_dragging)
  {
    drop(e->pos());
    return;
  }
  // a click without moving: edit a field, or select the block
  Block *b = m_pressed;
  m_pressed = nullptr;
  BlockItem *item = m_items.value(b);
  if (const BlockElement *f = item->fieldAt(item->mapFromScene(mapToScene(e->pos()))))
    editField(item, f, e->globalPosition().toPoint());
  select(b);
}

void WorkspaceView::mouseDoubleClickEvent(QMouseEvent *e)
{
  e->accept();   // a double click is two clicks; no extra meaning
  if (e->button() == Qt::LeftButton)
    pressZoomButton(e->pos());
}

WorkspaceView::Snap WorkspaceView::findSnap(Block *b) const
{
  Snap best;
  qreal bestDist = SnapRadius;
  BlockItem *item = m_items.value(b);
  if (!item)
    return best;
  const QPointF at = item->scenePos();
  auto consider = [&](Snap::Kind kind, Block * target, const QString & name, QPointF point)
  {
    const qreal d = QLineF(point, at).length();
    if (d < bestDist)
    {
      bestDist = d;
      best = {kind, target, name, point};
    }
  };
  const BlockDefinition::Shape shape = b->def->shape;
  for (Block *t : m_model->blocks())
  {
    BlockItem *ti = m_items.value(t);
    if (!ti || b->contains(t))
      continue;
    const QPointF origin = ti->scenePos();
    if (shape == BlockDefinition::Statement && t->def->shape != BlockDefinition::Value)
    {
      consider(Snap::Next, t, QString(), origin + QPointF(0, ti->height()));
      for (const auto &part : ti->parts())
        if (part.element->kind == BlockElement::Statements)
          consider(Snap::Statement, t, part.element->name, origin + part.rect.topLeft());
    }
    if (shape == BlockDefinition::Value)
    {
      for (const auto &part : ti->parts())
        if (part.element->kind == BlockElement::Input && !t->inputs.value(part.element->name)
            && m_model->accepts(t, part.element->name, b))
          consider(Snap::Input, t, part.element->name, origin + ti->inputPoint(part.element->name));
    }
  }
  // the dragged stack's last block onto the top of a root statement stack
  if (shape != BlockDefinition::Value)
  {
    BlockItem *tail = m_items.value(b->lastInChain());
    const QPointF bottom = tail->scenePos() + QPointF(0, tail->height());
    for (Block *r : m_model->roots())
    {
      if (r == b || r->def->shape != BlockDefinition::Statement)
        continue;
      const qreal d = QLineF(m_items.value(r)->scenePos(), bottom).length();
      if (d < bestDist)
      {
        bestDist = d;
        best = {Snap::Above, r, QString(), m_items.value(r)->scenePos()};
      }
    }
  }
  return best;
}

void WorkspaceView::showSnap(const Snap &s)
{
  if (s.kind == Snap::None)
  {
    m_marker->hide();
    return;
  }
  QPainterPath path;
  if (s.kind == Snap::Input)
  {
    BlockItem *dragged = m_items.value(m_pressed);
    path.addRoundedRect(QRectF(s.at - QPointF(TabW, 0), QSizeF(dragged->width() + TabW, dragged->height())), 5, 5);
  }
  else
  {
    path.moveTo(s.at);
    path.lineTo(s.at + QPointF(NotchX0, 0));
    path.lineTo(s.at + QPointF(NotchX1, NotchDepth));
    path.lineTo(s.at + QPointF(NotchX2, NotchDepth));
    path.lineTo(s.at + QPointF(NotchX3, 0));
    path.lineTo(s.at + QPointF(NotchX3 + 30, 0));
  }
  m_marker->setPath(path);
  m_marker->show();
}

// ---- blocks from the flyout -----------------------------------------------------

void WorkspaceView::startSpawn(const QString &type, const QHash<QString, QString> &fields, QPoint globalPos,
                               QPointF grabOffset)
{
  m_before = m_model->toJson();
  const QPointF scenePos = mapToScene(viewport()->mapFromGlobal(globalPos));
  Block *b = m_model->create(type, scenePos - grabOffset);
  if (!b)
    return;
  for (auto it = fields.cbegin(); it != fields.cend(); ++it)
    b->fields.insert(it.key(), it.value());
  m_pressed = b;
  m_dragging = true;
  m_spawned = true;
  m_items.value(b)->layout();
  m_grabOffset = grabOffset;
  BlockItem *item = m_items.value(b);
  item->setZValue(1e5);
  item->setCursor(Qt::ClosedHandCursor);
}

void WorkspaceView::moveSpawn(QPoint globalPos)
{
  if (!m_spawned || !m_pressed)
    return;
  const QPoint v = viewport()->mapFromGlobal(globalPos);
  dragTo(mapToScene(v));
  const bool hot = overTrash(v);
  if (hot != m_trashHot)
  {
    m_trashHot = hot;
    viewport()->update();
  }
}

void WorkspaceView::finishSpawn(QPoint globalPos)
{
  if (!m_spawned)
    return;
  drop(viewport()->mapFromGlobal(globalPos));
  m_spawned = false;
}

// ---- editing ----------------------------------------------------------------------

void WorkspaceView::editField(BlockItem *item, const BlockElement *e, QPoint globalPos)
{
  if (e->fieldKind == BlockElement::Variable)
  {
    variableMenu(item, e, globalPos);
    return;
  }
  if (e->fieldKind == BlockElement::Reference)
  {
    referenceMenu(item, e, globalPos);
    return;
  }
  if (e->fieldKind != BlockElement::Dropdown)
  {
    startInlineEdit(item, e);
    return;
  }
  Block *b = item->block();
  const QString old = b->field(e->name);
  QMenu menu(this);
  for (const auto &o : e->options)
  {
    QAction *a = menu.addAction(BlockTexts::tr(o.first));
    a->setData(o.second);
    a->setCheckable(true);
    a->setChecked(o.second == old);
  }
  QAction *chosen = menu.exec(globalPos);
  if (!chosen || chosen->data().toString() == old)
    return;
  m_before = m_model->toJson();
  m_model->setField(b, e->name, chosen->data().toString());
  commit(tr("Edit field"));
}

namespace
{

  bool validValue(const BlockElement &e, const QString &v)
  {
    if (e.fieldKind == BlockElement::Identifier || e.fieldKind == BlockElement::Variable)
      return PythonGenerator::isIdentifier(v.trimmed());
    if (e.fieldKind == BlockElement::Number)
    {
      bool ok = false;
      v.trimmed().toDouble(&ok);
      return ok;
    }
    return true;
  }

}

void WorkspaceView::referenceMenu(BlockItem *item, const BlockElement *e, QPoint globalPos)
{
  Block *b = item->block();
  const QString current = b->field(e->name);
  const QStringList names = m_model->declaredNames(e->refers);
  QMenu menu(this);
  for (const QString &n : names)
  {
    QAction *a = menu.addAction(n);
    a->setData(n);
    a->setCheckable(true);
    a->setChecked(n == current);
  }
  if (!names.contains(current))
  {
    // a name nothing declares (any more): shown, so it can be seen and replaced
    QAction *a = menu.addAction(tr("%1 (not declared)").arg(current));
    a->setEnabled(false);
  }
  if (names.isEmpty())
    menu.addAction(tr("Declare one in “script with form” first"))->setEnabled(false);
  QAction *chosen = menu.exec(globalPos);
  if (!chosen || chosen->data().toString() == current)
    return;
  m_before = m_model->toJson();
  m_model->setField(b, e->name, chosen->data().toString());
  commit(tr("Choose parameter"));
}

void WorkspaceView::variableMenu(BlockItem *item, const BlockElement *e, QPoint globalPos)
{
  Block *b = item->block();
  const QString current = b->field(e->name);
  QMenu menu(this);
  for (const QString &v : m_model->variables())
  {
    QAction *a = menu.addAction(v);
    a->setData(v);
    a->setCheckable(true);
    a->setChecked(v == current);
  }
  menu.addSeparator();
  QAction *newVar = menu.addAction(tr("New variable…"));
  QAction *rename = menu.addAction(tr("Rename variable “%1”…").arg(current));
  const int uses = m_model->variableUses(current);
  QAction *del = menu.addAction(tr("Delete variable “%1” (%n use(s))", nullptr, uses).arg(current));
  QAction *chosen = menu.exec(globalPos);
  if (!chosen)
    return;
  if (chosen == newVar)
    startInlineEdit(item, e, NewVariable);
  else if (chosen == rename)
    startInlineEdit(item, e, RenameVariable);
  else if (chosen == del)
  {
    if (uses > 1
        && QMessageBox::question(this, tr("Delete variable"),
                                 tr("Delete the %1 blocks that use “%2”?").arg(uses).arg(current)) != QMessageBox::Yes)
      return;
    m_before = m_model->toJson();
    m_model->deleteVariable(current);
    commit(tr("Delete variable"));
  }
  else if (chosen->data().toString() != current)
  {
    m_before = m_model->toJson();
    m_model->setField(b, e->name, chosen->data().toString());
    commit(tr("Choose variable"));
  }
}

void WorkspaceView::startInlineEdit(BlockItem *item, const BlockElement *e, EditMode mode)
{
  finishInlineEdit(true);
  m_before = m_model->toJson();
  m_editBlock = item->block();
  m_editElement = e;
  m_editOld = m_editBlock->field(e->name);
  m_editMode = mode;

  auto *edit = new QLineEdit(mode == NewVariable ? QString() : m_editOld, viewport());
  if (mode == NewVariable)
  {
    edit->setPlaceholderText(tr("name"));
    m_model->setField(m_editBlock, e->name, QString());
  }
  edit->setFrame(false);
  edit->setAlignment(Qt::AlignCenter);
  edit->installEventFilter(this);
  m_editor = edit;
  // the block grows while typing; the text goes into the model at once
  connect(edit, &QLineEdit::textEdited, this, [this](const QString & text)
  {
    const bool ok = validValue(*m_editElement, text);
    m_editor->setProperty("invalid", !ok);
    m_editor->style()->unpolish(m_editor);
    m_editor->style()->polish(m_editor);
    m_model->setField(m_editBlock, m_editElement->name, text);
  });
  connect(edit, &QLineEdit::editingFinished, this, [this] { finishInlineEdit(true); });
  // the host's names (open devices, alarms) to pick from
  QCompleter *completer = nullptr;
  if (!e->suggest.isEmpty() && m_suggestions)
    if (const QStringList names = m_suggestions(e->suggest); !names.isEmpty())
    {
      completer = new QCompleter(names, edit);
      completer->setCaseSensitivity(Qt::CaseInsensitive);
      completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
      edit->setCompleter(completer);
      connect(completer, qOverload<const QString &>(&QCompleter::activated), this, [this](const QString & text)
      {
        if (!m_editor)
          return;
        m_editor->setText(text);
        m_model->setField(m_editBlock, m_editElement->name, text);
        QTimer::singleShot(0, this, [this] { finishInlineEdit(true); });
      });
    }
  placeEditor();
  edit->show();
  edit->setFocus();
  edit->selectAll();
  if (completer)
    completer->complete();
}

void WorkspaceView::placeEditor()
{
  if (!m_editor)
    return;
  BlockItem *item = m_items.value(m_editBlock);
  if (!item)
    return;
  for (const auto &part : item->parts())
    if (part.element == m_editElement)
    {
      const qreal z = transform().m11();
      const QRect r = mapFromScene(item->mapToScene(part.rect)).boundingRect();
      QFont f = BlockMetrics::font();
      f.setPointSizeF(f.pointSizeF() * z);
      m_editor->setFont(f);
      m_editor->setStyleSheet(QString("QLineEdit{background:white;color:%1;border:2px solid %2;border-radius:%3px;padding:0 2px;}"
                                      "QLineEdit[invalid=\"true\"]{border-color:#d9534f;background:#fde8e7;}")
                              .arg(fieldTextColour().name(), QColor(m_editBlock->def->colour).darker(130).name())
                              .arg(qRound(5 * z)));
      m_editor->setGeometry(r.adjusted(-2, -2, 2, 2));
      return;
    }
}

void WorkspaceView::finishInlineEdit(bool keep)
{
  if (!m_editor)
    return;
  QLineEdit *edit = m_editor;
  m_editor.clear();   // editingFinished may come again while it goes
  edit->removeEventFilter(this);
  edit->hide();
  edit->deleteLater();
  Block *b = m_editBlock;
  m_editBlock = nullptr;
  if (!b)
    return;
  QString value = edit->text();
  if (m_editElement->fieldKind != BlockElement::Text)
    value = value.trimmed();
  if (!keep || !validValue(*m_editElement, value))
    value = m_editOld;
  if (m_editMode == RenameVariable && value != m_editOld)
  {
    // every field with the old name follows, this one included
    m_model->setField(b, m_editElement->name, m_editOld);
    if (m_model->variables().contains(value)
        && QMessageBox::question(this, tr("Rename variable"),
                                 tr("“%1” exists already. Merge the two variables?").arg(value)) != QMessageBox::Yes)
    {
      setFocus();
      return;
    }
    m_model->renameVariable(m_editOld, value);
    commit(tr("Rename variable"));
  }
  else
  {
    m_model->setField(b, m_editElement->name, value);
    // a renamed declaration (form parameter) takes its references along
    if (value != m_editOld && !m_editElement->declares.isEmpty()
        && !m_model->declaredNames(m_editElement->declares).contains(m_editOld))
      m_model->renameReferences(m_editElement->declares, m_editOld, value);
    if (value != m_editOld)
      commit(m_editMode == NewVariable ? tr("New variable") : tr("Edit field"));
  }
  setFocus();
}

bool WorkspaceView::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == m_editor && event->type() == QEvent::KeyPress
      && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape)
  {
    finishInlineEdit(false);
    return true;
  }
  return QGraphicsView::eventFilter(watched, event);
}

void WorkspaceView::scrollContentsBy(int dx, int dy)
{
  QGraphicsView::scrollContentsBy(dx, dy);
  placeEditor();
}

void WorkspaceView::select(Block *b)
{
  if (BlockItem *old = m_items.value(m_selected))
    old->setSelected(false);
  m_selected = b;
  if (BlockItem *item = m_items.value(b))
    item->setSelected(true);
}

bool WorkspaceView::showBlock(int id)
{
  const QVector<Block *> all = m_model->blocks();
  const auto it = std::find_if(all.begin(), all.end(), [id](const Block *b) { return b->id == id; });
  if (id == 0 || it == all.end())
    return false;
  select(*it);
  if (BlockItem *item = m_items.value(*it))
    ensureVisible(item, 40, 40);
  return true;
}

void WorkspaceView::deleteBlock(Block *b)
{
  if (!b)
    return;
  m_before = m_model->toJson();
  // only the block and what it holds; its next blocks move up
  Block *next = b->next;
  Block *parent = b->parent;
  const Block::Link link = b->link;
  const QString linkName = b->linkName;
  const QPointF pos = m_items.value(b)->scenePos();
  if (next)
    m_model->detach(next, pos);
  m_model->remove(b);
  if (next && parent)
  {
    if (link == Block::Next)
      m_model->connectNext(parent, next);
    else if (link == Block::Statement)
      m_model->connectStatement(parent, linkName, next);
  }
  commit(tr("Delete block"));
}

void WorkspaceView::contextMenuEvent(QContextMenuEvent *e)
{
  BlockItem *item = blockItemAt(e->pos());
  QMenu menu(this);
  if (item)
  {
    Block *b = item->block();
    select(b);
    QAction *dup = menu.addAction(tr("Duplicate"));
    QAction *del = menu.addAction(tr("Delete block"));
    QAction *chosen = menu.exec(e->globalPos());
    if (chosen == dup)
    {
      m_before = m_model->toJson();
      Block *copy = m_model->duplicate(b, item->scenePos() + QPointF(24, 24));
      select(copy);
      commit(tr("Duplicate block"));
    }
    else if (chosen == del)
      deleteBlock(b);
    return;
  }
  QAction *clean = menu.addAction(tr("Clean up blocks"));
  QAction *chosen = menu.exec(e->globalPos());
  if (chosen == clean)
    cleanUp();
}

void WorkspaceView::keyPressEvent(QKeyEvent *e)
{
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && m_selected)
  {
    deleteBlock(m_selected);
    return;
  }
  QGraphicsView::keyPressEvent(e);
}

void WorkspaceView::wheelEvent(QWheelEvent *e)
{
  if (e->modifiers() & Qt::ControlModifier)
  {
    zoomBy(std::pow(1.0015, e->angleDelta().y()));
    return;
  }
  QGraphicsView::wheelEvent(e);
}

void WorkspaceView::zoomBy(qreal factor)
{
  const qreal z = std::clamp(transform().m11() * factor, MinZoom, MaxZoom);
  setTransform(QTransform::fromScale(z, z));
  placeEditor();
}

void WorkspaceView::resetZoom()
{
  setTransform(QTransform());
  placeEditor();
}

void WorkspaceView::cleanUp()
{
  m_before = m_model->toJson();
  QVector<Block *> roots = m_model->roots();
  std::sort(roots.begin(), roots.end(), [](const Block * a, const Block * b)
  {
    return a->pos.y() < b->pos.y();
  });
  qreal y = 0;
  for (Block *r : std::as_const(roots))
  {
    BlockItem *item = m_items.value(r);
    m_model->setPos(r, QPointF(0, y + (r->def->shape == BlockDefinition::Hat ? HatH * 1.4 : 0)));
    y += item->stackHeight() + GridStep * 2 + NotchDepth;
  }
  sync();
  showBlocks();
  commit(tr("Clean up"));
}

void WorkspaceView::showBlocks()
{
  QRectF r;
  for (BlockItem *i : std::as_const(m_items))
    if (!i->parentItem())
      r |= i->sceneBoundingRect();
  if (r.isNull())
    r = QRectF(0, 0, 10, 10);
  // the blocks' top left near the view's top left
  const QPointF topLeft = r.topLeft() - QPointF(40, 40);
  const QSizeF size = viewport()->size() / transform().m11();
  centerOn(topLeft + QPointF(size.width() / 2, size.height() / 2));
}

void WorkspaceView::createVariable()
{
  bool ok = false;
  const QString name = QInputDialog::getText(this, tr("New variable"), tr("Name:"), QLineEdit::Normal, QString(), &ok).trimmed();
  if (!ok || name.isEmpty())
    return;
  if (!PythonGenerator::isIdentifier(name))
  {
    QMessageBox::warning(this, tr("New variable"),
                         tr("“%1” is not a valid name: letters, digits and _, not starting with a digit.").arg(name));
    return;
  }
  if (m_model->variables().contains(name))
    return;
  m_before = m_model->toJson();
  m_model->addVariable(name);
  commit(tr("New variable"));
}

void WorkspaceView::commit(const QString &text)
{
  m_model->adoptUsedVariables();
  emit committed(m_before, text);
}
