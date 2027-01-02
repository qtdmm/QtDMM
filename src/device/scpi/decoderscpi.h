// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QMutex>
#include <QQueue>
#include <QSet>

#include <optional>

#include "device/dmmdecoder.h"
#include "device/scpi/scpi.h"

/// The base of the decoders that poll an instrument with SCPI, one line per
/// answer (OWON SPM, Keysight U12xx, OpenOSC). A subclass gives its plan of
/// questions and reads each answer in parseAnswer(); framing, the order of
/// the questions and which answer belongs to which question are done here.
///
/// - **Frames:** a non-empty line ending in LF (CR LF too) is a frame
///   (getPacketLength() 0) when isFrame() takes it - every one unless a
///   subclass says otherwise. Other lines stay in the buffer and come with
///   the next frame (the Keysight's CONF? answer with its value): a frame
///   that gives no reading shows the connection's Error, so a line that
///   may come without one (an echo, a switch message) is better none.
/// - **Plan:** the steps are asked one at a time, in order, round after
///   round. A step can
///   - send commands without an answer before its question (`before`,
///     "INST:SEL CH{ch}"), in the same write, or `settleMs` before it;
///   - be asked only every n-th round (`every`: status, SYST:ERR?);
///   - stand for all channels (`perChannel`: asked once for each of
///     planChannels(), `{ch}` replaced by 1, 2, ...).
///   askSoon() puts a step before the others once (the Keysight's CONF?
///   after its rotary switch turned).
/// - **Pairing:** the line that ends a frame answers the question sent
///   last, so parseAnswer() is told which one it answers - also for
///   answers that cannot tell themselves ("MEAS:VOLT?" → "1.234"). Lines
///   before it in the frame, and a line the instrument sends unasked
///   (isUnasked()), answer none. A question without a frame for an answer
///   after answerWaitMs() counts in missedAnswers(), the plan goes on. Its
///   answer may still come, and nothing in it tells that it is not the next
///   question's: lateAnswers() has FrameReader look whether another one
///   follows. A question never answered while the others are (the device
///   does not know it) is not waited for that long.
/// - **Errors:** where asksErrors(), SYST:ERR? follows each command QtDMM
///   sent itself (a setpoint, a key) and its read-back, until the queue is
///   empty; the first entry is the reason in commandRefused(). Not polled:
///   reading the queue empties it, another program's errors too. What was
///   in it before is none of QtDMM's: it is emptied once after connecting,
///   and before a command when the terminal was used or a question of the
///   plan got no answer. No answer to SYST:ERR?: not asked again until the
///   next connection.
/// - **Without a question** (a test vector, an answer after a reconnect)
///   parseAnswer() gets an Asked that is not valid: a decoder whose answers
///   tell what they are reads them by their content.
///
/// pollRequest(), checkFormat() and decode() all run in the connection's
/// thread (FrameReader calls decode() through MeterConnection directly).
class DecoderScpi : public DmmDecoder
{
  Q_OBJECT
public:
  /// One step of the plan.
  struct Step
  {
    QByteArray query;            ///< "MEAS:VOLT? (@{ch})", without the terminator
    QByteArray before;           ///< commands without an answer sent first ("INST:SEL CH{ch}"); empty: none
    int        settleMs = 0;     ///< the wait after `before`; 0: the question in the same write
    int        every = 1;        ///< asked in every n-th round only
    bool       perChannel = false;   ///< once for each channel, `{ch}` replaced
    bool       control = false;      ///< read-back/control query, not a measurement
  };
  /// The question an answer belongs to.
  struct Asked
  {
    int        step = -1;        ///< index into the plan; -1: no question known
    int        channel = 0;      ///< 1.. for a perChannel step, else 0
    QByteArray query;            ///< as sent, `{ch}` replaced
    quint64    terminal = 0;     ///< the SCPI terminal's tag of a line it sent; 0: none
    QByteArray command = {};     ///< QtDMM's own command it reads back; empty: none
    bool       isValid() const { return step >= 0; }
  };

