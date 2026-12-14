// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QTimer>

class InstrumentDevice;

/// The SCPI terminal's talk with one instrument, without a window: the lines
/// typed are sent one after the other, a question ("?") waits for its answer
/// or for kAnswerTimeoutMs, a command is only written. With errorCheck on,
/// each line is followed by "SYST:ERR?" and its answer reported apart.
///
/// The instrument is reached by its port entry (InstrumentAddress: TCPIP,
/// VXI-11, HiSLIP, USB-TMC) on a link of its own; a device QtDMM has open
/// on the same entry is not used here.
class ScpiTerminalSession : public QObject
{
  Q_OBJECT
public:
  explicit ScpiTerminalSession(QObject *parent = nullptr);
  ~ScpiTerminalSession() override;

  /// Opens @p entry; false (and error()) when it is no instrument entry or
  /// cannot be opened. An open session is closed first.
  bool open(const QString &entry);
  void close();
  bool isOpen() const;
  QString entry() const { return m_entry; }
  QString error() const { return m_error; }

  /// Queues @p line (trimmed; empty ones are ignored).
  void send(const QString &line);
  /// Lines queued and not answered yet, the one on its way included.
  int pending() const { return int(m_queue.size()) + (m_current.isEmpty() ? 0 : 1); }

  void setErrorCheck(bool on) { m_errorCheck = on; }
  bool errorCheck() const { return m_errorCheck; }

  /// Whether @p line may switch an output on ("OUTP ON", "OUTP2:STAT 1",
  /// ":SOUR1:OUTP ON", "VOLT 5;:OUTP 1"; "OUTP OFF" and "*RST" not).
  static bool switchesOutputOn(const QString &line);

  /// How long a question waits for its answer; longer than the link's own
  /// wait, so that its answer cannot come for the next question.
  static constexpr int kAnswerTimeoutMs = 2500;

Q_SIGNALS:
  /// @p line was written to the instrument.
  void sent(const QString &line);
  /// The answer to the question @p line after @p ms, without its line end.
  void answered(const QString &line, const QByteArray &answer, qint64 ms);
  /// No answer to @p line within kAnswerTimeoutMs.
  void noAnswer(const QString &line);
  /// The instrument's error queue after @p line, when not "0,..." (errorCheck).
  void instrumentError(const QString &line, const QString &error);
  /// The link failed for good; the session is closed.
  void failed(const QString &why);
  /// The queue is empty.
  void idle();

private:
  void next();
  void onReadyRead();
  void onTimeout();

  QPointer<InstrumentDevice> m_device;
  QString m_entry;
  QString m_error;
  QQueue<QString> m_queue;
  QString m_current;          ///< the question waiting for its answer
  QString m_errorFor;         ///< the line whose SYST:ERR? is on its way
  bool m_errorCheck = false;
  QByteArray m_buffer;
  QElapsedTimer m_clock;
  QTimer m_timer;
};
