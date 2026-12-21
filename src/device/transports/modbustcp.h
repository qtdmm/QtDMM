// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/transports/rfc2217serial.h"

/// A Modbus device behind a Modbus TCP gateway (or one that speaks Modbus
/// TCP itself), port entry "MODBUSTCP host:502". The decoder writes and
/// reads RTU frames as on a serial port; this device turns each into a
/// Modbus TCP frame (MBAP header, no CRC) and each answer back into an RTU
/// frame with its CRC. The socket's coming and going is RFC2217SerialDevice's;
/// there is no telnet in between.
class ModbusTcpDevice : public RFC2217SerialDevice
{
  Q_OBJECT
public:
  static constexpr quint16 kDefaultPort = 502;

  ModbusTcpDevice(const DmmDecoder::DMMInfo &info, const QString &device, QObject *parent = nullptr)
    : RFC2217SerialDevice(info, device, parent)
  {
  }

protected:
  void negotiate() override {}
  /// An RTU frame (unit, PDU, CRC) as a TCP frame; empty for anything else.
  QByteArray encode(QByteArrayView data) override;
  /// TCP frames, also split over reads, as RTU frames into the buffer; only
  /// the answer to the last request: an RTU frame does not tell which it answers.
  void received(const QByteArray &raw) override;

private:
  quint16 m_transaction = 0;
  QByteArray m_pending;   ///< the start of a TCP frame still coming
};
