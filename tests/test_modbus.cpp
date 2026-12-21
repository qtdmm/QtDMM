// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// Modbus framing against the examples of the Modbus Application Protocol
// specification V1.1b3 (unit 0x11) and the RDTech poll.
#include <QCoreApplication>
#include <QElapsedTimer>
#include <functional>
#include <QTcpServer>
#include <QTcpSocket>

#include "device/modbus/modbus.h"
#include "device/transports/modbustcp.h"
#include "testutil.h"

namespace
{
QByteArray hex(const char *text)
{
  return QByteArray::fromHex(QByteArray(text).replace(' ', ""));
}
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  using namespace Modbus;

  // --- requests, RTU ---
  check(rtuFrame(0x11, readRequest(ReadHoldingRegisters, 0x006B, 3)) == hex("11 03 00 6B 00 03 76 87"),
        "FC 03 read holding registers");
  check(rtuFrame(0x11, readRequest(ReadCoils, 0x0013, 0x25)) == hex("11 01 00 13 00 25 0E 84"), "FC 01 read coils");
  check(rtuFrame(0x11, writeCoil(0x00AC, true)) == hex("11 05 00 AC FF 00 4E 8B"), "FC 05 write coil on");
  check(rtuFrame(0x11, writeRegister(0x0001, 0x0003)) == hex("11 06 00 01 00 03 9A 9B"), "FC 06 write register");
  check(rtuFrame(0x11, writeRegisters(0x0001, { 0x000A, 0x0102 })) == hex("11 10 00 01 00 02 04 00 0A 01 02 C6 F0"),
        "FC 16 write registers");
  check(rtuFrame(0x11, writeCoils(0x0013, { true, false, true, true, false, false, true, true, true, false }))
          == hex("11 0F 00 13 00 0A 02 CD 01 BF 0B"),
        "FC 15 write coils, LSB first");
  check(rtuFrame(0x01, readRequest(ReadHoldingRegisters, 0, 10)) == hex("01 03 00 00 00 0A C5 CD"),
        "the RDTech DPS poll");

  // --- answer lengths ---
  check(rtuResponseLength(readRequest(ReadHoldingRegisters, 0x006B, 3)) == 11, "length of an FC 03 answer");
  check(rtuResponseLength(readRequest(ReadCoils, 0x0013, 0x25)) == 10, "length of an FC 01 answer: 37 bits in 5 bytes");
  check(rtuResponseLength(writeRegister(1, 3)) == 8, "length of a write's echo");
  check(rtuResponseLength(QByteArray(1, char(0x2B))) == 0, "an unknown request: length unknown");

  // --- answers, RTU ---
  {
    const auto r = parseRtu(hex("11 03 06 AE 41 56 52 43 40 49 AD"));
    check(r && r->ok() && r->unit == 0x11 && r->function == ReadHoldingRegisters, "FC 03 answer parsed");
    check(r && registers(*r) == QList<quint16>({ 0xAE41, 0x5652, 0x4340 }), "FC 03 answer: three registers");
  }
  {
    const auto r = parseRtu(hex("11 01 05 CD 6B B2 0E 1B 45 E6"));
    const QList<bool> b = r ? bits(*r, 0x25) : QList<bool>();
    check(b.size() == 37 && b[0] && !b[1] && b[2] && b[3] && b[36], "FC 01 answer: 37 bits, LSB first");
    check(r && bits(*r, 41).isEmpty(), "more bits than the answer holds: none");
  }
  {
    const auto r = parseRtu(hex("0A 81 02 B0 53"));
    check(r && !r->ok() && r->function == ReadCoils && r->exception == IllegalDataAddress, "an error answer");
    check(r && registers(*r).isEmpty(), "an error answer has no registers");
  }
  check(!parseRtu(hex("11 03 06 AE 41 56 52 43 40 49 AE")), "a wrong CRC is no answer");
  check(!parseRtu(hex("11 03 76")), "too short is no answer");
  {
    const auto r = parseRtu(hex("11 03 05 AE 41 56 52 43 FE 2A"));
    check(!r || registers(*r).isEmpty(), "an odd byte count gives no registers");
  }

