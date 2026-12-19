// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQueue>

#include "device/dmmdecoder.h"

/// RDTech (RuiDeng) DPS/DPH and RD60xx programmable step-down supplies:
/// Modbus RTU over a USB serial chip (or the WiFi/Bluetooth module's serial
/// side), slave address 1 (libsigrok rdtech-dps,
/// docs/protocols/spec/rdtech_dps.yaml).
///
/// - **DPS/DPH** (9600 8N1): holding registers 0x00-0x09 in one request
///   (`01 03 00 00 00 0A` CRC): USET, ISET, UOUT, IOUT, POWER, UIN, LOCK,
///   PROTECT, CV_CC, ENABLE.
/// - **RD60xx** (115200 8N1): registers 8-18 (`01 03 00 08 00 0B` CRC):
///   USET, ISET, UOUT, IOUT, energy, POWER, UIN, -, PROTECT, CV_CC, ENABLE.
///
/// The answer is `01 03 <bytes> <registers big endian> <CRC low high>`, a
/// fixed length per family. The voltage has 2 decimals (RD6006P 3), the
/// current 2 to 4 by model (ranges()). Values U, I, P = U·I, input voltage
/// (ids 0 1 2 3); a tripped protection is the reading's error.
///
/// Setting (RdtechPowerSupply): queueWrite() writes the voltage, the current
/// limit or the output register (FC 06) before the next poll; the supply
/// confirms it from the registers read back, supplyState() after each read.
/// The answers differ in length (the read, a write's echo, an error answer),
/// so frames are cut by the pause after them (frameGapMs()).
class DecoderRDTech : public DmmDecoder
{
  Q_OBJECT
public:
  explicit DecoderRDTech(FrameFormat::DataFormat df);

  enum Value { Voltage = 0, Current = 1, Power = 2, InputVoltage = 3 };
  /// What queueWrite() sets.
  enum class Setting { Voltage, Current, Output };
  Q_ENUM(Setting)

  size_t getPacketLength() override;
  int frameGapMs() const override { return 20; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int pollInterval() const override { return 250; }
  void setModel(const QString &model) override;

  /// Decimals of voltage and current of @p model (DMMInfo::model).
  static void decimals(const QString &model, int &voltage, int &current);
  /// The largest voltage and current @p model sets (libsigrok's ranges).
  static void ranges(const QString &model, double &voltageMax, double &currentMax);

  /// Writes @p value (V, A; for Output 0 or 1) before the next poll.
  void queueWrite(Setting setting, double value);
  /// The output off at once, also while an answer is awaited; @p dropWrites:
  /// the writes still queued go.
  void queueOff(bool dropWrites);
  QByteArray urgentRequest() const override;
  void connectionClosed() override;
  /// The Modbus request that writes @p value to @p setting (the RTU frame).
  QByteArray writeFrame(Setting setting, double value) const;

Q_SIGNALS:
  /// After each read: the setpoints, the output and the regulation (1 CV, 2 CC).
  void supplyState(double voltage, double current, bool output, int mode);
  /// The supply refused the write of @p setting (an error answer).
  void writeRefused(DecoderRDTech::Setting setting, const QString &why);

private:
  int registers() const { return m_type == FrameFormat::RDTechRD ? 11 : 10; }
  /// The read of the family's registers, as a Modbus PDU.
  QByteArray pollPdu() const;

  /// The register of @p setting in the family's numbering.
  quint16 registerOf(Setting setting) const;

  int m_voltageDecimals = 2;
  int m_currentDecimals = 3;
  mutable QMutex m_mutex;
  mutable QQueue<QPair<Setting, QByteArray>> m_writes;   ///< (what, RTU frame)
  mutable QByteArray m_urgent;                           ///< queueOff()'s frame not sent yet
  mutable std::optional<Setting> m_written;              ///< whose echo comes next
};
