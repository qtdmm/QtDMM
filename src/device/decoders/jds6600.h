// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// Juntek JDS6600 (and its rebrands, Joy-IT JDS6600) two-channel DDS
/// function generator: a text protocol of its own over a USB serial chip
/// at 115200 8N1, one answer per question (libsigrok juntek-jds6600,
/// docs/protocols/spec/juntek_jds6600.yaml). Jds6600Generator sets it.
///
/// - `:r23=0.` / `:r24=0.` → `:r23=100000,0.`: the frequency of channel 1/2
///   in centi-hertz and a scale index (0-2 Hz, 3 mHz, 4 µHz).
/// - `:r25=0.` / `:r26=0.` → `:r25=5000.`: the amplitude in mV.
///
/// The other registers (Register) are asked now and then for the front
/// panel. A setting ":w23=100000,0." is answered with ":ok", which says
/// nothing more: it is no frame of its own, the answer behind it is.
///
/// Answers name their register, so they read without the question. Values
/// as DecoderRigolDG's: CH1 frequency, CH1 amplitude, CH2 frequency, CH2
/// amplitude (ids 0 1 2 3).
class DecoderJDS6600 : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderJDS6600(FrameFormat::DataFormat df);
  int pollInterval() const override { return 100; }

  enum Value { Ch1Frequency = 0, Ch1Amplitude = 1, Ch2Frequency = 2, Ch2Amplitude = 3 };

  /// The registers QtDMM uses; those per channel are channel 1's, channel
  /// 2 has the next one.
  enum Register { Model = 0, Outputs = 20, Waveform = 21, Frequency = 23, Amplitude = 25, Offset = 27, Duty = 29 };
  struct Answer
  {
    int           reg = 0;
    QList<double> values;
  };
  /// ":r20=1,0." -> 20, 1 0; nothing for another line.
  static std::optional<Answer> answer(const QString &line);
  /// The frequency in Hz of a Frequency answer; NaN: none.
  static double hertz(const Answer &a);
  static QByteArray question(int reg);

protected:
  bool isFrame(QByteArrayView line) const override { return !line.startsWith(":ok"); }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;
};
