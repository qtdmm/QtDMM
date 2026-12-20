// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/simloadnodedlg.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

SimLoadNodeEditor::SimLoadNodeEditor(QWidget *parent) : NodeEditor(parent), m_node(std::make_unique<SimLoadNode>())
{
  setObjectName("ui_simLoadNodeEditor");
  auto *top = new QVBoxLayout(this);
  top->setContentsMargins(0, 0, 0, 0);
  auto *form = new QFormLayout;
  top->addLayout(form);
  m_name = new QLineEdit(this);
  m_name->setObjectName("ui_simLoadName");
  m_name->setPlaceholderText(tr("e.g. Test load"));
  form->addRow(tr("&Name:"), m_name);
  // what it loads
  auto *source = new QGroupBox(tr("The source it loads"), this);
  auto *sourceForm = new QFormLayout(source);
  // plain words (L5): what the numbers mean for the load
  auto *hint = new QLabel(tr("A battery or a supply: its voltage sags the more current the load draws. The load "
                             "takes at most the power the source gives (with 12 V and 0.5 Ω: 72 W). Above %1 W it "
                             "protects itself and switches its input off (OPP).")
                            .arg(SimLoadNode::kMaxPower),
                          source);
  hint->setWordWrap(true);
  sourceForm->addRow(hint);
  m_voltage = new QDoubleSpinBox(source);
  m_voltage->setObjectName("ui_simLoadVoltage");
  m_voltage->setRange(0, SimLoadNode::kMaxVoltage);
  m_voltage->setDecimals(2);
  m_voltage->setSuffix(QStringLiteral(" V"));
  m_voltage->setToolTip(tr("Its voltage with nothing drawn"));
  m_resistance = new QDoubleSpinBox(source);
  m_resistance->setObjectName("ui_simLoadResistance");
  m_resistance->setRange(0.001, 100);
  m_resistance->setDecimals(3);
  m_resistance->setSuffix(QStringLiteral(" Ω"));
  m_resistance->setToolTip(tr("How much its voltage sags per ampere drawn"));
  sourceForm->addRow(tr("&Voltage:"), m_voltage);
  sourceForm->addRow(tr("&Internal resistance:"), m_resistance);
  top->addWidget(source);
  top->addStretch(1);
  connect(m_name, &QLineEdit::textChanged, this, [this] { setValid(!name().isEmpty()); });
  load(tr("Electronic load"), SimLoadNode());
}

SimLoadNodeEditor::~SimLoadNodeEditor() = default;

void SimLoadNodeEditor::load(const QString &name, const SimLoadNode &node)
{
  m_node = std::make_unique<SimLoadNode>();
  m_node->fromJson(node.toJson());
  m_name->setText(name);
  m_voltage->setValue(node.source().voltage);
  m_resistance->setValue(node.source().resistance);
  setValid(!this->name().isEmpty());
}

QString SimLoadNodeEditor::name() const
{
  return m_name->text().trimmed();
}

std::unique_ptr<SimLoadNode> SimLoadNodeEditor::node() const
{
  auto node = std::make_unique<SimLoadNode>();
  node->fromJson(m_node->toJson());
  node->setSource({ m_voltage->value(), m_resistance->value() });
  return node;
}

std::unique_ptr<LogicNode> SimLoadNodeEditor::logicNode() const
{
  return node();
}
