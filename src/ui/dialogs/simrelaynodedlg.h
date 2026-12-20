// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "logic/simrelaynode.h"
#include "ui/dialogs/nodeeditor.h"

class QCheckBox;
class QLineEdit;
class QSpinBox;
class RelayChannelsEditor;

/// The settings of a simulated relay card (SimRelayNode), "Simulate →
/// Relay card" in the assistant and its gear: its name, how many relays (1
/// to 20), whether a relay goes on only after a question or ARM, and the
/// relays (RelayChannelsEditor: name, shown, exempted from ALL OFF, asked
/// before on). The relays' states stay as they were.
class SimRelayNodeEditor : public NodeEditor
{
  Q_OBJECT
public:
  explicit SimRelayNodeEditor(QWidget *parent = nullptr);
  ~SimRelayNodeEditor() override;

  void        load(const QString &name, const SimRelayNode &node);
  QString     name() const override;
  /// The card as set.
  std::unique_ptr<SimRelayNode> node() const;
  std::unique_ptr<LogicNode> logicNode() const override;
  QString     model() const override { return QStringLiteral("QtDMM Relay card"); }
  RelayChannelsEditor *relays() const { return m_relays; }

private:
  /// The count changed: the rows follow, those kept as edited.
  void        setCount(int count);

  QLineEdit   *m_name;
  QSpinBox    *m_count;
  QCheckBox   *m_confirm;
  RelayChannelsEditor *m_relays;
  std::unique_ptr<SimRelayNode> m_node;   ///< as loaded, with the count as set
};
