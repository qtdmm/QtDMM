// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/flyoutview.h"

#include "automation/ui/blockmetrics.h"
#include "automation/core/blockdefinition.h"
#include "automation/core/blockmodel.h"
#include "automation/core/blockregistry.h"
#include "automation/ui/workspaceview.h"

#include <QMouseEvent>
#include <QGraphicsProxyWidget>
#include <QPushButton>
#include <QScrollBar>

using namespace BlockMetrics;

namespace
{
  constexpr qreal Margin = 16, Spacing = 14;
  const QString VariableGetter = QStringLiteral("variables_get");
}

FlyoutView::FlyoutView(const BlockRegistry *registry, WorkspaceView *workspace, QWidget *parent)
  : QGraphicsView(parent), m_model(new BlockModel(registry, this)), m_workspace(workspace)
{
  setScene(new QGraphicsScene(this));
  setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
  setFrameShape(QFrame::NoFrame);
  setBackgroundBrush(flyoutColour());
  setAlignment(Qt::AlignLeft | Qt::AlignTop);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

  // Blockly's "Create variable…" button, at the top of the Variables category
  auto *button = new QPushButton(tr("Create variable…"));
  connect(button, &QPushButton::clicked, m_workspace, &WorkspaceView::createVariable);
  m_createVariable = scene()->addWidget(button);   // the proxy owns the button
  m_createVariable->hide();
}

void FlyoutView::refreshVariables()
{
  // the Variables category lists a block per variable; rebuild only when the names changed
  const QStringList vars = m_workspace->model()->variables();
  if (vars != m_variables && m_model->registry()->types(m_category).contains(VariableGetter))
    showCategory(m_category);
}

void FlyoutView::showCategory(const QString &category)
{
  m_category = category;
  m_variables = m_workspace->model()->variables();
  m_model->clear();
  qDeleteAll(m_items);
  m_items.clear();
  // (type, preset variable): the category's blocks, then a getter per variable
  QVector<QPair<QString, QString>> entries;
  const QStringList types = m_model->registry()->types(category);
  for (const QString &type : types)
    entries.append({type, QString()});
  if (types.contains(VariableGetter))
    for (const QString &v : std::as_const(m_variables))
      entries.append({VariableGetter, v});
  qreal y = Margin, maxW = 0;
  const bool variablesCategory = types.contains(VariableGetter);
  m_createVariable->setVisible(variablesCategory);
  if (variablesCategory)
  {
    m_createVariable->widget()->adjustSize();
    m_createVariable->resize(m_createVariable->widget()->size());
    m_createVariable->setPos(Margin, Margin);
    y += m_createVariable->size().height() + Spacing;
    maxW = m_createVariable->size().width() - TabW;
  }
  for (const auto &[type, variable] : std::as_const(entries))
  {
    Block *b = m_model->create(type);
    if (!variable.isEmpty())
      b->fields.insert("VAR", variable);
    auto *item = new BlockItem(b, this);
    item->setFlag(QGraphicsItem::ItemIsSelectable, false);
    scene()->addItem(item);
    m_items.insert(b, item);
    item->layout();
    const bool hat = b->def->shape == BlockDefinition::Hat;
    if (hat)
      y += HatH * 1.4;
    item->setPos(Margin + TabW, y);
    y += item->height() + NotchDepth + Spacing;
    maxW = qMax(maxW, item->width());
  }
  scene()->setSceneRect(0, 0, maxW + 2 * Margin + TabW, y + Margin);
  setMinimumWidth(qMin(int(maxW + 2 * Margin + TabW) + 4, 420));
  verticalScrollBar()->setValue(0);
}

void FlyoutView::mousePressEvent(QMouseEvent *e)
{
  BlockItem *item = nullptr;
  for (QGraphicsItem *i : items(e->pos()))
    if ((item = qgraphicsitem_cast<BlockItem *>(i)))
      break;
  if (e->button() != Qt::LeftButton || !item)
  {
    QGraphicsView::mousePressEvent(e);
    return;
  }
  // the grab point inside the block keeps its place under the mouse
  const QPointF offset = item->mapFromScene(mapToScene(e->pos()));
  m_workspace->startSpawn(item->block()->def->type, item->block()->fields, e->globalPosition().toPoint(), offset);
  m_spawning = true;
  e->accept();
}

void FlyoutView::mouseMoveEvent(QMouseEvent *e)
{
  if (m_spawning)
    m_workspace->moveSpawn(e->globalPosition().toPoint());
  else
    QGraphicsView::mouseMoveEvent(e);
}

void FlyoutView::mouseReleaseEvent(QMouseEvent *e)
{
  if (!m_spawning)
  {
    QGraphicsView::mouseReleaseEvent(e);
    return;
  }
  m_spawning = false;
  m_workspace->finishSpawn(e->globalPosition().toPoint());
}
