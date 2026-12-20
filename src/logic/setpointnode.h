// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <optional>

#include <QMetaObject>
#include <QPointer>

#include "core/outputdevice.h"
#include "logic/logicnode.h"

/// A node that sets a supply's or a generator's value from its one input
/// (plan tmp/sollwert_knoten_plan.md): a formula, a script node's output or
/// a meter's value becomes the voltage, the current limit, the frequency,
/// the amplitude, the offset or the duty of one channel of an open device.
///
/// - **Clock:** it computes on its period (500 ms by default), with the
///   input's last reading if it is not older than maxAgeMs(); a value is
///   sent when it changed by step() or more (0: any change).
/// - **Limits:** the node's minimum and maximum within the device's; a
///   value beyond is set to the limit (problem "Clamped").
/// - **No input** (none yet, or too old): gap() says - hold the last value,
///   set fallback(), or switch the output off (once).
/// - **EXT:** while it is on and running it holds the channel
///   (OutputDevice::claimExternal()): the front shows EXT, its knobs and
///   SCPI are locked. Off, stopped or deleted it lets go; the value stays.
/// - **All off wins:** after allOff() or a lost connection it sets nothing
///   until a person switches it off and on again. It never switches an
///   output on.
/// - **Output:** the value the device read back (else the one sent).
class SetpointNode : public LogicNode
{
public:
  static constexpr const char *kType = "setpoint";
  static constexpr int kDefaultPeriodMs = 500;
  /// setLimits()'s "the device's".
  static constexpr double kNoLimit = OutputDevice::kNone;

  enum class Gap { Hold, Fallback, Off };

  /// Finds the output device of a source ("device:<id>"); the runner's.
  using Finder = std::function<OutputDevice *(const QString &source)>;

  SetpointNode();
  ~SetpointNode() override;

  QString type() const override { return QString::fromLatin1(kType); }
  QList<Output> outputs() const override;
  Values  evaluate(const Context &ctx) override;
  Values  bypass(const Context &ctx) override;
  void    setRunning(bool running) override;
  QString problem() const override { return m_problem; }
  QString problemBrief() const override { return m_brief; }
  QString note() const override { return m_note; }
  /// "continue": after all off, sets again.
  QList<Control> controls() const override;
  void    press(const QString &id) override;
  /// Continue only while stopped by all outputs off (N1).
  bool    enabled(const QString &id) const override { return id != QLatin1String("continue") || m_locked; }
  QJsonObject parameters() const override;
  void    setParameters(const QJsonObject &p) override;

  void    setFinder(Finder finder) { m_find = std::move(finder); }
  /// Its name, for the channel it holds ("set by Ramp"); held already,
  /// the channel says the new one.
  void    setOwnerName(const QString &name);

  /// @name What it sets
  /// @{
  QString target() const { return m_target; }
  void    setTarget(const QString &source, int channel, const QString &quantity);
  int     channel() const { return m_channel; }
  /// "voltage", "current" (supply), "frequency", "amplitude", "offset",
  /// "duty" (generator), "current", "voltage", "resistance", "power" (the
  /// setpoint of that mode of a load: it does not change the load's mode)
  QString quantity() const { return m_quantity; }
  /// The quantities a target can take, for the dialog.
  static QStringList supplyQuantities();
  static QStringList generatorQuantities();
  static QStringList loadQuantities();
  /// @p quantity's unit ("V", "A", "Hz", "Vpp", "%", "Ω", "W").
  static QString unitOf(const QString &quantity);
  double  minimum() const { return m_min; }
  double  maximum() const { return m_max; }
  void    setLimits(double min, double max) { m_min = min; m_max = max; }
  double  step() const { return m_step; }
  void    setStep(double step) { m_step = qMax(0.0, step); }
  Gap     gap() const { return m_gap; }
  void    setGap(Gap gap) { m_gap = gap; }
  double  fallback() const { return m_fallback; }
  void    setFallback(double v) { m_fallback = v; }
  /// After all off: sets nothing until switched off and on.
  bool    locked() const { return m_locked; }
  /// @}

private:
  /// Holds @p device (claims, listens for all off), lets the one before go.
  void    bind(OutputDevice *device);
  void    unbind();
  /// How the quantity is set on the device bound: its limits, a request,
  /// the value it has, its digits; none for a quantity it does not have.
  struct Access
  {
    double lo, hi;
    std::function<bool(double)> request;
    double value;    ///< read back, else requested; NaN: none
    int    decimals = -1;
  };
  std::optional<Access> access() const;
  /// Sends @p value; false when the device took no request.
  bool    send(double value);
  /// The value the device has now: read back, else requested; NaN: none.
  double  current() const;
  /// The device's limits of the quantity within the node's.
  std::pair<double, double> limits() const;
  void    setProblem(const QString &problem, const QString &brief);

  Finder  m_find;
  QString m_target;
  int     m_channel = 0;
  QString m_quantity = QStringLiteral("voltage");
  double  m_min = kNone, m_max = kNone;
  double  m_step = 0;
  Gap     m_gap = Gap::Hold;
  double  m_fallback = 0;

  QPointer<OutputDevice> m_device;
  QMetaObject::Connection m_disarmed;
  bool    m_claimed = false;
  bool    m_locked = false;
  bool    m_gapOffDone = false;
  double  m_sent = kNone;   ///< the last value sent
  QString m_problem, m_brief, m_note;
  QString m_ownerName;
  int     m_decimals = -1;   ///< the target channel's resolution, once known

  static constexpr double kNone = OutputDevice::kNone;
};
