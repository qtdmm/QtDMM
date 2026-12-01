// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// GW Instek bench supplies with a line protocol of their own (not SCPI,
/// but one answer per question, as DecoderScpi pairs them). Read only for
/// now (docs/protocols/spec/gwinstek_gpd.yaml, gwinstek_psp.yaml).
///
/// - **GPD-2303S/3303S** (9600 8N1, LF): `VOUT{ch}?` → `12.000V`,
///   `IOUT{ch}?` → `0.500A`, for channels 1 and 2. Values U1, I1, U2, I2
///   (ids 0 1 2 3); the reading comes with IOUT2?. The GPD-3303S's third,
///   fixed output is not measured.
/// - **PSP-405/603/2010** (2400 8N1, CR LF): `L` → one line of 37
///   characters `V12.34A1.234W015.2U40I5.00...`: voltage, current, power,
///   the limits, then status flags (character 31 output on, 32 OTP).
///   Values U, I, P (ids 0 1 2); with the output off U is 0 (the line shows
///   the setpoint then), as libsigrok shows it.
class DecoderGwInstek : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderGwInstek(FrameFormat::DataFormat df);
  int pollInterval() const override { return m_type == FrameFormat::GwInstekPSP ? 250 : 100; }

protected:
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  static QList<Step> stepsFor(FrameFormat::DataFormat df);
  std::optional<DmmResponse> decodePsp(const QString &line);

  double m_values[4] = {};   ///< GPD: U1 I1 U2 I2 (P1 P2 computed from them)
};
