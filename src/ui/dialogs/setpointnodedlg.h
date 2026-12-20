// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "core/valueref.h"
#include "logic/setpointnode.h"
#include "ui/dialogs/nodeeditor.h"
#include "ui/sourcelist.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;

/// The settings of a setpoint node (SetpointNode): its name, the value that
/// sets, the device, channel and quantity it sets, its limits and step, its
/// clock and what it does without an input.
class SetpointNodeEditor : public NodeEditor
{
  Q_OBJECT
public:
  /// A device it can set: a supply or a generator of My devices.
  struct Target
  {
    QString     source;        ///< "device:<id>"
    QString     name;
    bool        generator = false;
    bool        simulated = false;   ///< a simulated one: no question before it is set
    QStringList channels;      ///< their names; empty: not open, CH1..CH4 offered
    bool        load = false;  ///< an electronic load (generator false)
    QString     quantity = {};   ///< offered first: the setpoint of the mode a load is in
  };

  explicit SetpointNodeEditor(QWidget *parent = nullptr);

  /// The values that may set (any value of My devices).
  void        setSources(const QList<SourceList::Source> &sources);
  void        setTargets(const QList<Target> &targets);
  /// As IntegralNodeEditor's.
  void        setLoopCheck(std::function<bool(const QList<ValueRef> &inputs)> makesLoop);

  void        load(const QString &name, const SetpointNode &node);
  QString     name() const override;
  std::unique_ptr<SetpointNode> node() const;
  std::unique_ptr<LogicNode> logicNode() const override;
  QString     model() const override { return QStringLiteral("QtDMM Setpoint"); }
  /// The target chosen, if it is one of the list.
  std::optional<Target> target() const;
  /// What the node will do, for the question before a real device is set
  /// ("CH1 voltage of Bench supply, 0 V to 12 V").
  QString     summary() const;
  /// The target's channel and quantity with the limits.
  QString     sets() const override;
  /// A real device: asks whether the node may set it.
  bool        confirmAccept(QWidget *parent) override;

private:
  /// The lower and upper limit as text, with the unit.
  std::pair<QString, QString> limitTexts() const;
  void        fillChannels();
  void        fillQuantities();
  void        validate();

  QLineEdit      *m_name;
  SourceList     *m_input;
  QComboBox      *m_target;
  QComboBox      *m_channel;
  QComboBox      *m_quantity;
  QLineEdit      *m_min;
  QLineEdit      *m_max;
  QLineEdit      *m_step;
  QDoubleSpinBox *m_period;
  QDoubleSpinBox *m_maxAge;
  QComboBox      *m_gap;
  QLineEdit      *m_fallback;
  QLabel         *m_status;
  QList<QLabel *> m_units;   ///< after the limits, the step and the fallback
  QList<Target>   m_targets;
  QString         m_storedTarget;   ///< a target not in the list (not in My devices any more)
  int             m_storedChannel = 0;
  QString         m_storedQuantity;
  bool        m_quantityChosen = false;   ///< stored or picked: kept, else the one the target offers first
  bool            m_on = true;
  std::function<bool(const QList<ValueRef> &)> m_makesLoop;
};
