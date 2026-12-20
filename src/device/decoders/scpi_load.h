// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"
#include "device/scpi/scpiload.h"

/// Electronic loads that speak SCPI over USB (USBTMC) or the network:
/// Siglent SDL1020X and SDL1030X, also -E. The commands from Siglent's
/// SDL1000X Programming Guide (E02B); no device tried here, hence the "*".
///
/// Each round asks for voltage, current and power; input, mode and the
/// setpoints are read back now and then for ScpiElectronicLoad, which sets
/// them (docs/protocols/spec/scpi_load.yaml). Values: U, I, P, ids 0 1 2.
///
/// The guide tells the ranges for current and voltage, none for power and
/// resistance: CP and CR are read, not set.
class DecoderScpiLoad : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderScpiLoad(FrameFormat::DataFormat df);

  int pollInterval() const override { return 100; }
  void setModel(const QString &model) override;

  /// The commands and ratings of @p model.
  static ScpiLoad loadOf(const QString &model);

protected:
  int planChannels() const override { return m_load.channelCount(); }
  bool asksErrors() const override { return m_load.errors; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  ScpiLoad m_load;
  QList<double> m_voltages;   ///< DecoderScpiPsu::reading()
};
