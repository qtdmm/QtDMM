// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "logic/simloadnode.h"
#include "ui/dialogs/nodeeditor.h"

class QDoubleSpinBox;
class QLineEdit;

/// The settings of a simulated electronic load (SimLoadNode), "Simulated →
/// Electronic load" in the assistant and its gear: its name and the source
/// it loads - a voltage behind an internal resistance (12 V, 0.5 Ω at
/// first: a small battery). Mode, setpoints and the input stay as they were.
class SimLoadNodeEditor : public NodeEditor
{
  Q_OBJECT
public:
  explicit SimLoadNodeEditor(QWidget *parent = nullptr);
  ~SimLoadNodeEditor() override;

  void        load(const QString &name, const SimLoadNode &node);
  QString     name() const override;
  /// The load as set, its mode, setpoints and channel settings as loaded.
  std::unique_ptr<SimLoadNode> node() const;
  std::unique_ptr<LogicNode> logicNode() const override;
  QString     model() const override { return QStringLiteral("QtDMM Electronic load"); }

private:
  QLineEdit   *m_name;
  QDoubleSpinBox *m_voltage, *m_resistance;
  std::unique_ptr<SimLoadNode> m_node;   ///< as loaded
};
