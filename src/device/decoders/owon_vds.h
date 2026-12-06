// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// The automatic measurements of an OWON VDS1022 PC oscilloscope, read from
/// the SCPI server of OWON's PC software (a raw socket, port 5188 by
/// default; the scope itself has USB only). Read only: QtDMM asks
/// `:MEASure<n>:<item>?` and `:CHANnel<n>:HARDfreq?`, one at a time, for
/// both channels, and sets nothing.
///
/// From the VDS Series SCPI Protocol V1.3 (ablage/owon/), tried with a
/// VDS1022I, firmware V5.0.1 (03.12.2026, docs/protocols/spec/owon_vds.yaml):
/// - `:MEASure<n>:` names the channel; `:MEASure:` without it measures the
///   channel selected in the software, and `:MEASure:SOURce` changes nothing.
/// - an answer is the bare number in V or s ("2.12", "4.66E-4"), the counter
///   "5999.97 Hz", and ends in LF CR; "?" when nothing can be measured (a
///   clipped signal, FREQuency? on a square wave), "CAN NOT ANALYSE THE
///   ORDER" or "FIALED" for a command the server does not know.
///
/// The values (ids, CH2 from 6): peak-to-peak, frequency (the hardware
/// counter), RMS of whole periods (CYCRms), maximum, minimum, average.
class DecoderOwonVDS : public DecoderScpi
{
  Q_OBJECT
public:
  DecoderOwonVDS(FrameFormat::DataFormat df);

  /// OWON's VDS software ("owon-vds-tiny" on Linux) serves the SCPI.
  CompanionInfo companion() const override;

  /// The software answers within a few ms.
  int pollInterval() const override { return 200; }

  /// CH1's peak-to-peak first: the main value, there without a periodic signal too.
  enum Value { PeakToPeak = 0, Frequency, Rms, Maximum, Minimum, Average };
  static constexpr int kValuesPerChannel = 6;

protected:
  int planChannels() const override { return 2; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;
};