  size_t getPacketLength() final { return 0; }
  /// A non-empty line ending in LF that isFrame().
  bool checkFormat(const char *data, size_t idx) final;
  /// Each line of @p data to parseAnswer(), the last one (not unasked)
  /// with the question; the last reading they gave.
  std::optional<DmmResponse> decode(const QByteArray &data, int id) final;
  /// The next step of the plan, `before` and query each with the terminator.
  QByteArray pollRequest() const override;
  /// Something queued, or what follows it, and no answer awaited.
  bool requestWaits() const override;
  /// kAnswerWaitMs; 0 when a line came that is no frame (the Keysight's
  /// CONF?), and for a question the device never answers.
  int answerWaitMs() const override;
  int lateAnswers() const override { return m_late; }
  /// Queue a one-off SCPI query, preceded by optional write-only commands.
  /// Used by controls that need an authoritative read-back.
  /// @p settleMs: the wait between the two.
  void queueQuery(const QByteArray &query, const QByteArray &before = {}, int settleMs = 0);
  /// A line of the SCPI terminal, sent between the plan's questions like a
  /// queued query: a question as it is, a command followed by "*OPC?", so
  /// that it has an answer too. Its answer goes to terminalAnswer() (not
  /// to parseAnswer(), it is no reading), its silence to terminalNoAnswer().
  void queueTerminal(const QByteArray &line, quint64 tag);
  /// Switches something off: @p command goes out on the next tick
  /// (urgentRequest()), @p query, its read-back, before all queued. What
  /// waits for the same read-back (an "on") goes, with @p dropCommands
  /// every command that waits. A repetition lets the read-backs of the offs
  /// before go first, of every channel: the command ends the wait for the
  /// answer under way (InstrumentWorker::hurry()), and a device that takes
  /// half a second for it would never be heard to say "off". It is left out
  /// as many times as read-backs wait, then it goes: an off can get lost.
  void queueUrgent(const QByteArray &query, const QByteArray &command, bool dropCommands);
  /// Presses the device's key @p key: keyRequest(), here the command
  /// without its terminator, sent between the plan's questions with
  /// keyReadBack() behind it. False when it has no such key.
  bool pressKey(const QString &key);
  QByteArray urgentRequest() const override;
  int followUpMs() const override { return m_held ? m_held->settleMs : 0; }
  QByteArray followUp() const override;
  void connectionClosed() override;
  /// The last decoded line was the reply to a queued control query, not a meter reading.
  bool lastWasQueuedAnswer() const { return m_lastQueuedAnswer; }
  /// Questions that got no answer before the next was due.
  int missedAnswers() const { return m_missed; }

Q_SIGNALS:
  /// A paired SCPI response and the query that elicited it.
  void answerReceived(const QByteArray &query, const QString &answer);
  /// The answer to the terminal's line @p tag (queueTerminal()).
  void terminalAnswer(quint64 tag, const QByteArray &answer);
  /// The terminal's line @p tag got no answer; it is not asked again.
  void terminalNoAnswer(quint64 tag);
  /// The keys hasKey() knows changed (another QtDMM's meter).
  void keysChanged();
  /// The device did not take the command that @p query reads back (a key, a
  /// setpoint); @p message is its own, from SYST:ERR?.
  void commandRefused(const QByteArray &query, const QString &message);

protected:
  /// @p terminator ends every command sent ("\n"; the Keysight's "\n\r\n").
  DecoderScpi(FrameFormat::DataFormat df, const QList<Step> &plan, const QByteArray &terminator = QByteArrayLiteral("\n"));

  /// Reads @p line, the answer to @p asked (not valid: unknown); a reading,
  /// or nothing for an answer that gives none (a function, a status).
  virtual std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) = 0;
  /// Whether @p line (trimmed, not empty) ends a frame; every line by default.
  virtual bool isFrame(QByteArrayView line) const { Q_UNUSED(line); return true; }
  /// Whether @p line ends the answer to a queued question (a key's read-back,
  /// the terminal's), which may look unlike the plan's; as isFrame() by default.
  virtual bool isQueuedAnswer(QByteArrayView line) const { return isFrame(line); }
  /// Whether the device answers an empty line to a question it cannot answer:
  /// a queued one (the terminal's) is given up at once then.
  virtual bool emptyIsNoAnswer() const { return false; }
  /// The question sent behind a key's command: its answer goes to
  /// parseAnswer() like the plan's.
  virtual QByteArray keyReadBack() const { return QByteArrayLiteral("*OPC?"); }
  /// Whether the device knows SYST:ERR? (documented for it).
  virtual bool asksErrors() const { return false; }
  /// Commands sent once after connecting, before the plan, with
  /// keyReadBack() behind them - and again when the device answers after it
  /// was silent for kSilentAnswers questions (switched off and on at a
  /// serial port, which stays open).
  virtual QByteArrayList startCommands() const { return {}; }
  /// The wait behind startCommands().
  virtual int startSettleMs() const { return 0; }
  /// The wait between the command of the key @p key and keyReadBack().
  virtual int keySettleMs(const QString &key) const { Q_UNUSED(key); return 0; }
  /// The command of a bench multimeter's function key ("dcv": CONF:VOLT:DC);
  /// empty for another key. ControlBar lights the key of the function read.
  static QByteArray functionCommand(const QString &key);
  /// Whether @p line came unasked (the Keysight's "*3"): it answers nothing.
  virtual bool isUnasked(const QString &line) const { Q_UNUSED(line); return false; }
  /// How many channels a perChannel step is asked for.
  virtual int planChannels() const { return 1; }
  /// Step @p step is asked next, before the plan goes on.
  void askSoon(int step) { m_soon = step; }
  /// Another plan (a model of another family, another channel count): it
  /// starts at its first step; a question still pending answers none.
  void setPlan(const QList<Step> &plan);
  const QList<Step> &plan() const { return m_plan; }
  /// A multimeter's reading: @p n (base units) measured as @p f. An
  /// overload shows "OL" ("-OL"); temperatures and percentages come with 2
  /// decimals and no prefix, a diode in volts with 3, the rest with an SI
  /// prefix (SiPrefix). Shared by the SCPI multimeters.
  static DmmResponse reading(const Scpi::Number &n, const Scpi::Function &f, int id);

