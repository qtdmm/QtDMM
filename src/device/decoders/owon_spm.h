// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// The OWON SPM series (SPM3051, SPM6053, SPM3103, SPM6103): a one-channel
/// power supply with a 4½-digit multimeter in one box, over its USB port (a
/// CDC serial port, SCPI). Read only: QtDMM asks, it never sets anything and
/// sends no SYST:REM, so the keys on the device stay usable.
///
/// The supply and multimeter questions, plus periodic setpoint read-backs,
/// are serialized one at a time (OWON's SPM programming manual):
///
/// - `MEAS:ALL:INFO?` → `2.000 5.000 10.000 NR1 NR2 NR3 NR4`: the output's
///   voltage, current and power, then over-voltage, over-current and
///   over-temperature (1|ON a fault, 0|OFF none) and the mode (0 standby,
///   1 CV, 2 CC, 3 failure). Values 1 to 3 of the device (ids 0, 1, 2:
///   U in V, I in A, P in W); a protection or a failure is the reading's
///   error ("OVP", "OCP", "OTP", "Failure"). CV/CC are not shown yet (the
///   power supply's front panel will).
/// - `CONF:ALL?` → `VOLT:DC,+0.0011V,AUTO,2V`: the multimeter's function
///   (VOLT:DC/AC, CURR:DC/AC, RES, CAP, DIOD, CONT), its value as shown with
///   the unit, AUTO or Manual and the range. Value 4 of the device (id 3).
///
/// Each answer is a frame of its own and carries its values only, the
/// other ones keep theirs (as AirCO2ntrol's frames do).
///
/// Not known before the device is tried (docs/protocols/spec/owon_spm.yaml):
/// whether answers end with LF or CR LF (both taken), what an overload
/// looks like in CONF:ALL? (a value with "OL" is taken as one), how fast it
/// answers.
///
/// Frames, the plan of the two questions and which answer is which come
/// from DecoderScpi; the answers tell themselves what they are.
class DecoderOwonSPM : public DecoderScpi
{
  Q_OBJECT
public:
  DecoderOwonSPM(FrameFormat::DataFormat df);

  /// One answer per tick. Live measurements, output status and the slower
  /// setpoint read-backs share DecoderScpi's serialized poll queue.
  int pollInterval() const override { return 250; }

  /// The ids of the device's values.
  enum Value { Voltage = 0, Current = 1, Power = 2, Multimeter = 3 };
  /// Extract a complete PSU measurement triplet; DMM-only replies do not
  /// contain these values and must not clear the PSU display.
  static bool supplyValues(const DmmResponse &response, double &voltage, double &current, double &power);

Q_SIGNALS:
  /// The supply's live output and regulation mode from MEAS:ALL:INFO?.
  void powerStatus(bool output, int mode);

protected:
  /// One of the two answers; another line (an echo, an error) comes with the next.
  bool isFrame(QByteArrayView line) const override;
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  /// What is asked: the SPM also its multimeter (CONF:ALL?), the SPE not.
  static QList<Step> stepsFor(FrameFormat::DataFormat df);
  std::optional<DmmResponse> decodeSupply(const QStringList &fields);
  std::optional<DmmResponse> decodeMultimeter(const QStringList &fields);

  std::optional<double> m_p4Voltage;   ///< P4000: MEAS:VOLT?'s answer until MEAS:CURR?'s
};
