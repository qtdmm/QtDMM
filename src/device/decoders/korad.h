// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQueue>

#include "device/dmmdecoder.h"

/// Korad KA3005P and its clones (RND, Tenma, Velleman, Stamos): one-channel
/// bench supplies, 9600 8N1 over a USB serial chip, a command set of their
/// own (libsigrok korad-kaxxxxp, docs/protocols/spec/korad.yaml):
///
/// - Questions without a terminator: `VOUT1?`, `IOUT1?` (the output), `VSET1?`,
///   `ISET1?` (the setpoints), `STATUS?`. A value comes as 5 ASCII characters
///   ("12.00", "0.500"), without a terminator; `ISET1?` adds a sixth byte on
///   some models. `STATUS?` is one binary byte: bit 0 CV (else CC), bit 4
///   beep, bit 5 OCP on, bit 6 output on, bit 7 OVP on.
/// - Commands without an answer: `VSET1:12.00`, `ISET1:0.500`, `OUT1`/`OUT0`.
///   The supply takes about 80 ms for each before it hears the next.
///
/// Nothing ends an answer, so frames are cut by the pause after them
/// (frameGapMs()); the question asked tells what the bytes are. One round
/// asks VOUT1?, IOUT1?, STATUS?; the reading (U, I, P = U·I, ids 0 1 2 as
/// DecoderOwonSPM's) comes with STATUS?. A status is one byte without a
/// check, and one of noise would read as the output off: it is asked only
/// right behind a value that came, VOUT1? goes before it otherwise, and a
/// supply that gives none is not asked for it. The setpoints are read every 8th
/// round and, like queued read-backs, go out as answerReceived().
class DecoderKorad : public DmmDecoder
{
  Q_OBJECT
public:
  explicit DecoderKorad(FrameFormat::DataFormat df);

  /// The ids of the values, as DecoderOwonSPM's.
  enum Value { Voltage = 0, Current = 1, Power = 2 };

  size_t getPacketLength() override { return 0; }
  int frameGapMs() const override { return 30; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int pollInterval() const override { return 100; }
  /// For a question; a command has no answer.
  int answerWaitMs() const override;

  /// A read-back @p query sent after the command @p before (no answer) on
  /// the next ticks; its answer goes out as answerReceived().
  void queueQuery(const QByteArray &query, const QByteArray &before = {});
  /// As DecoderScpi::queueUrgent().
  void queueUrgent(const QByteArray &query, const QByteArray &command, bool dropCommands);
  QByteArray urgentRequest() const override;
  void connectionClosed() override;
  /// The last frame answered a queued or setpoint query, not the reading.
  bool lastWasQueuedAnswer() const { return m_lastQueuedAnswer; }
  /// The last frame was a status: whether the output is on is known.
  bool toldStatus() const { return m_toldStatus; }

  /// Voltage and current maximum of @p model (DMMInfo::model).
  static void ranges(const QString &model, double &voltageMax, double &currentMax);

Q_SIGNALS:
  /// A read-back's answer ("12.00"), or for STATUS? the byte as a number.
  void answerReceived(const QByteArray &query, const QString &answer);
  /// Output on, mode 1 CV, 2 CC (DecoderOwonSPM's), from STATUS?.
  void powerStatus(bool output, int mode);

private:
  static constexpr int kSetpointRounds = 8;
  static constexpr int kAnswerWaitMs = 600;   ///< behind a network adapter it may take its time

  mutable QMutex m_mutex;
  mutable QQueue<QPair<QByteArray, QByteArray>> m_queued;   ///< (query, before)
  mutable QByteArray m_urgent;    ///< queueUrgent()'s command not written yet
  mutable QByteArray m_asked;     ///< the question whose answer comes next
  mutable bool m_askedQueued = false;
  mutable bool m_heard = false;        ///< the question before was answered with a value
  mutable bool m_valueFirst = false;   ///< VOUT1? went because STATUS? is next
  mutable int m_step = 0;         ///< in the round: 0 VOUT, 1 IOUT, 2 STATUS, 3 VSET, 4 ISET
  mutable int m_round = 0;
  double m_voltage = 0;
  double m_current = 0;
  mutable bool m_haveVoltage = false;   ///< of this round; gone when a question stays unanswered
  mutable bool m_haveCurrent = false;
  bool m_lastQueuedAnswer = false;
  bool m_toldStatus = false;
};