private:
  /// Queues startCommands() before all else.
  void queueStart() const;
  /// The next question of the plan, and the plan moved on past it.
  Asked next() const;
  /// What to write for @p asked: @p before and the question, or @p before
  /// alone with the question held for @p settleMs.
  QByteArray ask(const Asked &asked, const QByteArray &before, int settleMs) const;
  static QByteArray withChannel(const QByteArray &text, int ch);

  QList<Step> m_plan;
  QByteArray  m_terminator;
  mutable int m_step = 0;      ///< the step asked next
  mutable int m_channel = 1;   ///< its channel (perChannel)
  mutable int m_round = 0;     ///< rounds through the plan so far
  mutable int m_soon = -1;     ///< askSoon()'s step, -1: none
  mutable int m_missed = 0;
  static constexpr int kSilentAnswers = 5;
  static constexpr int kAnswerWaitMs = 1100;  ///< longer than an InstrumentDevice's own wait, or its questions pile up
  static constexpr int kQueuedWaitMs = 500;   ///< sent kQueuedRetries times more, before the connection counts as silent
  static constexpr int kMissedAlone = 4;      ///< what a miss counts while the questions around it were answered or are unknown too, else 1
  static constexpr int kNeverAnswered = 3 * kMissedAlone;
  bool neverAnswered(const QByteArray &query) const { return m_unanswered.value(query) >= kNeverAnswered; }
  mutable int m_late = 0;                     ///< lateAnswers()
  mutable bool m_lineNoFrame = false;         ///< a line came since the question that ends no frame
  mutable int m_missedInRow = 0;              ///< waits without an answer since the last one, of queued questions too
  mutable bool m_missedKnown = false;         ///< one of them the device answered before
  mutable QByteArrayList m_missedNow;         ///< the plan's questions missed since the last answer
  QHash<QByteArray, int> m_unanswered;        ///< the misses of a question of the plan since its last answer
  QSet<QByteArray> m_answered;                ///< the questions answered on this connection
  mutable int m_silent = 0;          ///< the plan's questions without an answer since the last one
  mutable bool m_started = false;    ///< startCommands() queued on this connection
  mutable std::optional<Asked> m_pending;   ///< sent, not answered yet
  struct Held
  {
    Asked asked;
    int   settleMs = 0;
  };
  mutable std::optional<Held> m_held;       ///< its command went, the question waits (followUp())
  static constexpr int kQueuedRetries = 2;  ///< a queued query sent again at most so often
  mutable int m_queuedWaits = 0;            ///< ticks a queued query waited for its answer
  mutable QMutex m_queueMutex;
  struct Queued
  {
    QByteArray query;
    QByteArray before;
    quint64    terminal = 0;
    int        settleMs = 0;
    QByteArray command = {};   ///< `before`, or what queueUrgent() wrote: SYST:ERR? after it
  };
  mutable QQueue<Queued> m_queries;
  mutable QByteArrayList m_urgent;   ///< queueUrgent()'s commands not written yet
  QHash<QByteArray, int> m_offs;     ///< queueUrgent()'s commands so far: repetitions left out since it went
  static bool isOffReadBack(const Queued &q) { return q.terminal == 0 && q.before.isEmpty() && !q.command.isEmpty(); }
  /// Whether a repetition of @p command is left out: it went already, its
  /// read-back is still to come.
  bool letsReadBacksGo(const QByteArray &query, const QByteArray &command);
  bool m_lastQueuedAnswer = false;

  static constexpr int kErrorsAtMost = 10;   ///< entries read after one command
  /// SYST:ERR? goes next, until the queue is empty.
  struct ErrorCheck
  {
    QByteArray query;          ///< the command's read-back; empty: only emptied
    int        left = kErrorsAtMost;
  };
  mutable std::optional<ErrorCheck> m_errorCheck;
  /// When the error queue has to be emptied of what is none of QtDMM's.
  enum class Drain { None, WhenIdle, BeforeCommand };
  mutable Drain m_drain = Drain::WhenIdle;
  mutable bool m_errorsSilent = false;       ///< SYST:ERR? got no answer on this connection
  bool errorsAsked() const { return asksErrors() && !m_errorsSilent; }
  /// The step of SYST:ERR?, behind the plan's and the queued ones'.
  int  errorStep() const { return int(m_plan.size()) + 1; }
  QByteArray askError() const;
  /// Reads the answer to SYST:ERR?; false when @p line is none (a late reading).
  bool readError(const QString &line);
  /// The queued question waited for gets no answer: whoever asked hears so.
  void giveUpQueued() const;
  /// @p asked was answered, or given up: SYST:ERR? next when it had a command.
  void checkCommand(const Asked &asked) const;
};
