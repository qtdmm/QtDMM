// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <functional>
#include <memory>
#include <optional>

#include "core/reading.h"
#include "core/sampletypes.h"
#include "core/valueref.h"

class ElectronicLoad;
class OutputDevice;
class RelayCard;
class FunctionGenerator;
class PowerSupply;

/// A logic node: a source of values computed from other values (concept
/// tmp/redesign/logikknoten_konzept.md §5-§8). It is a source like a device
/// - its outputs are readings of its own source, recorded, shown, exported
/// and served like a meter's -, but has no port, protocol or keys.
///
/// This class is the common form; there is no general node, only its
/// specialisations (formula, integral, generator ...). It knows no session:
/// NodeRunner gives it the inputs and takes its outputs.
///
/// - **Inputs:** any values of any source (ValueRef), none for a generator.
///   The leading input triggers a computation when a new reading of it
///   comes; the others take their last reading if it is not older than
///   maxAgeMs(). A node with a period computes on a clock instead.
/// - **Outputs:** up to kMaxValues, each a value or (later) an event.
/// - **On/off:** off is the bypass, which each specialisation defines
///   (bypass(): a filter passes its input on, a formula gives nothing).
/// - **State:** a node may keep state (an integral); reset() clears it.
class LogicNode
{
public:
  /// What an output delivers: a value, as a meter's, or an event (a
  /// switching relay, a comparison) - the common form has it, 27.1 uses
  /// values only.
  enum class OutputKind { Value, Event };
  struct Output
  {
    QString    name;   ///< shown in the views; empty: named by what it measures
    QString    unit;   ///< with prefix as the decoders spell it ("W", "mA", "Ohm"); empty: none
    OutputKind kind = OutputKind::Value;
    QString    coupling;   ///< "DC", "AC" or empty, shown as a meter shows it
    int        decimals = -1;   ///< fixed decimals in its unit as given (a setpoint's resolution); -1: as a meter autoranges
  };
  /// The inputs as they are when the node computes: the reading of each
  /// input, or none when it has none or one older than maxAgeMs().
  struct Context
  {
    QList<std::optional<Reading>> inputs;
    /// For a node that takes devices (takesDevices()): each input's values
    /// by id (0 the main one), those young enough; inputs has the main one.
    QList<QMap<int, Reading>> values;
    qint64 t = 0;      ///< the time of the computation on the core clock (Sample::now()): the leading input's, or the clock's
    qint64 wall = 0;   ///< the same as ms since the epoch
  };
  /// An element on its front panel (NodeBar): a key pressed by a click, a
  /// switch that stays in or out (checked()), or an LED that shows a state
  /// (checked(): lit). Ids are the node's own ("zero", "hold").
  struct Control
  {
    enum class Kind { Key, Switch, Led };
    QString id;
    QString text;
    QString toolTip;
    Kind    kind = Kind::Key;
  };
  /// The outputs of one computation: a number for each, or none (a gap);
  /// fewer than outputs(): the rest none.
  using Values = QList<std::optional<double>>;

  virtual ~LogicNode() = default;

  /// The kind, as stored ("formula", "integral", "generator").
  virtual QString type() const = 0;
  /// The outputs it has now (they may follow its parameters).
  virtual QList<Output> outputs() const = 0;
  /// Computes the outputs from @p ctx; may change the node's state.
  virtual Values evaluate(const Context &ctx) = 0;
  /// Whether an input is a whole device (a formula's v1, v1.2 ...): the
  /// runner then gives all its values (Context::values) and computes when
  /// the leading device's main value comes, after the others of that
  /// frame. Otherwise an input is one value (ValueRef).
  virtual bool takesDevices() const { return false; }
  /// What it gives while switched off: by default nothing (a gap).
  virtual Values bypass(const Context &ctx) { Q_UNUSED(ctx); return {}; }
  /// Clears its state (an integral back to 0); nothing by default.
  virtual void reset() {}
  /// Whether the start of a recording clears its state (reset()): an
  /// integral counts from the recording's start.
  virtual bool resetsOnRecording() const { return false; }
  /// Its state (an integral's sum), to carry over when the node is opened
  /// anew with changed settings and the same inputs; empty: none.
  virtual QJsonObject state() const { return {}; }
  virtual void setState(const QJsonObject &s) { Q_UNUSED(s); }
  /// What is wrong with the last computation besides old inputs (a reading
  /// in another unit than the integral's); the runner shows it as its state.
  virtual QString problem() const { return {}; }
  /// problem() in a few words, for a display (empty: problem() itself).
  virtual QString problemBrief() const { return {}; }
  /// What is worth knowing about the last computation without being wrong
  /// (a setpoint at its limit): the value is shown, this in the LED's
  /// tooltip; empty: nothing.
  virtual QString note() const { return {}; }
  /// The keys, switches and LEDs of its front panel, left to right; none
  /// by default (a formula: its panel has the status LED and the gear only).
  virtual QList<Control> controls() const { return {}; }
  /// A switch in, an LED lit.
  virtual bool checked(const QString &id) const { Q_UNUSED(id); return false; }
  /// Whether a key or switch of controls() can be used now (a setpoint
  /// node's Continue only while it is stopped).
  virtual bool enabled(const QString &id) const { Q_UNUSED(id); return true; }
  /// A key or switch of controls() clicked.
  virtual void press(const QString &id) { Q_UNUSED(id); }
  /// Whether off (isOn() false) is a state of its own, kept with the entry
  /// (an integral's HOLD); for the others off is no more than disconnected.
  virtual bool holds() const { return false; }
  /// The power supply it simulates (SimPsuNode), for its front panel; none
  /// for the others. The node keeps it.
  virtual PowerSupply *powerSupply() { return nullptr; }
  /// The function generator it simulates (SimGenNode), likewise.
  virtual FunctionGenerator *functionGenerator() { return nullptr; }
  /// The electronic load it simulates (SimLoadNode), likewise.
  virtual ElectronicLoad *electronicLoad() { return nullptr; }
  /// The relay card it simulates (SimRelayNode), likewise.
  virtual RelayCard *relayCard() { return nullptr; }
  /// Whichever of them it simulates; none: nullptr.
  OutputDevice *outputDevice();
  /// Its own parameters (formula, unit, ...), stored with the entry; the
  /// common ones (inputs, leading, max age, period, on) are the runner's.
  virtual QJsonObject parameters() const { return {}; }
  virtual void setParameters(const QJsonObject &p) { Q_UNUSED(p); }
  /// parameters() without what is turned while it runs (a supply's
  /// setpoints, a generator's waveform): what a changed bench is told by.
  virtual QJsonObject setUpParameters() const { return parameters(); }

