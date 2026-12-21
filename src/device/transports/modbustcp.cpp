// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/transports/modbustcp.h"

#include "device/modbus/modbus.h"

namespace
{
constexpr int kHeader = 6;          ///< transaction, protocol, length
constexpr int kMaxFrame = 6 + 254;  ///< header and the largest unit + PDU
}

QByteArray ModbusTcpDevice::encode(QByteArrayView data)
{
  // a whole RTU frame with a right CRC: unit and PDU go on, the CRC stays
  if (data.size() < 4)
    return QByteArray();
  const QByteArrayView body = data.first(data.size() - 2);
  const quint16 crc = Modbus::crc16(body);
  if (quint8(data[data.size() - 2]) != (crc & 0xFF) || quint8(data[data.size() - 1]) != (crc >> 8))
    return QByteArray();
  return Modbus::tcpFrame(++m_transaction, quint8(body[0]), body.sliced(1));
}

void ModbusTcpDevice::received(const QByteArray &raw)
{
  m_pending.append(raw);
  while (m_pending.size() >= kHeader)
  {
    const int length = quint8(m_pending[4]) << 8 | quint8(m_pending[5]);   // unit and PDU
    const int transaction = quint8(m_pending[0]) << 8 | quint8(m_pending[1]);
    const bool modbus = m_pending[2] == 0 && m_pending[3] == 0;
    if (!modbus || length < 2 || kHeader + length > kMaxFrame)
    {
      m_pending.clear();   // not Modbus TCP: nothing to resynchronise on
      return;
    }
    if (m_pending.size() < kHeader + length)
      return;   // the rest comes with the next read
    const QByteArray unitAndPdu = m_pending.mid(kHeader, length);
    m_pending.remove(0, kHeader + length);
    if (transaction != m_transaction)
      continue;   // late, to a request before the last one
    QByteArray rtu = unitAndPdu;
    const quint16 crc = Modbus::crc16(rtu);
    rtu.append(char(crc & 0xFF)).append(char(crc >> 8));
    if (!deliver(rtu))
      return;
  }
}
