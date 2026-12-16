// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/functiongenerator.h"
#include "device/scpi/decoderscpi.h"

/// Siglent SDG1000X, SDG1000X Plus, SDG2000X and SDG6000X function
/// generators, two channels (Siglent's programming guide PG02-E05C and the
/// data sheets; no device tried here, docs/protocols/spec/siglent_sdg.yaml).
/// Not SCPI's SOURce tree but commands of their own, one answer with all
/// settings of a channel:
///
///     C1:BSWV?  ->  C1:BSWV WVTP,SINE,FRQ,100HZ,PERI,0.01S,AMP,2V,OFST,0V,...
///     C1:OUTP?  ->  C1:OUTP ON,LOAD,HZ,PLRT,NOR
///
/// Every answer names its channel. The amplitude (AMP) is always Vpp, for
/// the load the generator is told: at 50 Ohm half of what high-Z gives.
/// SiglentSdgGenerator reads the answers too and sets the generator. The
/// instrument has no SYST:ERR?; it keeps or limits what it cannot do, and
/// the read-back shows it.
class DecoderSiglentSDG : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderSiglentSDG(FrameFormat::DataFormat df);

  int pollInterval() const override { return 200; }

  static constexpr int kChannels = 2;
  /// Frequency and amplitude: ids 0 1 for channel 1, 2 3 for channel 2.
  static constexpr int kValuesPerChannel = 2;

  /// The settings in an answer to BSWV?; NaN: not in it (a DC has no
  /// frequency), or not as documented ("1,000HZ").
  struct Wave
  {
    int     channel = 0;         ///< from 1
    QString type;                ///< "SINE"
    double  frequency, amplitude, offset, duty, symmetry;
  };
  static std::optional<Wave> wave(const QString &answer);
  /// The answer to OUTP?.
  struct Output
  {
    int    channel = 0;          ///< from 1
    bool   on = false;
    double load = 0;             ///< Ohm; infinite: high-Z; 0: not told
  };
  static std::optional<Output> output(const QString &answer);

  /// What @p model can set: the highest frequency per shape.
  static FunctionGenerator::ChannelInfo channelInfo(const QString &model);
  /// The highest amplitude (Vpp) into high-Z of @p model's @p shape at
  /// @p frequency; NaN: the lowest it has.
  static double maxAmplitude(const QString &model, FunctionGenerator::Shape shape, double frequency);

protected:
  int planChannels() const override { return kChannels; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;
};
