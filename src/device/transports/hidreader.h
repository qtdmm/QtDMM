// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtCore>
#include <QLoggingCategory>
#include <atomic>

// Distro packages (Debian, FreeBSD ports) install hidapi.h below hidapi/; the
// hidapi CMake target (Windows via FetchContent) and Homebrew put it top-level.
#if __has_include(<hidapi/hidapi.h>)
  #include <hidapi/hidapi.h>
#else
  #include <hidapi.h>
#endif

/// Low-level trace of the HID transports, enabled by --debug (category
/// "qtdmm.hid"). Shared by HIDSerialDevice and HidHoltekDevice.
Q_DECLARE_LOGGING_CATEGORY(lcHid)

/// The blocking hidapi read loop, living in its own thread. It owns the
/// handle from the moment run() starts until the loop ends: no other thread
/// calls hidapi on it (hidapi is not thread-safe per handle, and hid_close()
/// happens exactly once, here; R32-01). Output reports the device wants to
/// send are queued with write() and sent by the loop between two reads.
/// Reports go to the owning device (HIDSerialDevice, HidHoltekDevice) as
/// queued signals; the write queue is the only thing shared, under a mutex.
/// The reader knows nothing about the protocol: it hands over every input
/// report (up to 64 bytes) unchanged.
class HidReader : public QObject
{
  Q_OBJECT
public:
  HidReader(hid_device *handle);
  /// Ends the loop at its next timeout (kReadTimeoutMs); thread-safe.
  void stop() { m_stop.store(true); }
  /// Queues an output report; sent by the loop within kReadTimeoutMs.
  /// Thread-safe. A failed write is logged; the read that follows tells
  /// an unplugged cable.
  void write(const QByteArray &report);
  /// How long a read waits: the delay of a queued write at most.
  static constexpr int kReadTimeoutMs = 20;

public Q_SLOTS:
  void run();

Q_SIGNALS:
  /// One input report as read from the cable.
  void report(const QByteArray &raw);
  /// hid_read failed (cable unplugged); the loop has ended.
  void readError(const QString &what);
  /// The loop has ended and the handle is closed.
  void finished();

private:
  void sendQueued();

  hid_device *m_handle;
  std::atomic<bool> m_stop{false};
  QMutex m_mutex;
  QList<QByteArray> m_writes;   ///< under m_mutex
};

/// The thread of a HidReader, for HIDSerialDevice and HidHoltekDevice. The
/// device stays in the caller's thread, so its readData()/bytesAvailable()/
/// deleteLater() are plain single-threaded code and the reports arrive as
/// queued signals.
class HidReaderThread
{
public:
  HidReaderThread() = default;
  ~HidReaderThread() { stop(); }
  Q_DISABLE_COPY(HidReaderThread)

  /// Runs the read loop for @p handle (owned by the reader from now on) and
  /// queues its reports and its read error to @p device.
  template <class Device>
  void start(hid_device *handle, Device *device, void (Device::*onReport)(const QByteArray &),
             void (Device::*onReadError)(const QString &))
  {
    m_thread = new QThread(device);
    m_reader = new HidReader(handle);
    m_reader->moveToThread(m_thread);
    QObject::connect(m_thread, &QThread::started, m_reader, &HidReader::run);
    QObject::connect(m_reader, &HidReader::report, device, onReport);
    QObject::connect(m_reader, &HidReader::readError, device, onReadError);
    // direct: the thread object lives in the device's thread, and stop()
    // blocks that thread's event loop while it waits for the quit
    QObject::connect(m_reader, &HidReader::finished, m_thread, &QThread::quit, Qt::DirectConnection);
    m_thread->start();
  }
  /// Queues @p report for the reader to send; nothing when not started.
  void write(const QByteArray &report)
  {
    if (m_reader)
      m_reader->write(report);
  }
  /// Stops the reader and waits for it; the reader closes the handle.
  /// Nothing to do when not started.
  void stop();

private:
  QThread *m_thread = nullptr;
  HidReader *m_reader = nullptr;
};
