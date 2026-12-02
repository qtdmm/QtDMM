// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class GraphModel;
class QToolButton;
class QVBoxLayout;

/// The ⚙ tab of a graph's side area: what the graph shows, working at
/// once. On top the switches (overview, min/max band, meter states,
/// patterned lines), below them the groups that fold, at the bottom
/// "More settings..." (the Graph page of the settings). It works on the
/// GraphModel; the graph follows the model (GraphView).
class GraphDisplayPanel : public QWidget
{
  Q_OBJECT
public:
  explicit GraphDisplayPanel(GraphModel *model, QWidget *parent = nullptr);

  /// A group that folds (title button, @p content below it), above "More settings...".
  void addGroup(const QString &title, QWidget *content);
  /// As wide as the widest group opened, also while they are folded.
  QSize sizeHint() const override;

Q_SIGNALS:
  /// "More settings..." was clicked.
  void moreSettings();

private:
  /// The switches from the model again.
  void fromModel();

  GraphModel  *m_model;
  QVBoxLayout *m_groups;
  QList<QWidget *> m_contents;   ///< the groups' contents
  QToolButton *m_overview;
  QToolButton *m_envelope;
  QToolButton *m_states;
  QToolButton *m_patterns;
};
