// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/simrelaynodedlg.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/relaycard.h"
#include "ui/relaychannelseditor.h"

SimRelayNodeEditor::SimRelayNodeEditor(QWidget *parent) : NodeEditor(parent), m_node(std::make_unique<SimRelayNode>())
{
  setObjectName("ui_simRelayNodeEditor");
  auto *top = new QVBoxLayout(this);
  top->setContentsMargins(0, 0, 0, 0);
  auto *form = new QFormLayout;
  top->addLayout(form);
  m_name = new QLineEdit(this);
  m_name->setObjectName("ui_simRelayName");
  m_name->setPlaceholderText(tr("e.g. Bench relays"));
  form->addRow(tr("&Name:"), m_name);
  m_count = new QSpinBox(this);
  m_count->setObjectName("ui_simRelayCount");
  m_count->setRange(1, SimRelayNode::kMaxCount);
  m_count->setToolTip(tr("Relays on the card; they switch at once, nothing is behind them"));
  form->addRow(tr("&Relays:"), m_count);
  m_confirm = new QCheckBox(tr("As&k before a relay goes on"), this);
  m_confirm->setObjectName("ui_simRelayConfirm");
  m_confirm->setToolTip(tr("A click switches a relay on only after a question, unless ARMed; single relays can be "
                           "left out below. Off never asks."));
  form->addRow(m_confirm);

  auto *relays = new QGroupBox(tr("Relays"), this);
  auto *relaysLayout = new QVBoxLayout(relays);
  auto *scroll = new QScrollArea(relays);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  m_relays = new RelayChannelsEditor;
  scroll->setWidget(m_relays);
  relaysLayout->addWidget(scroll);
  top->addWidget(relays, 1);

  connect(m_name, &QLineEdit::textChanged, this, [this] { setValid(!name().isEmpty()); });
  connect(m_count, &QSpinBox::valueChanged, this, &SimRelayNodeEditor::setCount);
  connect(m_confirm, &QCheckBox::toggled, m_relays, &RelayChannelsEditor::setAsking);
  load(tr("Relay card"), SimRelayNode());
}

SimRelayNodeEditor::~SimRelayNodeEditor() = default;

void SimRelayNodeEditor::load(const QString &name, const SimRelayNode &node)
{
  m_node = std::make_unique<SimRelayNode>();
  m_node->fromJson(node.toJson());
  m_name->setText(name);
  {
    const QSignalBlocker block(m_count);
    m_count->setValue(m_node->count());
  }
  m_confirm->setChecked(m_node->relayCard()->confirm());
  m_relays->setAsking(m_confirm->isChecked());
  m_relays->load(m_node->relayCard());
  setValid(!this->name().isEmpty());
}

void SimRelayNodeEditor::setCount(int count)
{
  // the rows as edited into the node, then more or fewer
  m_relays->apply(m_node->relayCard());
  m_node->setCount(count);
  m_relays->load(m_node->relayCard());
}

QString SimRelayNodeEditor::name() const
{
  return m_name->text().trimmed();
}

std::unique_ptr<SimRelayNode> SimRelayNodeEditor::node() const
{
  auto node = std::make_unique<SimRelayNode>();
  node->fromJson(m_node->toJson());
  node->relayCard()->setConfirm(m_confirm->isChecked());
  m_relays->apply(node->relayCard());
  return node;
}

std::unique_ptr<LogicNode> SimRelayNodeEditor::logicNode() const
{
  return node();
}