  // --- TCP ---
  check(tcpFrame(1, 0x11, readRequest(ReadHoldingRegisters, 0x006B, 3)) == hex("00 01 00 00 00 06 11 03 00 6B 00 03"),
        "TCP: MBAP header in front");
  {
    const auto r = parseTcp(hex("00 01 00 00 00 09 11 03 06 AE 41 56 52 43 40"));
    check(r && r->transaction == 1 && r->unit == 0x11 && registers(*r).size() == 3, "TCP answer parsed");
  }
  check(!parseTcp(hex("00 01 00 01 00 03 11 03 00")), "TCP: another protocol id is refused");
  check(!parseTcp(hex("00 01 00 00 00 09 11 03 06")), "TCP: a length beyond the frame is refused");

  check(exceptionText(IllegalDataAddress) == "Illegal data address", "exception names");
  check(exceptionText(0x0C) == "exception 0x0c", "an unknown exception by its code");
  // --- the Modbus TCP transport against a gateway on loopback ---
  {
    QTcpServer gateway;
    check(gateway.listen(QHostAddress::LocalHost), "gateway: listening");
    ModbusTcpDevice device(DmmDecoder::DMMInfo(), QStringLiteral("127.0.0.1:%1").arg(gateway.serverPort()));
    check(device.open(QIODevice::ReadWrite), "transport: open");
    auto waitFor = [&](const std::function<bool()> &done)
    {
      QElapsedTimer t;
      t.start();
      while (!done() && t.elapsed() < 3000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
      return done();
    };
    check(waitFor([&] { return gateway.hasPendingConnections(); }), "transport: connects");
    QTcpSocket *peer = gateway.nextPendingConnection();
    check(waitFor([&] { return device.isOpen(); }), "transport: connected");
    // the decoder's RTU poll goes out as a TCP frame, the CRC left behind
    device.write(rtuFrame(0x01, readRequest(ReadHoldingRegisters, 0, 10)));
    QByteArray got;
    check(waitFor([&] { got += peer->readAll(); return got.size() >= 12; })
            && got == hex("00 01 00 00 00 06 01 03 00 00 00 0A"),
          "transport: RTU poll out as MBAP frame: " + got.toHex(' '));
    // a wrong CRC is not sent on
    device.write(hex("01 03 00 00 00 0A C5 CE"));
    // the answer in two pieces comes back as one RTU frame with its CRC
    const QByteArray answer = hex("00 01 00 00 00 07 01 03 04 04 B0 01 F4");
    peer->write(answer.first(5));
    peer->flush();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    peer->write(answer.sliced(5));
    QByteArray rtu;
    check(waitFor([&] { rtu += device.readAll(); return rtu.size() >= 9; }), "transport: an answer arrives");
    const auto r = parseRtu(rtu);
    check(r && registers(*r) == QList<quint16>({ 0x04B0, 0x01F4 }), "transport: the answer as RTU: " + rtu.toHex(' '));
    check(waitFor([&] { got = peer->readAll(); return true; }) && got.isEmpty(), "transport: a wrong CRC is not sent");
    // asked twice: the late answer to the first is dropped, the second's comes
    const QByteArray poll = rtuFrame(0x01, readRequest(ReadHoldingRegisters, 0, 1));
    device.write(poll);
    device.write(poll);
    peer->write(hex("00 02 00 00 00 05 01 03 02 00 0A") + hex("00 03 00 00 00 05 01 03 02 00 0B"));
    rtu.clear();
    check(waitFor([&] { rtu += device.readAll(); return rtu.size() >= 7; }) && rtu == rtuFrame(0x01, hex("03 02 00 0B")),
          "transport: only the answer to the last request: " + rtu.toHex(' '));
  }
  return failed ? 1 : 0;
}
