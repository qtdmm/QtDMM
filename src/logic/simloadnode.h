// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <memory>

#include "core/electronicload.h"
#include "logic/logicnode.h"

class SimElectronicLoad;

/// A simulated electronic load on a simulated source: a logic node without
/// inputs, on a clock as the simulated supply (250 ms), that is the backend
/// of an ElectronicLoad - its front sets the mode and setpoints and switches
/// the input.
///
/// - **The source** it loads is a battery or supply as a voltage behind an
///   internal resistance (Source: 12 V, 0.5 Ω at first), so that every mode
///   shows what it does: CC draws its current and the voltage sags, CV holds
///   its voltage below the source's, CR is a resistor, CP takes its power
///   (at most the source's maximum, E² / 4 Ri).
/// - **Ratings** as a small bench load: kMaxCurrent, kMaxVoltage, kMaxPower.
///   Above the power rating the input goes off and the fault is OPP, as a
///   real load protects itself.
/// - **Values:** U, I and P of its one channel while shown, ordinary values
///   of the source (graph, table, limit test, other nodes).
/// - **The input always starts off**, whatever was set before. Stored with
///   its entry (parameters()): the source, the mode, the setpoints, the
///   channel's settings.
class SimLoadNode : public LogicNode
{
public:
  static constexpr const char *kType = "simload";
  static constexpr int kDefaultPeriodMs = 250;
  static constexpr double kMaxCurrent = 40;
  static constexpr double kMaxVoltage = 150;
  static constexpr double kMaxPower = 400;
  static constexpr double kMinResistance = 0.05;
  static constexpr double kMaxResistance = 7500;

  /// What it loads: E behind Ri.
  struct Source
  {
    double voltage = 12;       ///< V, 0..kMaxVoltage
    double resistance = 0.5;   ///< Ω, at least 1 mΩ
    bool   operator==(const Source &o) const = default;
  };

  SimLoadNode();
  ~SimLoadNode() override;

  QString type() const override { return QString::fromLatin1(kType); }
  QList<Output> outputs() const override;
  Values  evaluate(const Context &ctx) override;
  QJsonObject parameters() const override;
  void    setParameters(const QJsonObject &p) override;
  QJsonObject setUpParameters() const override;
  ElectronicLoad *electronicLoad() override;

  Source  source() const { return m_source; }
  void    setSource(const Source &source);
  ElectronicLoad::Mode mode() const { return m_mode; }
  void    setMode(ElectronicLoad::Mode mode);
  double  setpoint(ElectronicLoad::Mode mode) const { return m_setpoints[size_t(mode)]; }
  void    setSetpoint(ElectronicLoad::Mode mode, double value);
  bool    input() const { return m_input; }
  void    switchInput(bool on);
  /// U and I of the input with the source, the mode and the setpoint as
  /// they are (I 0 with the input off); the model, for the tests.
  std::pair<double, double> operatingPoint() const;

private:
  friend class SimElectronicLoad;
  Source  m_source;
  ElectronicLoad::Mode m_mode = ElectronicLoad::Mode::CC;
  /// per mode: A, V, Ω, W
  std::array<double, ElectronicLoad::kModes> m_setpoints { 1, 10, 100, 10 };
  bool    m_input = false;
  std::unique_ptr<SimElectronicLoad> m_load;
};
