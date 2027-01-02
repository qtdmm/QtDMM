// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/instrument/instrumentaddress.h"
#include "device/instrument/instrumentlink.h"
#include "device/transports/buffereddevice.h"

#include <QThread>

#include <atomic>
#include <memory>

/// The blocking writes and reads of an InstrumentDevice, in its own thread.
/// It owns the link and deletes it (closing the instrument) when it is
/// deleted, after its thread has ended.
class InstrumentWorker : public QObject
{
  Q_OBJECT
public:
  explicit InstrumentWorker(std::unique_ptr<InstrumentLink> link);
  ~InstrumentWorker() override;
  /// Ends a wait for an answer at its next slice (100 ms); thread-safe.
  void stop()
  {
    m_stop.store(true);
    m_cut.store(true);
  }
  /// A command is on its way: the wait for an answer ends at its next slice
  /// and the questions queued before it are dropped (the FrameReader asks
  /// again), so an urgent Off is written first (R26-18). Thread-safe.
  void hurry()
  {
    m_hurry.store(true);
    m_cut.store(true);
  }
  /// Closes the link, in the thread it works in.
  void closeLink();
  /// Messages handed over and not done yet; the device counts up before it
  /// hands one over, send() counts down when done. Thread-safe.
  std::atomic<int> pending{0};
  /// The number of the question asked last (setPolled()); one before it that
  /// still waits is given up and not sent any more. Thread-safe.
  std::atomic<quint64> latest{0};

public Q_SLOTS:
  /// Writes @p message, one message per line; reads the answer of each
  /// line that asks something ("?"). @p question: its number, for answer().
  void send(const QByteArray &message, quint64 question);

Q_SIGNALS:
  /// The answer to one question of the message @p question, ending with LF.
  void answer(const QByteArray &bytes, quint64 question);
  /// Writing or reading failed for good (the instrument is gone).
  void failed(const QString &what);

private:
  /// One message's lines; false when the link failed or stops.
  bool        writeMessage(const QList<QByteArray> &parts, bool questionsOnly, quint64 question);

  std::unique_ptr<InstrumentLink> m_link;
  QList<QPair<QByteArray, quint64>> m_later;   ///< commands that came while connecting (R26-20), with send()'s number
  std::atomic<bool> m_stop{false};
  std::atomic<bool> m_hurry{false};   ///< a command waits behind the questions
  std::atomic<bool> m_cut{false};     ///< ends a read: stop or hurry
  bool              m_busy = false;   ///< in send(): no second one inside it
};

/// A message-based instrument that speaks SCPI: oscilloscopes, bench meters,
/// supplies and generators on USB-TMC or the network (what VISA calls an
/// INSTR or SOCKET resource). The port entry (InstrumentAddress) says the
/// way, a link (InstrumentLink) goes it: the usbtmc kernel driver, libusb,
/// a raw socket, VXI-11, HiSLIP.
///
/// FrameReader writes the decoder's poll requests; an InstrumentWorker in
/// its own thread writes each line and reads the answer when the line is a
/// question - reading without a question pending confuses some
/// instruments, so a command without "?" is only written. An answer
/// without a line end gets an LF, so the line decoders (OpenOSC, OwonSPM)
/// frame it as from a serial port. A question that gets no answer is
/// nothing to report: FrameReader asks again, the connection's watchdog
/// notices silence. While one message waits for its answer, at most one
/// more is queued: an instrument that does not answer must not pile up the
/// poll requests. A failed write or read (the cable unplugged, the
/// connection closed) ends the device with finished(), MeterConnection
/// reopens it later.
class InstrumentDevice : public BufferedDevice
{
  Q_OBJECT
public:
  /// @p entry: the port entry, see InstrumentAddress.
  explicit InstrumentDevice(const QString &entry, QObject *parent = nullptr);
  ~InstrumentDevice() override;

  bool open(OpenMode mode) override;
  void close() override;
  bool isSequential() const override { return true; }

  /// For a decoder that asks one question at a time and gives up on one that
  /// takes too long: only the answer to the message asked last is handed
  /// over. The answer to one given up would be taken for the next question's,
  /// and so on with all that follow (R36-13). The question under way asked
  /// again waits for its answer instead of a second one.
  void setPolled(bool polled) { m_polled = polled; }
  bool pairsAnswers() const override { return m_polled; }

  /// How long a link waits for an answer.
  static constexpr int kTimeoutMs = 1000;
  /// Another wait, before open(): an instrument that settles first. A port
  /// of the kernel's usbtmc driver cannot be closed before it is over.
  void setTimeout(int ms) { m_timeoutMs = ms; }

Q_SIGNALS:
  /// The instrument is gone: a write or read failed while open.
  void finished();
  /// To the worker: a message to send (queued).
  void sendRequested(const QByteArray &message, quint64 question);

protected:
  qint64 readData(char *data, qint64 maxSize) override;
  qint64 writeData(const char *data, qint64 len) override;

private:
  void onAnswer(const QByteArray &bytes, quint64 question);
  void onFailed(const QString &what);
  void stopWorker();

  InstrumentAddress m_address;
  bool m_isOpen = false;
  bool m_polled = false;
  int  m_timeoutMs = kTimeoutMs;
  QByteArray m_underWay;   ///< polled: the questions sent last, until answered or a command follows
  QThread *m_thread = nullptr;
  InstrumentWorker *m_worker = nullptr;
};
