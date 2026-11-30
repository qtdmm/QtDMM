// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/transports/buffereddevice.h"

#include <QStringList>
#include <QThread>
#include <atomic>
#include <memory>

/// The way to an instrument the worker writes and reads through: the
/// kernel driver's /dev/usbtmcN (Linux; a pseudo terminal in the tests) or
/// libusb (UsbTmcLibusbLink: macOS, FreeBSD, Linux on request). Used in the
/// worker's thread only.
class UsbTmcLink
{
public:
  virtual ~UsbTmcLink() = default;
  /// One message (a line without its LF); false when the instrument is gone.
  virtual bool write(const QByteArray &line) = 0;
  /// The answer of the question just written; empty when none came within
  /// the timeout. @p gone: the instrument is gone (unplugged), @p stop ends
  /// a wait early.
  virtual QByteArray read(bool *gone, const std::atomic<bool> &stop) = 0;
  /// A question got no answer: one that comes late must not answer the next.
  virtual void noAnswer() {}
  /// Why the last write or read failed.
  virtual QString error() const = 0;
};

/// The blocking writes and reads of a UsbTmcDevice, in its own thread. It
/// owns the link and deletes it (closing the instrument) when it is deleted,
/// after its thread has ended.
class UsbTmcWorker : public QObject
{
  Q_OBJECT
public:
  explicit UsbTmcWorker(std::unique_ptr<UsbTmcLink> link) : m_link(std::move(link)) {}
  ~UsbTmcWorker() override;
  /// Ends a wait for an answer at its next slice (100 ms); thread-safe.
  void stop() { m_stop.store(true); }
  /// Messages handed over and not done yet; the device counts up before it
  /// hands one over, send() counts down when done. Thread-safe.
  std::atomic<int> pending{0};

public Q_SLOTS:
  /// Writes @p message, one USBTMC message per line; reads the answer of
  /// each line that asks something ("?").
  void send(const QByteArray &message);

Q_SIGNALS:
  /// The answer to one question, ending with LF.
  void answer(const QByteArray &bytes);
  /// Writing or reading failed for good (the instrument is gone).
  void failed(const QString &what);

private:
  std::unique_ptr<UsbTmcLink> m_link;
  std::atomic<bool> m_stop{false};
};

/// An instrument on USB-TMC (USB Test & Measurement Class): oscilloscopes,
/// bench meters, generators that speak SCPI over USB without a serial port.
/// On Linux the kernel's usbtmc driver makes each one a
/// /dev/usbtmcN; every write() is one message, and after a question one
/// read() returns its whole answer or fails after the driver's timeout
/// (set to 1 s here). Port entry: "USBTMC /dev/usbtmc0".
///
/// FrameReader writes the decoder's poll requests; a UsbTmcWorker in its
/// own thread writes each line and reads the answer when the line is a
/// question - reading without a question pending confuses some
/// instruments, so a command without "?" is only written. An answer
/// without a line end gets an LF, so the line decoders (OpenOSC, OwonSPM)
/// frame it as from a serial port. A question that gets no answer is
/// nothing to report: FrameReader asks again, the connection's watchdog
/// notices silence. While one message waits for its answer, at most one
/// more is queued: an instrument that does not answer must not pile up
/// the poll requests. A failed write or read (the cable unplugged) ends the
/// device with finished(), MeterConnection reopens it later.
///
/// macOS and FreeBSD (built with QTDMM_WITH_LIBUSB) reach the instrument
/// through libusb, port entry "USBTMC usb:5345:1235" (vendor:product, a
/// serial number after a third colon when there are two alike); so does
/// Linux with QTDMM_USBTMC_LIBUSB=1 in the environment, for /dev/usbtmcN
/// too. Windows has no way yet: open() fails with a message.
class UsbTmcDevice : public BufferedDevice
{
  Q_OBJECT
public:
  /// @p device: "USBTMC /dev/usbtmc0" or just the path.
  explicit UsbTmcDevice(QString device, QObject *parent = nullptr);
  ~UsbTmcDevice() override;

  bool open(OpenMode mode) override;
  void close() override;
  bool isSequential() const override { return true; }

  /// The path of a port entry ("USBTMC /dev/usbtmc0" -> "/dev/usbtmc0").
  static QString pathForEntry(const QString &entry);
  /// The instruments, as port entries: the usbtmc driver's on Linux, libusb's elsewhere.
  static void availablePorts(QStringList &portlist);
  /// What sysfs says of /dev/usbtmcN, or libusb of "usb:vid:pid":
  /// manufacturer, product, vid, pid (empty / 0 when not known).
  struct Info
  {
    QString manufacturer, product;
    quint16 vid = 0, pid = 0;
  };
  static Info info(const QString &path);
  /// Whether this build can reach a USB-TMC instrument at all (not on
  /// Windows yet), for the message of a device that cannot be opened.
  static bool supported();

Q_SIGNALS:
  /// The instrument is gone: a write or read failed while open.
  void finished();
  /// To the worker: a message to send (queued).
  void sendRequested(const QByteArray &message);

protected:
  qint64 readData(char *data, qint64 maxSize) override;
  qint64 writeData(const char *data, qint64 len) override;

private:
  void    onAnswer(const QByteArray &bytes);
  void    onFailed(const QString &what);
  void    stopWorker();

  QString m_path;
  bool    m_isOpen = false;
  QThread *m_thread = nullptr;
  UsbTmcWorker *m_worker = nullptr;
};
