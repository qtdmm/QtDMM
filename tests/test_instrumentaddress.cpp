// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// InstrumentAddress: the port entries of instruments, VISA names and the
// short forms of before.
#include <QCoreApplication>

#include "device/instrument/instrumentaddress.h"
#include "device/transport.h"
#include "testutil.h"

using Kind = InstrumentAddress::Kind;

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  auto is = [](const QString &entry, Kind kind, const QString &path, const QString &host, quint16 port, const QString &name)
  {
    const InstrumentAddress a = InstrumentAddress::parse(entry);
    check(a.kind == kind && a.path == path && a.host == host && a.port == port && a.name == name,
          QString("%1 -> kind %2, %3 %4 %5 %6").arg(entry).arg(int(a.kind)).arg(a.path, a.host).arg(a.port).arg(a.name));
  };
  // USB-TMC, as before
  is("USBTMC /dev/usbtmc0", Kind::UsbPath, "/dev/usbtmc0", {}, 0, {});
  is("/dev/usbtmc1", Kind::UsbPath, "/dev/usbtmc1", {}, 0, {});
  is("USBTMC usb:5345:1235", Kind::UsbIds, "usb:5345:1235", {}, 0, {});
  is("usbtmc usb:5345:1235:ABC", Kind::UsbIds, "usb:5345:1235:ABC", {}, 0, {});
  // VISA USB
  is("USB0::0x5345::0x1235::INSTR", Kind::UsbIds, "usb:5345:1235", {}, 0, {});
  is("USB::0x1AB1::0x0E11::DP8C123::INSTR", Kind::UsbIds, "usb:1ab1:0e11:DP8C123", {}, 0, {});
  is("USB0::0xZZZZ::0x1235::INSTR", Kind::None, {}, {}, 0, {});
  // raw socket
  is("TCPIP0::192.168.178.88::5025::SOCKET", Kind::Socket, {}, "192.168.178.88", 5025, {});
  is("TCPIP 192.168.178.88:5025", Kind::Socket, {}, "192.168.178.88", 5025, {});
  is("TCPIP scope.local", Kind::Socket, {}, "scope.local", 5025, {});
  is("TCPIP [fe80::1]:5555", Kind::Socket, {}, "fe80::1", 5555, {});
  is("TCPIP fe80::1", Kind::Socket, {}, "fe80::1", 5025, {});
  is("TCPIP host:0", Kind::None, {}, {}, 5025, {});
  is("TCPIP0::host::99999::SOCKET", Kind::None, {}, "host", 0, {});
  // VXI-11 and HiSLIP
  is("TCPIP0::192.168.1.5::inst0::INSTR", Kind::Vxi11, {}, "192.168.1.5", 0, "inst0");
  is("TCPIP::192.168.1.5::INSTR", Kind::Vxi11, {}, "192.168.1.5", 0, "inst0");
  is("TCPIP0::dmm::hislip0::INSTR", Kind::Hislip, {}, "dmm", 4880, "hislip0");
  is("TCPIP0::dmm::hislip1,4881::INSTR", Kind::Hislip, {}, "dmm", 4881, "hislip1");
  is("TCPIP TCPIP0::dmm::hislip0::INSTR", Kind::Hislip, {}, "dmm", 4880, "hislip0");
  // not an instrument
  is("serial /dev/ttyUSB0", Kind::None, {}, {}, 0, {});
  check(!InstrumentAddress::isInstrument("serial /dev/ttyUSB0") && !InstrumentAddress::isInstrument("rfc2217 host:2000"),
        "a serial or RFC2217 entry is no instrument");
  // the port types
  for (const char *entry : { "usbtmc", "TCPIP", "USB0::0x5345::0x1235::INSTR", "TCPIP0::h::5025::SOCKET" })
    check(Transport::str2portType(entry) == Transport::PortType::Instrument, QString("port type instrument: ") + entry);
  check(InstrumentAddress::parse("TCPIP 10.0.0.2:5025").text() == "10.0.0.2:5025"
          && InstrumentAddress::parse("TCPIP [::1]:5025").text() == "[::1]:5025",
        "text: host:port, IPv6 in brackets");

  if (failed == 0)
    qInfo() << "All instrument address tests passed.";
  return failed == 0 ? 0 : 1;
}
