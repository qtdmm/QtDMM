// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "automation/ui/blockitem.h"

#include <QGraphicsView>
#include <QHash>

class BlockModel;
class BlockRegistry;
class WorkspaceView;

/// The blocks of one category, to drag into the workspace. Its blocks live
/// in a model of their own; a press starts a new block in the workspace and
/// the drag is handed over to it.
class FlyoutView : public QGraphicsView, public BlockItemHost
{
  Q_OBJECT
public:
  FlyoutView(const BlockRegistry *registry, WorkspaceView *workspace, QWidget *parent = nullptr);

  BlockItem *itemFor(const Block *block) const override
  {
    return m_items.value(block);
  }
  void showCategory(const QString &category);
  /// Follows the workspace's variables (call after model changes).
  void refreshVariables();

protected:
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;

private:
  BlockModel *m_model;
  WorkspaceView *m_workspace;
  QHash<const Block *, BlockItem *> m_items;
  bool m_spawning = false;
  class QGraphicsProxyWidget *m_createVariable;   ///< in the scene, so it scrolls with the blocks
  QString m_category;
  QStringList m_variables;
};
