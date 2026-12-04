// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/instrument/instrumentlink.h"
#include "device/transports/usbtmcframing.h"

#include <QString>
#include <QStringList>

#include <memory>

struct libusb_context;
struct libusb_device_handle;

/// A USB-TMC instrument through libusb, where no kernel driver does the
/// framing: macOS, FreeBSD, and Linux with QTDMM_USBTMC_LIBUSB=1 (for
/// tests; libusb then takes the instrument from the usbtmc driver while it
/// is open and gives it back). Built with QTDMM_WITH_LIBUSB.
///
/// - **Which instrument:** "usb:5345:1235" (vendor:product in hex), with
///   ":serial" after it when two alike are plugged in; on Linux also
///   "/dev/usbtmcN", found by its bus and address in sysfs.
/// - **Opening:** the interface of class FE/03 (USB-TMC), its bulk-IN and
///   bulk-OUT endpoints; the interface claimed, then cleared
///   (INITIATE_CLEAR, CHECK_CLEAR_STATUS): an answer left from an earlier
///   program goes. No REN_CONTROL: the keys on the instrument stay usable
///   (as with the OWON SPM).
/// - **Messages:** UsbTmcFraming's; a question's answer is read in slices
///   of 100 ms (stop() ends the wait) until the timeout. An answer that
///   comes late carries an earlier bTag and is dropped, so it never answers
///   the next question (the kernel driver needs a clear for that).
/// - Reads are a multiple of the endpoint's packet size (the SDS215S has
///   64-byte packets at high speed, against the USB 2.0 rules).
class UsbTmcLibusbLink final : public InstrumentLink
{
public:
  ~UsbTmcLibusbLink() override;

  /// The instrument of @p path, open and cleared; nullptr and @p error when not.
  static std::unique_ptr<InstrumentLink> open(const QString &path, int timeoutMs, QString *error);
  /// The USB-TMC instruments plugged in: "usb:5345:1235" (":serial" when
  /// two have the same ids).
  static QStringList instruments();
  /// What @p path's instrument tells USB about itself.
  struct Strings
  {
    QString manufacturer, product;
    quint16 vid = 0, pid = 0;
  };
  static Strings strings(const QString &path);

  bool       write(const QByteArray &line, const std::atomic<bool> &stop) override;
  QByteArray read(bool *gone, const std::atomic<bool> &stop) override;
  void       noAnswer() override;
  QString    error() const override { return m_error; }

private:
  UsbTmcLibusbLink() = default;
  /// INITIATE_CLEAR and CHECK_CLEAR_STATUS until done, then the bulk-OUT halt cleared.
  void clear();
  /// One bulk-OUT transfer; false when it failed (m_error, @p gone).
  bool send(const QByteArray &bytes, bool *gone);

  libusb_context       *m_ctx = nullptr;
  libusb_device_handle *m_handle = nullptr;
  int     m_interface = -1;
  uint8_t m_bulkIn = 0, m_bulkOut = 0;
  int     m_packet = 64;          ///< bulk-IN wMaxPacketSize
  int     m_timeoutMs = 1000;
  UsbTmcFraming m_framing;
  QString m_error;
};
