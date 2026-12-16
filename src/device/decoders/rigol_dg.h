// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>

#include "device/scpi/decoderscpi.h"
#include "device/scpi/scpigenerator.h"

/// The settings of a Rigol DG800/DG900/DG1000Z function generator over USB
/// (USBTMC), from libsigrok's rigol-dg driver (no device tried here,
/// docs/protocols/spec/rigol_dg.yaml). For each channel the plan asks
/// `SOUR<n>:FREQ?` and `SOUR<n>:VOLT?` (readings: frequency in Hz,
/// amplitude in Vpp) and every 8th round the shape (`SOUR<n>:FUNC?` →
/// "SIN"), the offset and the output (`OUTP<n>?` → ON|OFF).
/// Answers are plain numbers ("1.000000E+03") or names, LF-ended.
/// generatorOf() gives a model's channels, limits and commands as one
/// ScpiGenerator, for this decoder and for ScpiFunctionGenerator, which
/// reads all answers (MeterConnection::scpiAnswer) and sets the generator.
class DecoderRigolDG : public DecoderScpi
{
  Q_OBJECT
public:
  DecoderRigolDG(FrameFormat::DataFormat df);

  int pollInterval() const override { return 200; }
  /// One channel for DG811/821/831, else two.
  void setModel(const QString &model) override;
  static int channelsOf(const QString &model);
  static ScpiGenerator generatorOf(const QString &model);

  /// Frequency and amplitude: ids 0 1 for channel 1, 2 3 for channel 2.
  static constexpr int kValuesPerChannel = 2;
  enum Value { Ch1Frequency = 0, Ch1Amplitude = 1, Ch2Frequency = 2, Ch2Amplitude = 3 };

  using AmplitudeUnits = QHash<int, QString>;   ///< the last answer per channel (from 1); none: VPP
  /// The reading in @p line, the answer to @p asked of @p generator's plan().
  /// @p units keeps what the amplitudes are in. Also for a generator from a
  /// device description (DecoderScpiCustom).
  static std::optional<DmmResponse> reading(const ScpiGenerator &generator, AmplitudeUnits &units, const Asked &asked, const QString &line);

protected:
  int planChannels() const override { return m_generator.channelCount(); }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  ScpiGenerator m_generator = generatorOf({});
  AmplitudeUnits m_amplitudeUnits;
};
