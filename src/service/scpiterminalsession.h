// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QTimer>

class InstrumentDevice;
class MeterConnection;

/// The SCPI terminal's talk with one instrument, without a window: the lines
/// typed are sent one after the other, a question ("?") waits for its answer
/// or for kAnswerTimeoutMs, a command is only written. With errorCheck on,
/// each line is followed by "SYST:ERR?" and its answer reported apart.
///
/// The instrument is reached either by its port entry (open(): TCPIP,
/// VXI-11, HiSLIP, USB-TMC, on a link of its own) or through a device QtDMM
/// has connected (attach()): the lines go between the device's own
/// questions, a command with "*OPC?" so that it has an answer to wait for.
class ScpiTerminalSession : public QObject
{
  Q_OBJECT
public:
  explicit ScpiTerminalSession(QObject *parent = nullptr);
  ~ScpiTerminalSession() override;

  /// Opens @p entry; false (and error()) when it is no instrument entry or
  /// cannot be opened. An open session is closed first.
  bool open(const QString &entry);
  /// Talks through the connected device @p connection (a SCPI decoder),
  /// named @p name in messages; false (and error()) when it speaks no SCPI
  /// or is not connected.
  bool attach(MeterConnection *connection, const QString &name);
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
  /// Through a device: its own questions go on meanwhile and the decoder
  /// asks a line again before it gives up (terminalNoAnswer()).
  static constexpr int kDeviceTimeoutMs = 15000;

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
  void transmit(const QString &line);
  void onReadyRead();
  void onAnswer(QByteArray answer);
  void onTimeout();

  QPointer<InstrumentDevice> m_device;
  QPointer<MeterConnection> m_connection;
  quint64 m_tag = 0;          ///< the line on its way through the device
  QString m_entry;
  QString m_error;
  QQueue<QString> m_queue;
  QString m_current;          ///< the question waiting for its answer
  QString m_errorFor;         ///< the line whose SYST:ERR? is on its way
  bool m_isCommand = false;   ///< through a device: m_current is a command, its answer "*OPC?"'s
  bool m_errorCheck = false;
  QByteArray m_buffer;
  QElapsedTimer m_clock;
  QTimer m_timer;
};
