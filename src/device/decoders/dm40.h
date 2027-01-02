// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// Alientek DM40A, DM40B and DM40C with the free firmware opendm40: SCPI over
/// USB-TMC (docs/protocols/spec/opendm40.yaml). The maker's own firmware has
/// no SCPI link.
///
/// One message asks for a whole reading, so function, unit and value belong
/// together also when somebody turns the meter to another function meanwhile:
///
/// - `CONF?` → `"VOLT:AC +6.000000E-01,+1.000000E-05"` the function, its range
///   and the last digit shown
/// - `UNIT:TEMP?` → `C` or `F`
/// - `VOLT:RANG:AUTO?` and those of current, resistance, capacitance and
///   frequency → `1` autorange, `0` fixed
/// - `CALC:AVER:STAT?` not used yet
/// - `READ?` → `+3.969550E-01` in base units, `9.9E37` overload, `9.91E37` no
///   value
/// - `POW:VOLT:RANG?`, `POW:CURR:RANG?` → `AUTO,+6.000000E+02` the power
///   meter's ranges
/// - `VOLT:COUP?`, `CURR:COUP?` → `AUTO,DC` which part the AUTO coupling shows
/// - `LOG:STAT?` → `1` while the meter's data logger runs: `READ?` then says
///   overload whatever it measures
///
/// `*CLS` before it after a reading without a value: that leaves an entry in
/// the meter's error queue each time, which the terminal's `SYST:ERR?` would get.
///
/// The first reading after a function change takes up to 3.9 s with the AUTO
/// coupling (portWaitMs()), 8 s for high resistances (settleMs()): the meter
/// goes on settling when the question is given up and asked again.
class DecoderDM40 : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderDM40(FrameFormat::DataFormat df);
  int pollInterval() const override { return 200; }
  int portWaitMs() const override { return kPortWaitMs; }
  int settleMs() const override { return 8000; }
  int answerWaitMs() const override;
  QByteArray pollRequest() const override;
  QByteArray keyRequest(const QString &key) const override;

protected:
  QByteArray keyReadBack() const override { return QByteArrayLiteral("CONF?"); }
  bool asksErrors() const override { return true; }
  bool emptyIsNoAnswer() const override { return true; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  static constexpr int kPortWaitMs = 4500;   ///< the AUTO coupling: 3.9 s by the manual, 3.4 s measured
  bool m_noValue = false;                    ///< the last reading had none
};
