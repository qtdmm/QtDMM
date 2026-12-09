// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

/// Where a message-based instrument is, from its port entry. The VISA
/// resource names are understood, and the short forms of before:
///
/// | entry                                   | way                      |
/// |-----------------------------------------|--------------------------|
/// | `USBTMC /dev/usbtmc0`, `/dev/usbtmc0`   | usbtmc kernel driver     |
/// | `USBTMC usb:5345:1235[:serial]`         | USB by its ids (libusb)  |
/// | `USB0::0x5345::0x1235[::serial]::INSTR` | the same                 |
/// | `TCPIP0::host::5025::SOCKET`            | raw SCPI socket          |
/// | `TCPIP host:5025`, `TCPIP host`         | the same (5025 default)  |
/// | `TCPIP0::host[::inst0]::INSTR`          | VXI-11                   |
/// | `TCPIP0::host::hislip0[,4880]::INSTR`   | HiSLIP                   |
struct InstrumentAddress
{
  enum class Kind
  {
    None,       ///< not an instrument entry
    UsbPath,    ///< path: /dev/usbtmcN (or a pseudo terminal in the tests)
    UsbIds,     ///< path: "usb:vvvv:pppp[:serial]"
    Socket,     ///< host, port
    Vxi11,      ///< host, name ("inst0")
    Hislip      ///< host, name ("hislip0"), port
  };
  Kind    kind = Kind::None;
  QString path;
  QString host;
  quint16 port = 0;
  QString name;

  /// The entry as written in the device settings; Kind::None when it is no instrument.
  static InstrumentAddress parse(const QString &entry);
  /// Whether @p entry is one (its first word "USBTMC" or "TCPIP", or a VISA name).
  static bool isInstrument(const QString &entry);
  /// For messages: "/dev/usbtmc0", "192.168.1.5:5025", "host hislip0".
  QString text() const;

  /// Splits "host:port" or "host"; IPv6 in brackets ("[::1]:5025"), a bare IPv6 address has no port.
  /// @p port is @p fallback without one. Returns false for a port that is no number in 1..65535;
  /// @p host still gets the host part then.
  static bool splitHostPort(const QString &text, QString *host, quint16 *port, quint16 fallback);
  /// "host:port", an IPv6 host in brackets.
  static QString hostPort(const QString &host, int port);

  static constexpr quint16 kScpiPort = 5025;
  static constexpr quint16 kHislipPort = 4880;
};
