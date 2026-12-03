// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// The automatic measurements of an OWON VDS1022 PC oscilloscope, read from
/// the SCPI server of OWON's PC software (a raw socket, port 5188 by
/// default; the scope itself has USB only). Read only: QtDMM asks
/// `:MEASure:<item>?`, one item at a time, and sets nothing.
///
/// Tried with VDS1022I firmware V5.0.1 and the OWON software (03.12.2026,
/// docs/protocols/spec/owon_vds.yaml):
/// - the values are those of the channel selected in the software (its
///   channel box clicked); `:MEASure:SOURce CH2` answers SUCCESS and changes
///   nothing, a channel in the question is refused. So the values are the
///   "selected channel", without CH1/CH2.
/// - an answer is the bare number in V, Hz or s ("2.12", "4.66E-4") and
///   ends in LF CR; "?" when nothing can be measured (a clipped signal, not
///   a whole period), "CAN NOT ANALYSE THE ORDER" or "FIALED" for a command
///   the server does not know.
///
/// The values (ids): peak-to-peak, frequency, RMS of whole periods
/// (CYCRms; RMS is unknown), period, maximum, minimum, average.
class DecoderOwonVDS : public DecoderScpi
{
  Q_OBJECT
public:
  DecoderOwonVDS(FrameFormat::DataFormat df);

  /// The software answers within a few ms.
  int pollInterval() const override { return 200; }

  /// Peak-to-peak first: the main value, there without a periodic signal too.
  enum Value { PeakToPeak = 0, Frequency, Rms, Period, Maximum, Minimum, Average };

protected:
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;
};
