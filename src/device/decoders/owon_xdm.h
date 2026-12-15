// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// OWON XDM1041/1241/2041 bench multimeters: SCPI over their USB serial
/// port at 115200 (libsigrok scpi-dmm, HKJ's TestController). Read only:
/// no SYST:REM, the keys stay usable (docs/protocols/spec/owon_xdm.yaml).
///
/// - `FUNC?` → `"VOLT"`, `"VOLT AC"`, `"CURR"`, `"CURR AC"`, `"RES"`,
///   `"FRES"`, `"CONT"`, `"DIOD"`, `"CAP"`, `"FREQ"`, `"PER"`, `"TEMP"`
///   (quoted or not), every 4th round: the key turns it. A control step:
///   no reading, no error.
/// - `MEAS1?` → `+1.23456E+00`, the main display in base units; 1E+9 and
///   more is the overload ("OL"), as libsigrok reads it.
class DecoderOwonXDM : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderOwonXDM(FrameFormat::DataFormat df);
  int pollInterval() const override { return 200; }
  /// The function keys: `CONF:VOLT:DC` and the like, `FUNC?` behind. By
  /// TestController, firmware 3.3.1 answers CONT to FUNC? in the diode test
  /// and DIOD in continuity: there the other key lights.
  QByteArray keyRequest(const QString &key) const override;

protected:
  QByteArray keyReadBack() const override { return QByteArrayLiteral("FUNC?"); }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  Scpi::Function m_function;   ///< FUNC?'s last answer; not valid: unknown
};
