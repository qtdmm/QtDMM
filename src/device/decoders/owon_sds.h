// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// The automatic measurements of an OWON SDS200 oscilloscope (SDS215S) over
/// its rear USB port in USBTMC mode (Utility → Configure → Device). Read
/// only: QtDMM asks `:MEASurement:CH<n>:<item>?`, one item at a time, and
/// sets nothing on the scope.
///
/// Tried on an SDS215S, firmware V2.2.0 (30.11.2026,
/// docs/protocols/spec/owon_sds.yaml):
/// - each answer is one line ending in `->` LF: the item's short name, a
///   colon and the value as the scope shows it ("Vpp : 1.120V",
///   "F : 2.148kHz", "+D : 51.1%"); "?" when the scope cannot measure it,
///   "OFF" when the channel is switched off.
/// - an answer takes about 250 ms, so the four values come once a second.
/// - `:MEASurement:ALL?` must never be sent: the scope announces 1237 bytes
///   of JSON, sends 52 and then answers nothing until it is plugged in again.
/// - SQUAresum (RMS in OWON's manual), RTIMe and RPHase get no answer at all;
///   CYCRms is the RMS of whole periods.
///
/// The values (ids): CH1 peak-to-peak, CH1 frequency, CH1 RMS, CH2
/// peak-to-peak. Each answer is a frame of its own and carries its value
/// only, the others keep theirs. Every 8th round the plan also asks the
/// generator's settings (shape, frequency, amplitude, offset, output); they
/// give no reading, OwonSdsGenerator reads them (MeterConnection::scpiAnswer).
class DecoderOwonSDS : public DecoderScpi
{
  Q_OBJECT
public:
  DecoderOwonSDS(FrameFormat::DataFormat df);

  /// The scope answers in about 250 ms.
  int pollInterval() const override { return 300; }

  /// CH1 peak-to-peak first: the main value, there without a periodic signal too.
  enum Value { Ch1PeakToPeak = 0, Ch1Frequency = 1, Ch1Rms = 2, Ch2PeakToPeak = 3 };

protected:
  /// An answer ends with "->".
  bool isFrame(QByteArrayView line) const override { return line.endsWith("->"); }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;
};
