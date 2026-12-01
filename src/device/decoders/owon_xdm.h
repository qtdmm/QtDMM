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

protected:
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  struct Function
  {
    const char *name;     ///< FUNC?'s answer
    const char *unit;
    const char *special;
  };
  static const Function *function(const QString &answer);

  const Function *m_function = nullptr;
};
