// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// Bench supplies that speak SCPI over USB (USBTMC): Rigol DP700/DP800,
/// Keysight E36311A/12A/13A, Rohde & Schwarz HMC804x, NGE100B and
/// HMP2000/4000. QtDMM sends no SYST:REM, so the keys stay usable
/// (docs/protocols/spec/scpi_psu.yaml); ScpiPowerSupply sets voltage,
/// current, outputs and protection through the queue.
/// The models and their commands from libsigrok scpi-pps (profiles.c); no
/// device tried here, hence the "*".
///
/// Every channel of the model is measured, `MEAS:VOLT?` and `MEAS:CURR?`
/// each round, the channel chosen with `INST:NSEL 2` before them in the
/// same write (libsigrok's way for all three families; Rigol and Keysight
/// with a colon in front, `:INST:NSEL 2`; a one-channel model without).
/// The family tells the setting commands apart (control, ScpiPowerSupply).
/// Answers are plain numbers ("12.000", "+1.20000000E+01").
///
/// Values per channel U, I and P = U·I: ids 0 1 2 for channel 1, 3 4 5 for
/// channel 2 ... (12 for the four channels of the HMP4040). The voltage
/// comes with its answer, current and power with the current's.
class DecoderScpiPsu : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderScpiPsu(FrameFormat::DataFormat df);

  int pollInterval() const override { return 100; }
  /// The model's family and channels set the plan.
  void setModel(const QString &model) override;

  enum class Family { Rigol, Keysight /* and Agilent, HP */, RohdeSchwarz };
  /// What a channel can set (libsigrok's channel_spec).
  struct Rating
  {
    double uMin = 0, uMax = 0;   ///< V; a negative channel goes below 0
    double iMax = 0;             ///< A
  };
  /// A model QtDMM knows: its family and output channels.
  struct Profile
  {
    const char *vendor;
    const char *model;   ///< as in the device list, without the "*"
    Family family;
    int channels;
    Rating ratings[4];
  };
  /// A family's commands (libsigrok profiles.c), without channel and value.
  struct Commands
  {
    QByteArray select;                          ///< "INST:NSEL"
    QByteArray voltage, current;                ///< setpoints; "?" reads back
    QByteArray outputQuery, outputOn, outputOff;
    QByteArray ovp, ocp;                        ///< thresholds; empty: none
    QByteArray mode;                            ///< CV/CC query; empty: none
  };
  static const Commands &commands(Family family);
  /// @p command for channel @p ch (1..) of a model with @p channels: as it
  /// is with one channel, else "INST:NSEL 2;:VOLT 5.000" - one line, so its
  /// read-back names the channel too.
  static QByteArray onChannel(Family family, int channels, int ch, const QByteArray &command);
  static const QList<Profile> &profiles();
  /// The profile of @p model ("DP832 *", "Rigol DP832"); nullptr if none.
  static const Profile *profileOf(const QString &model);
  /// The questions for @p family with @p channels.
  static QList<Step> planOf(Family family, int channels);

  /// Values per channel: U, I, P.
  static constexpr int kValuesPerChannel = 3;

protected:
  int planChannels() const override { return m_channels; }
  /// Keysight and Rohde & Schwarz; not found documented for the Rigol DP.
  bool asksErrors() const override { return m_family != Family::Rigol; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  static void fill(DmmChannel &c, int id, double value, const QString &unit, const QString &name);

  int m_channels = 1;
  Family m_family = Family::Rigol;
  double m_voltage[4] = {};   ///< the last voltage of each channel, for P
};