  /// @name Answers that come later (a script node's process)
  /// @{
  /// What deliverLater() calls: the values of the computation at @p t /
  /// @p wall, the times evaluate() was given.
  using Deliver = std::function<void(const Values &values, qint64 t, qint64 wall)>;
  /// Whether evaluate() only asks and the values come through the Deliver
  /// set here (setDeliver()); evaluate()'s own return is then ignored.
  virtual bool deliversLater() const { return false; }
  void        setDeliver(Deliver deliver) { m_deliver = std::move(deliver); }
  /// The runner starts and stops: a node with a process of its own starts
  /// it and ends it here; nothing by default.
  virtual void setRunning(bool running) { Q_UNUSED(running); }
  /// @}

  /// @name The common form
  /// @{
  QList<ValueRef> inputs() const { return m_inputs; }
  void        setInputs(const QList<ValueRef> &inputs) { m_inputs = inputs; }
  /// The input whose new readings trigger a computation (the first by default).
  int         leadingInput() const { return m_inputs.isEmpty() ? -1 : qBound(0, m_leading, int(m_inputs.size()) - 1); }
  void        setLeadingInput(int index) { m_leading = index; }
  /// A reading of another input older than this, relative to the leading
  /// one's, is no reading (3 s as the calculated value had it).
  int         maxAgeMs() const { return m_maxAgeMs; }
  void        setMaxAgeMs(int ms) { m_maxAgeMs = qMax(1, ms); }
  /// A clock instead of the leading input (a generator): 0 = none.
  int         periodMs() const { return m_periodMs; }
  void        setPeriodMs(int ms) { m_periodMs = qMax(0, ms); }
  /// On (computes) or off (bypass()): an integral's HOLD (holds()).
  bool        isOn() const { return m_on; }
  void        setOn(bool on) { m_on = on; }
  /// The common form and the node's parameters as one object, as stored.
  QJsonObject toJson() const;
  /// Reads toJson(): the common form, then setParameters().
  void        fromJson(const QJsonObject &o);
  /// @}

  /// @p unit as the decoders spell it: "°C" C, "°F" dF, "Ω" Ohm (with
  /// its prefix: "kΩ" kOhm); others as they are.
  static QString canonicalUnit(const QString &unit);

  /// A node of @p type ("formula"), with defaults; null for a type unknown.
  static std::unique_ptr<LogicNode> create(const QString &type);
  /// A node as toJson() stored it, as compact JSON text (an entry's
  /// Node/json); null when it does not read or its type is unknown.
  static std::unique_ptr<LogicNode> fromJsonText(const QString &text);
  QString     toJsonText() const;
  /// toJson() without on and with setUpParameters(), as compact JSON text:
  /// equal for two set-ups that differ only in what is turned while it runs.
  QString     setUpText() const;

  /// Would a node with @p source taking @p inputs close a loop? @p inputsOf
  /// gives the inputs of any other node's source (empty for a device). A
  /// node may not take its own values either.
  static bool makesLoop(const QString &source, const QList<ValueRef> &inputs,
                        const std::function<QList<ValueRef>(const QString &source)> &inputsOf);

private:
  QList<ValueRef> m_inputs;
  int  m_leading = 0;
  int  m_maxAgeMs = 3000;
  int  m_periodMs = 0;
  bool m_on = true;
  Deliver m_deliver;

protected:
  /// For a node that deliversLater(): hands its values to the runner.
  void        deliverLater(const Values &values, qint64 t, qint64 wall)
  {
    if (m_deliver)
      m_deliver(values, t, wall);
  }
};
