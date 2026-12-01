// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/dmmdecoder.h"

/// Bench supplies whose every answer ends with a line "OK": Manson HCS-3xxx
/// (and its rebrands) and Motech LPS-30x. Read only for now: QtDMM asks for
/// the output, it sets nothing (docs/protocols/spec/manson_hcs.yaml,
/// motech_lps.yaml).
///
/// - **Manson** (9600 8N1, CR): `GETD` → `VVVVCCCCM` `OK`: the output's
///   voltage and current in 10 mV / 10 mA, M 0 CV, 1 CC.
/// - **Motech** (2400 8N1, DTR and RTS on, CR LF): `VOUT1`, `IOUT1`
///   (`VOUT2`, `IOUT2` on the LPS-304/305), `STATUS` → a number, then `OK`.
///   The reading comes with STATUS, as the Korad's.
///
/// Values U, I, P = U·I (ids 0 1 2), as DecoderKorad's; the two-channel
/// Motechs U1, I1, U2, I2 (ids 0 1 2 3, no P: four values at most). A frame ends with the OK line; an answer that is not
/// the reading (VOUT1 of the Motech) gives none and is no error
/// (lastWasQueuedAnswer(), the name MeterConnection asks for).
class DecoderOkSupply : public DmmDecoder
{
  Q_OBJECT
public:
  explicit DecoderOkSupply(FrameFormat::DataFormat df);

  enum Value { Voltage = 0, Current = 1, Power = 2 };

  size_t getPacketLength() override { return 0; }
  /// The line "OK" ends a frame.
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int pollInterval() const override { return m_type == FrameFormat::Manson ? 250 : 100; }

  void setModel(const QString &model) override
  {
    m_channels = m_type == FrameFormat::Motech ? motechChannels(model) : 1;
    m_step = 0;
  }
  /// The last frame answered a part of the round, not the reading.
  bool lastWasQueuedAnswer() const { return m_partial; }
  /// Output channels of a Motech @p model: 2 for the LPS-304/305, else 1.
  static int motechChannels(const QString &model);

private:
  std::optional<DmmResponse> reading() const;

  int m_channels = 1;           ///< output channels read
  mutable QByteArray m_asked;   ///< the question whose answer comes next
  mutable int m_step = 0;
  double m_values[4] = {};      ///< U1 I1 U2 I2
  bool m_partial = false;
};
