// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/instrument/instrumentlink.h"

#include <QCoreApplication>
#include <QStringList>

#include <memory>

/// USB-TMC (USB Test & Measurement Class) instruments: oscilloscopes, bench
/// meters, generators that speak SCPI over USB without a serial port.
/// InstrumentDevice reaches them through the link openLink() gives.
///
/// On Linux the kernel's usbtmc driver makes each one a /dev/usbtmcN; every
/// write() is one message, and after a question one read() returns its
/// whole answer or fails after the driver's timeout (set to 1 s here).
/// Port entry: "USBTMC /dev/usbtmc0".
///
/// macOS and FreeBSD (built with QTDMM_WITH_LIBUSB) reach the instrument
/// through libusb, port entry "USBTMC usb:5345:1235" (vendor:product, a
/// serial number after a third colon when there are two alike) or the VISA
/// name "USB0::0x5345::0x1235::INSTR"; so does Linux with
/// QTDMM_USBTMC_LIBUSB=1 in the environment, for /dev/usbtmcN too. Linux
/// without libusb finds the /dev/usbtmcN of such ids. Windows has no way
/// yet: openLink() fails with a message.
class UsbTmc
{
  Q_DECLARE_TR_FUNCTIONS(UsbTmcDevice)
public:
  /// The instrument at @p path ("/dev/usbtmc0" or "usb:vvvv:pppp[:serial]"),
  /// open and cleared; nullptr and @p error when not.
  static std::unique_ptr<InstrumentLink> openLink(const QString &path, int timeoutMs, QString *error);
  /// The path of a port entry ("USBTMC /dev/usbtmc0" -> "/dev/usbtmc0").
  static QString pathForEntry(const QString &entry);
  /// The instruments, as port entries: the usbtmc driver's on Linux, libusb's elsewhere.
  static void availablePorts(QStringList &portlist);
  /// What sysfs says of /dev/usbtmcN, or libusb of "usb:vid:pid":
  /// manufacturer, product, vid, pid (empty / 0 when not known).
  struct Info
  {
    QString manufacturer, product;
    QString serial;   ///< from sysfs (Linux kernel driver) only
    quint16 vid = 0, pid = 0;
  };
  static Info info(const QString &path);
  /// Whether this build can reach a USB-TMC instrument at all (not on
  /// Windows yet), for the message of a device that cannot be opened.
  static bool supported();
};
