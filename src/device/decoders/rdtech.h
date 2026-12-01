// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/dmmdecoder.h"

/// RDTech (RuiDeng) DPS/DPH and RD60xx programmable step-down supplies:
/// Modbus RTU over a USB serial chip (or the WiFi/Bluetooth module's serial
/// side), slave address 1 (libsigrok rdtech-dps,
/// docs/protocols/spec/rdtech_dps.yaml). Read only for now.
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
class DecoderRDTech : public DmmDecoder
{
  Q_OBJECT
public:
  explicit DecoderRDTech(FrameFormat::DataFormat df);

  enum Value { Voltage = 0, Current = 1, Power = 2, InputVoltage = 3 };

  size_t getPacketLength() override;
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int pollInterval() const override { return 250; }
  void setModel(const QString &model) override;

  /// Modbus CRC-16 (polynomial 0xA001, start 0xFFFF) of @p data.
  static quint16 crc16(QByteArrayView data);
  /// Decimals of voltage and current of @p model (DMMInfo::model).
  static void decimals(const QString &model, int &voltage, int &current);

private:
  int registers() const { return m_type == FrameFormat::RDTechRD ? 11 : 10; }

  int m_voltageDecimals = 2;
  int m_currentDecimals = 3;
};
