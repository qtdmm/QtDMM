// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QTimer>
#include <memory>
#include <optional>

#include "core/reading.h"
#include "logic/logicnode.h"

class DeviceSession;
class MeterController;

/// Runs a LogicNode for its MeterController (Kind::Node) in a DeviceSession:
/// takes the readings of its inputs from the session's sources - devices
/// and other nodes, open now or later -, computes when the leading input
/// brings a new one (or on the node's clock), and delivers the outputs as
/// the node's readings, at the leading input's time.
///
/// It runs while its controller is wanted (connectMeter(true)). An input
/// that is not open, has no reading yet or one older than the node's
/// maximum age is none: the node decides what it gives then (a formula a
/// gap), and the controller's state says which input it waits for.
/// A child of the controller.
class NodeRunner : public QObject
{
  Q_OBJECT
public:
  NodeRunner(DeviceSession *session, MeterController *ctl, std::unique_ptr<LogicNode> node);
  ~NodeRunner() override;

  LogicNode   *node() const { return m_node.get(); }
  /// The runner of a node's controller, null for a device.
  static NodeRunner *of(const MeterController *ctl);
  /// The outputs of @p ctl, a real device's or a simulated one's; none: nullptr.
  static OutputDevice *outputsOf(const MeterController *ctl);
  /// Switches the node on or off (its LED): off gives its bypass().
  void        setOn(bool on);
  /// Clears its state (LogicNode::reset()).
  void        reset();
  /// A key or switch of its front panel (LogicNode::press()); a switch's
  /// state that holds (HOLD) is kept in its entry of My devices.
  void        press(const QString &id);

Q_SIGNALS:
  /// A key or switch was pressed (or a later answer came): the panel shows the states anew.
  void        controlsChanged();

private:
  /// The node as it is now into its entry of My devices (a supply's setpoints).
  void        store();
  /// The inputs' sources again: after one opened or closed, or a start.
  void        bind();
  void        onReading(int input, const Reading &r);
  /// Computes with the inputs as they are at @p t (core clock) / @p wall.
  void        compute(qint64 t, qint64 wall);
  /// The leading device's frame at @p t: computed once the inputs computed
  /// from that device (m_sameFrame) have their result of it, else kept
  /// (m_pending) until they have, or until the next frame.
  void        computeFrame(qint64 t, qint64 wall);
  /// Whether all of m_sameFrame have a reading at @p t.
  bool        frameComplete(qint64 t) const;
  /// Whether node @p source takes @p device, directly or through others.
  bool        dependsOn(const QString &source, const QString &device) const;
  void        deliver(const LogicNode::Values &values, qint64 t, qint64 wall);
  /// Starts or stops with the controller's wish.
  void        follow();
  /// Before a computation, or when an input stops: what it waits for - an
  /// input not open, or one open but not delivering (and why: "Waiting for
  /// Calculated: Input not open: Simulated").
  void        showWaiting();
  /// Whether @p source is one of the node's inputs.
  bool        takes(const QString &source) const;
  /// An input as the state names it: its device's name in My devices.
  QString     inputName(const ValueRef &ref) const;

  DeviceSession   *m_session;
  MeterController *m_ctl;
  std::unique_ptr<LogicNode> m_node;
  QList<std::optional<Reading>> m_last;   ///< per input (a device's main value)
  QList<QMap<int, Reading>> m_values;     ///< per input, by id, when the node takes devices
  QList<QMetaObject::Connection> m_links;
  QList<int>       m_sameFrame;   ///< inputs that are nodes on the leading device (bind())
  std::optional<std::pair<qint64, qint64>> m_pending;   ///< a frame waiting for them: t, wall
  QTimer           m_clock;
  QTimer           m_store;   ///< store() a moment after a supply's setpoint changed
  bool             m_running = false;
  QString          m_outputs;   ///< a node that delivers later: its outputs last seen
};
