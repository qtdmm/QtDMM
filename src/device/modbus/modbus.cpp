// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/modbus/modbus.h"

namespace
{
void appendWord(QByteArray &a, quint16 v)
{
  a.append(char(v >> 8)).append(char(v & 0xFF));
}

quint16 word(QByteArrayView a, qsizetype at)
{
  return quint16(quint8(a[at]) << 8 | quint8(a[at + 1]));
}

bool isRead(quint8 function)
{
  return function >= Modbus::ReadCoils && function <= Modbus::ReadInputRegisters;
}
}

quint16 Modbus::crc16(QByteArrayView data)
{
  quint16 crc = 0xFFFF;
  for (const char c : data)
  {
    crc ^= quint8(c);
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc & 1) ? quint16((crc >> 1) ^ 0xA001) : quint16(crc >> 1);
  }
  return crc;
}

QByteArray Modbus::readRequest(Function function, quint16 first, quint16 count)
{
  QByteArray pdu(1, char(function));
  appendWord(pdu, first);
  appendWord(pdu, count);
  return pdu;
}

QByteArray Modbus::writeCoil(quint16 address, bool on)
{
  QByteArray pdu(1, char(WriteSingleCoil));
  appendWord(pdu, address);
  appendWord(pdu, on ? 0xFF00 : 0x0000);
  return pdu;
}

QByteArray Modbus::writeRegister(quint16 address, quint16 value)
{
  QByteArray pdu(1, char(WriteSingleRegister));
  appendWord(pdu, address);
  appendWord(pdu, value);
  return pdu;
}

QByteArray Modbus::writeCoils(quint16 first, const QList<bool> &values)
{
  QByteArray pdu(1, char(WriteMultipleCoils));
  appendWord(pdu, first);
  appendWord(pdu, quint16(values.size()));
  QByteArray packed((values.size() + 7) / 8, '\0');
  for (qsizetype i = 0; i < values.size(); ++i)
    if (values[i])
      packed[i / 8] = char(quint8(packed[i / 8]) | (1 << (i % 8)));
  pdu.append(char(packed.size())).append(packed);
  return pdu;
}

QByteArray Modbus::writeRegisters(quint16 first, const QList<quint16> &values)
{
  QByteArray pdu(1, char(WriteMultipleRegisters));
  appendWord(pdu, first);
  appendWord(pdu, quint16(values.size()));
  pdu.append(char(2 * values.size()));
  for (const quint16 v : values)
    appendWord(pdu, v);
  return pdu;
}

QByteArray Modbus::rtuFrame(quint8 unit, QByteArrayView pdu)
{
  QByteArray frame(1, char(unit));
  frame.append(pdu);
  const quint16 crc = crc16(frame);
  frame.append(char(crc & 0xFF)).append(char(crc >> 8));   // CRC low byte first
  return frame;
}

QByteArray Modbus::tcpFrame(quint16 transaction, quint8 unit, QByteArrayView pdu)
{
  QByteArray frame;
  appendWord(frame, transaction);
  appendWord(frame, 0);   // protocol: Modbus
  appendWord(frame, quint16(pdu.size() + 1));
  frame.append(char(unit)).append(pdu);
  return frame;
}

int Modbus::rtuResponseLength(QByteArrayView requestPdu)
{
  if (requestPdu.size() < 5)
    return 0;
  const quint8 function = quint8(requestPdu[0]);
  const int count = word(requestPdu, 3);
  switch (function)
  {
    case ReadCoils:
    case ReadDiscreteInputs:
      return 3 + (count + 7) / 8 + 2;   // unit, function, byte count, bits, CRC
    case ReadHoldingRegisters:
    case ReadInputRegisters:
      return 3 + 2 * count + 2;
    case WriteSingleCoil:
    case WriteSingleRegister:
    case WriteMultipleCoils:
    case WriteMultipleRegisters:
      return 1 + 5 + 2;   // the echo: function, address, value or count
    default:
      return 0;
  }
}

namespace
{
// the PDU after the unit: function (with the error bit) and its data
std::optional<Modbus::Response> parsePdu(quint8 unit, QByteArrayView pdu)
{
  if (pdu.isEmpty())
    return std::nullopt;
  Modbus::Response r;
  r.unit = unit;
  const quint8 function = quint8(pdu[0]);
  r.function = function & 0x7F;
  if (function & 0x80)
  {
    if (pdu.size() < 2)
      return std::nullopt;
    r.exception = Modbus::Exception(quint8(pdu[1]));
    return r;
  }
  r.data = pdu.sliced(1).toByteArray();
  return r;
}
}

std::optional<Modbus::Response> Modbus::parseRtu(QByteArrayView frame)
{
  if (frame.size() < 4)
    return std::nullopt;
  const QByteArrayView body = frame.first(frame.size() - 2);
  const quint16 crc = crc16(body);
  if (quint8(frame[frame.size() - 2]) != (crc & 0xFF) || quint8(frame[frame.size() - 1]) != (crc >> 8))
    return std::nullopt;
  return parsePdu(quint8(frame[0]), body.sliced(1));
}

std::optional<Modbus::Response> Modbus::parseTcp(QByteArrayView frame)
{
  if (frame.size() < 8 || word(frame, 2) != 0)
    return std::nullopt;
  const int length = word(frame, 4);   // unit and PDU
  if (length < 2 || frame.size() != 6 + length)
    return std::nullopt;
  auto r = parsePdu(quint8(frame[6]), frame.sliced(7));
  if (r)
    r->transaction = word(frame, 0);
  return r;
}

QList<quint16> Modbus::registers(const Response &response)
{
  QList<quint16> out;
  if (!response.ok() || (response.function != ReadHoldingRegisters && response.function != ReadInputRegisters)
      || response.data.isEmpty())
    return out;
  const int bytes = quint8(response.data[0]);
  if (bytes % 2 || response.data.size() != 1 + bytes)
    return out;
  for (int i = 0; i < bytes / 2; ++i)
    out << word(response.data, 1 + 2 * i);
  return out;
}

QList<bool> Modbus::bits(const Response &response, int count)
{
  QList<bool> out;
  if (!response.ok() || !isRead(response.function) || response.function > ReadDiscreteInputs
      || response.data.isEmpty())
    return out;
  const int bytes = quint8(response.data[0]);
  if (response.data.size() != 1 + bytes || count > 8 * bytes)
    return out;
  for (int i = 0; i < count; ++i)
    out << bool(quint8(response.data[1 + i / 8]) & (1 << (i % 8)));
  return out;
}

QString Modbus::exceptionText(quint8 code)
{
  // the standard's names: technical terms, as a device's manual has them
  switch (code)
  {
    case IllegalFunction: return QStringLiteral("Illegal function");
    case IllegalDataAddress: return QStringLiteral("Illegal data address");
    case IllegalDataValue: return QStringLiteral("Illegal data value");
    case ServerDeviceFailure: return QStringLiteral("Server device failure");
    case Acknowledge: return QStringLiteral("Acknowledge");
    case ServerDeviceBusy: return QStringLiteral("Server device busy");
    case GatewayPathUnavailable: return QStringLiteral("Gateway path unavailable");
    case GatewayTargetFailed: return QStringLiteral("Gateway target device failed to respond");
    default: return QStringLiteral("exception 0x%1").arg(code, 2, 16, QLatin1Char('0'));
  }
}
