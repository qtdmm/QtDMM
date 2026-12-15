// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// Bench multimeters with the SCPI commands of the HP 34401A and its
/// successors: Agilent/Keysight 34401A, 34405A, 34410A, 34460A, 34465A,
/// Siglent SDM3055, and any other meter that answers the same two questions
/// (docs/protocols/spec/scpi_dmm.yaml). Over USB-TMC, LAN (VXI-11, HiSLIP,
/// socket) or RS-232. The function keys (keyRequest()) send `CONF:VOLT:DC`
/// and the like, with `CONF?` behind; QtDMM sets no range.
///
/// - `CONF?` → `"VOLT +1.000000E+01,+3.000000E-06"`, `"VOLT:AC ..."`,
///   `"CURR ..."`, `"RES ..."`, `"FRES ..."`, `"FREQ ..."`, `"PER ..."`,
///   `"CAP ..."`, `"CONT"`, `"DIOD"`, `"TEMP ..."` - the function
///   (Scpi::function()), every 10th round: the front panel can change it.
///   A control step: no reading, no error.
/// - `READ?` → `+1.23456789E+00` in base units, `±9.9E37` for overload.
///   It triggers a measurement and waits for it (the 34401A takes about a
///   second for AC); libsigrok asks the same.
///
/// The answers tell what they are, also one that comes late for the next
/// question. A frame is the value line (isFrame()), as for the U12xx. Not read: the second display, math, statistics. Models from
/// libsigrok scpi-dmm (GPL-3.0-or-later); no device tried here, hence the "*".
class DecoderScpiDmm : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderScpiDmm(FrameFormat::DataFormat df);
  int pollInterval() const override { return 500; }
  void setModel(const QString &model) override { m_slow = model.contains(QLatin1String("34401A")); }
  QByteArray keyRequest(const QString &key) const override { return functionCommand(key); }
  /// Every function but what the model has not: the 34401A no capacitance
  /// and no temperature.
  bool hasKey(const QString &key, const QString &model) const override;

protected:
  /// A frame ends with READ?'s NR3 number; the CONF? answer before it
  /// stays in the buffer and comes with it.
  bool isFrame(QByteArrayView line) const override { return Scpi::isNr3(line); }
  /// A question of the terminal or CONF? behind a key: any line answers it.
  bool isQueuedAnswer(QByteArrayView line) const override { Q_UNUSED(line); return true; }
  bool asksErrors() const override { return true; }
  QByteArray keyReadBack() const override { return QByteArrayLiteral("CONF?"); }
  /// The 34401A over RS-232 needs half a second after a command (TestController).
  int keySettleMs(const QString &key) const override { Q_UNUSED(key); return m_slow ? 500 : 0; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  bool           m_slow = false;   ///< keySettleMs()
  Scpi::Function m_function;   ///< CONF?'s last answer; not valid: unknown
};
