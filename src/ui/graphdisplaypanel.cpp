// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/graphdisplaypanel.h"

#include <QGridLayout>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/graphmodel.h"

GraphDisplayPanel::GraphDisplayPanel(GraphModel *model, QWidget *parent) : QWidget(parent), m_model(model)
{
  setObjectName("ui_graphDisplayPanel");
  auto *box = new QVBoxLayout(this);
  box->setContentsMargins(6, 6, 6, 6);
  auto *grid = new QGridLayout;
  grid->setSpacing(4);
  auto toggle = [&](const char *name, const QString &text, int at, void (GraphModel::*set)(bool))
  {
    auto *b = new QToolButton(this);
    b->setObjectName(name);
    b->setText(text);
    b->setCheckable(true);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(b, &QToolButton::toggled, m_model, set);
    // on: the palette's highlight and a tick, so it reads also without colour
    connect(b, &QToolButton::toggled, b, [b, text](bool on) { b->setText(on ? QString(QChar(0x2713)) + ' ' + text : text); });
    b->setStyleSheet("QToolButton:checked { background: palette(highlight); color: palette(highlighted-text); }");
    grid->addWidget(b, at / 2, at % 2);
    return b;
  };
  m_overview = toggle("ui_displayOverview", tr("Overview"), 0, &GraphModel::setMinimapVisible);
  m_envelope = toggle("ui_displayEnvelope", tr("Min/max band"), 1, &GraphModel::setEnvelopeVisible);
  m_states = toggle("ui_displayStates", tr("Meter states"), 2, &GraphModel::setStatesVisible);
  m_patterns = toggle("ui_displayPatterns", tr("Patterned lines"), 3, &GraphModel::setPatternedLines);
  box->addLayout(grid);
  m_groups = new QVBoxLayout;
  m_groups->setSpacing(2);
  box->addLayout(m_groups);
  box->addStretch(1);
  // a flat button in the text colour: readable in every scheme (a link's blue was not)
  auto *more = new QToolButton(this);
  more->setObjectName("ui_displayMore");
  more->setText(tr("More settings..."));
  more->setAutoRaise(true);
  more->setToolTip(tr("The Graph page of the settings: colours, line, points, width"));
  connect(more, &QToolButton::clicked, this, &GraphDisplayPanel::moreSettings);
  box->addWidget(more, 0, Qt::AlignLeft);
  fromModel();
  connect(m_model, &GraphModel::overviewChanged, this, &GraphDisplayPanel::fromModel);
  connect(m_model, &GraphModel::lookChanged, this, &GraphDisplayPanel::fromModel);
}

void GraphDisplayPanel::fromModel()
{
  const std::pair<QToolButton *, bool> state[] = { { m_overview, m_model->minimapVisible() },
                                                   { m_envelope, m_model->envelopeVisible() },
                                                   { m_states, m_model->statesVisible() },
                                                   { m_patterns, m_model->patternedLines() } };
  for (const auto &[b, on] : state)
    b->setChecked(on);   // the model's setters return when nothing changes
}

QSize GraphDisplayPanel::sizeHint() const
{
  // as wide as the widest group opened: the width does not jump on folding
  QSize size = QWidget::sizeHint();
  const QMargins m = layout()->contentsMargins();
  for (const QWidget *content : m_contents)
    size.setWidth(qMax(size.width(), content->sizeHint().width() + m.left() + m.right()));
  return size;
}

void GraphDisplayPanel::addGroup(const QString &title, QWidget *content)
{
  auto *head = new QToolButton(this);
  head->setText(title);
  head->setCheckable(true);
  head->setAutoRaise(true);
  head->setArrowType(Qt::RightArrow);
  head->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  head->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  content->setParent(this);
  content->hide();
  connect(head, &QToolButton::toggled, this, [head, content](bool open)
  {
    head->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    content->setVisible(open);
  });
  m_groups->addWidget(head);
  m_groups->addWidget(content);
  m_contents << content;
}
