// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QList>
#include <QString>

#include <optional>

/// Modbus framing without I/O: requests as PDUs (function code and data),
/// wrapped for RTU (unit address in front, CRC-16 behind) or TCP (MBAP
/// header in front), and the answers taken apart again. A decoder of a
/// Modbus device builds its poll and commands with these and checks its
/// frames with them (Modbus Application Protocol V1.1b3, Modbus over Serial
/// Line V1.02).
namespace Modbus
{
enum Function : quint8
{
  ReadCoils = 0x01,
  ReadDiscreteInputs = 0x02,
  ReadHoldingRegisters = 0x03,
  ReadInputRegisters = 0x04,
  WriteSingleCoil = 0x05,
  WriteSingleRegister = 0x06,
  WriteMultipleCoils = 0x0F,
  WriteMultipleRegisters = 0x10,
};

/// The exception codes of an error answer (function code | 0x80).
enum Exception : quint8
{
  NoException = 0,
  IllegalFunction = 0x01,
  IllegalDataAddress = 0x02,
  IllegalDataValue = 0x03,
  ServerDeviceFailure = 0x04,
  Acknowledge = 0x05,
  ServerDeviceBusy = 0x06,
  GatewayPathUnavailable = 0x0A,
  GatewayTargetFailed = 0x0B,
};

/// The most registers one read may ask for, and bits.
constexpr int kMaxReadRegisters = 125;
constexpr int kMaxReadBits = 2000;

/// CRC-16 of RTU (polynomial 0xA001 reflected, start 0xFFFF); sent low byte first.
quint16 crc16(QByteArrayView data);

/// @name Requests (PDUs)
/// @{
/// FC 01-04: @p count coils, inputs or registers from @p first.
QByteArray readRequest(Function function, quint16 first, quint16 count);
QByteArray writeCoil(quint16 address, bool on);
QByteArray writeRegister(quint16 address, quint16 value);
QByteArray writeCoils(quint16 first, const QList<bool> &values);
QByteArray writeRegisters(quint16 first, const QList<quint16> &values);
/// @}

/// @name Framing
/// @{
/// @p pdu for unit @p unit with the CRC behind.
QByteArray rtuFrame(quint8 unit, QByteArrayView pdu);
/// @p pdu behind the MBAP header (transaction, protocol 0, length, unit).
QByteArray tcpFrame(quint16 transaction, quint8 unit, QByteArrayView pdu);
/// The length of the RTU answer to @p requestPdu when it succeeds; 0 when
/// it cannot be told. An error answer is always kRtuExceptionLength long.
int rtuResponseLength(QByteArrayView requestPdu);
constexpr int kRtuExceptionLength = 5;
/// @}

/// An answer taken apart.
struct Response
{
  quint8 unit = 0;
  quint8 function = 0;                   ///< without the error bit
  Exception exception = NoException;     ///< set for an error answer
  quint16 transaction = 0;               ///< TCP only
  QByteArray data;                       ///< the PDU after the function code
  bool ok() const { return exception == NoException; }
};

/// A whole RTU frame; nullopt when it is too short or the CRC is wrong.
std::optional<Response> parseRtu(QByteArrayView frame);
/// A whole TCP frame (MBAP header and PDU); nullopt when the header does not fit.
std::optional<Response> parseTcp(QByteArrayView frame);

/// The registers of a successful FC 03/04 answer (big endian on the wire);
/// empty when the byte count does not match.
QList<quint16> registers(const Response &response);
/// The first @p count bits of a successful FC 01/02 answer, LSB first.
QList<bool> bits(const Response &response, int count);

/// The exception's name as the standard calls it ("Illegal data address"),
/// for the error a decoder shows; a code beyond them as "exception 0x0c".
QString exceptionText(quint8 code);
}
