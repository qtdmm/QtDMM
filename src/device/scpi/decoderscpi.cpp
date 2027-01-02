// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/decoderscpi.h"

#include <QHash>

#include "device/scpi/scpi.h"
#include "core/siprefix.h"

#include <QtGlobal>

#include <algorithm>
#include <QMutexLocker>

DecoderScpi::DecoderScpi(FrameFormat::DataFormat df, const QList<Step> &plan, const QByteArray &terminator)
  : DmmDecoder(df), m_plan(plan), m_terminator(terminator)
{
  Q_ASSERT(m_plan.isEmpty() || std::any_of(m_plan.cbegin(), m_plan.cend(), [](const Step &s) { return s.every <= 1; }));
}

void DecoderScpi::setPlan(const QList<Step> &plan)
{
  Q_ASSERT(plan.isEmpty() || std::any_of(plan.cbegin(), plan.cend(), [](const Step &s) { return s.every <= 1; }));
  m_plan = plan;
  m_step = 0;
  m_channel = 1;
  m_round = 0;
  m_soon = -1;
  m_pending.reset();
  m_held.reset();
  m_late = 0;
  m_missedNow.clear();
  m_missedInRow = 0;
  m_missedKnown = false;
  m_unanswered.clear();
  m_answered.clear();
}

int DecoderScpi::answerWaitMs() const
{
  if (!m_pending || m_lineNoFrame)
    return 0;
  if (m_pending->step >= m_plan.size())
    return kQueuedWaitMs;
  return neverAnswered(m_pending->query) ? 0 : kAnswerWaitMs;
}

bool DecoderScpi::checkFormat(const char *data, size_t idx)
{
  // the last line, without CR and spaces; the frame starts at index 0
  // (FrameReader starts over after each one), lines before it come along
  if (data[idx] != '\n')
    return false;
  size_t start = idx;
  while (start > 0 && data[start - 1] != '\n')
    --start;
  const QByteArrayView line = QByteArrayView(data + start, qsizetype(idx - start)).trimmed();
  const bool queued = m_pending && m_pending->step >= m_plan.size();
  if (line.isEmpty())
    return queued && emptyIsNoAnswer();
  const bool frame = queued ? isQueuedAnswer(line) : isFrame(line);
  m_lineNoFrame |= !frame;
  return frame;
}

std::optional<DmmDecoder::DmmResponse> DecoderScpi::decode(const QByteArray &data, int id)
{
  QStringList lines;
  for (const QByteArray &raw : data.split('\n'))
    if (const QString line = QString::fromLatin1(raw).trimmed(); !line.isEmpty())
      lines << line;
  // the line that ends the frame answers the question; lines before it
  // waited in the buffer (a subclass's checkFormat() took no frame there)
  if (lines.isEmpty() && emptyIsNoAnswer() && m_pending && m_pending->step >= m_plan.size())
  {
    // it is there, and has nothing to say to this one
    m_lastQueuedAnswer = true;
    m_late = 0;
    m_silent = 0;
    giveUpQueued();
    return std::nullopt;
  }
  qsizetype answer = lines.size() - 1;
  while (answer >= 0 && isUnasked(lines[answer]))
    --answer;
  std::optional<DmmResponse> reading;
  m_lastQueuedAnswer = false;
  for (qsizetype i = 0; i < lines.size(); ++i)
  {
    Asked asked;
    if (i == answer)
    {
      asked = m_pending.value_or(Asked());
      m_pending.reset();
      m_late = 0;
      // a question it answered before went without an answer, and this one it
      // never answered: rather the late answer to the former, and a voltage
      // measured would be taken for the setpoint. Asked again in its next turn
      const bool doubtful = m_missedKnown && asked.isValid() && asked.terminal == 0 && asked.step != errorStep() && !m_answered.contains(asked.query);
      if (std::exchange(m_silent, 0) >= kSilentAnswers)
        m_started = false;   // it was off: as after connecting
      else
        // one the device does not know is missed alone; several in a row: it
        // was away. A question given up too soon is worse than a wait: a slow
        // device's answer then comes behind the short one and is taken for the
        // next question's, and so on with all that follow (R36-09). Several
        // it never answered yet are like one it does not know: it was there,
        // and their waits together would pass for a silence (R36-12)
        for (const QByteArray &query : std::as_const(m_missedNow))
          m_unanswered[query] += m_missedInRow > 1 && m_missedKnown ? 1 : kMissedAlone;
      m_missedNow.clear();
      m_missedInRow = 0;
      m_missedKnown = false;
      if (doubtful)
      {
        m_lastQueuedAnswer = true;
        continue;
      }
      m_unanswered.remove(asked.query);
      if (asked.isValid())
        m_answered.insert(asked.query);
      if (asked.terminal != 0)
      {
        // the terminal's: no reading, not for the controls
        m_lastQueuedAnswer = true;
        Q_EMIT terminalAnswer(asked.terminal, lines[i].toLatin1());
        continue;
      }
      if (asked.step == errorStep())
      {
        if (readError(lines[i]))
        {
          m_lastQueuedAnswer = true;
          continue;
        }
        // a reading that came late: the answer is still to come
        m_pending = std::exchange(asked, Asked());
      }
      checkCommand(asked);
      if (asked.isValid())
      {
        m_lastQueuedAnswer = asked.step >= m_plan.size() || m_plan[asked.step].control;
        Q_EMIT answerReceived(asked.query, lines[i]);
      }
    }
    if (auto r = parseAnswer(asked, lines[i], id))
      reading = std::move(r);
  }
  return reading;
}

void DecoderScpi::queueQuery(const QByteArray &query, const QByteArray &before, int settleMs)
{
  if (query.isEmpty())
    return;
  QMutexLocker lock(&m_queueMutex);
  m_queries.enqueue({ query, before, 0, settleMs, before });
}

bool DecoderScpi::pressKey(const QString &key)
{
  const QByteArray command = keyRequest(key);
  if (command.isEmpty())
    return false;
  queueQuery(keyReadBack(), command, keySettleMs(key));
  return true;
}

QByteArray DecoderScpi::functionCommand(const QString &key)
{
  static const QHash<QString, QByteArray> commands = {
    { "dcv", "CONF:VOLT:DC" }, { "acv", "CONF:VOLT:AC" }, { "dca", "CONF:CURR:DC" }, { "aca", "CONF:CURR:AC" },
    { "ohm", "CONF:RES" },     { "cont", "CONF:CONT" },   { "diode", "CONF:DIOD" },  { "cap", "CONF:CAP" },
    { "freq", "CONF:FREQ" },   { "temp", "CONF:TEMP" },
  };
  return commands.value(key);
}

void DecoderScpi::queueTerminal(const QByteArray &line, quint64 tag)
{
  const QByteArray text = line.trimmed();
  if (text.isEmpty() || tag == 0)
    return;
  QMutexLocker lock(&m_queueMutex);
  if (Scpi::isQuery(text))
    m_queries.enqueue({ text, QByteArray(), tag });
  else
    m_queries.enqueue({ QByteArrayLiteral("*OPC?"), text, tag });
}

void DecoderScpi::queueUrgent(const QByteArray &query, const QByteArray &command, bool dropCommands)
{
  QMutexLocker lock(&m_queueMutex);
  if (!dropCommands && letsReadBacksGo(query, command))
    return;
  const bool again = m_offs.contains(command);
  m_offs[command] = 0;
  if (!m_urgent.contains(command))
    m_urgent << command;
  // a read-back that waits already keeps its place, also over an output that
  // never goes off and is asked again and again
  const bool on = std::any_of(m_queries.cbegin(), m_queries.cend(), [&](const Queued &q) { return q.query == query && !q.before.isEmpty(); });
  if (!dropCommands && !on
      && std::any_of(m_queries.cbegin(), m_queries.cend(), [&](const Queued &q) { return isOffReadBack(q) && q.command == command; }))
    return;
  m_queries.removeIf([&](const Queued &q) { return q.terminal == 0 && (q.query == query || (dropCommands && !q.before.isEmpty())); });
  // the read-back of a repetition behind those of the other offs: theirs
  // would never get their turn
  qsizetype at = 0;
  while (again && at < m_queries.size() && isOffReadBack(m_queries[at]))
    ++at;
  m_queries.insert(at, { query, QByteArray(), 0, 0, command });
}

bool DecoderScpi::letsReadBacksGo(const QByteArray &query, const QByteArray &command)
{
  if (m_urgent.contains(command))
    return false;
  // an "on" that waits must go: not now
  if (std::any_of(m_queries.cbegin(), m_queries.cend(), [&](const Queued &q) { return q.query == query && !q.before.isEmpty(); }))
    return false;
  const bool pending = m_pending && m_offs.contains(m_pending->command);
  const bool own = (pending && m_pending->command == command)
                   || std::any_of(m_queries.cbegin(), m_queries.cend(), [&](const Queued &q) { return isOffReadBack(q) && q.command == command; });
  const auto waiting = std::count_if(m_queries.cbegin(), m_queries.cend(), &DecoderScpi::isOffReadBack) + (pending ? 1 : 0);
  if (!own || m_offs.value(command) >= waiting)
    return false;
  ++m_offs[command];
  return true;
}

QByteArray DecoderScpi::urgentRequest() const
{
  QMutexLocker lock(&m_queueMutex);
  QByteArray out;
  for (const QByteArray &command : std::as_const(m_urgent))
    out += command + m_terminator;
  m_urgent.clear();
  return out;
}

void DecoderScpi::connectionClosed()
{
  QMutexLocker lock(&m_queueMutex);
  // the terminal's lines go too, and it hears so
  QList<quint64> lost;
  if (m_pending && m_pending->terminal)
    lost << m_pending->terminal;
  for (const Queued &q : std::as_const(m_queries))
    if (q.terminal)
      lost << q.terminal;
  m_queries.clear();
  m_urgent.clear();
  m_offs.clear();
  m_pending.reset();
  m_held.reset();
  m_errorCheck.reset();
  m_drain = Drain::WhenIdle;
  m_errorsSilent = false;
  m_queuedWaits = 0;
  m_silent = 0;
  m_late = 0;
  m_missedNow.clear();
  m_missedInRow = 0;
  m_missedKnown = false;
  m_unanswered.clear();
  m_answered.clear();
  m_started = false;
  lock.unlock();
  for (quint64 tag : std::as_const(lost))
    Q_EMIT terminalNoAnswer(tag);
}

bool DecoderScpi::requestWaits() const
{
  if (m_held || m_pending)
    return false;
  if (m_errorCheck || m_soon >= 0)
    return true;
  QMutexLocker lock(&m_queueMutex);
  return !m_queries.isEmpty();
}

QByteArray DecoderScpi::pollRequest() const
{
  if (m_held)
    return {};   // its command settles, followUp() is next
  // A queued write/query (e.g. VOLT 1.00 followed by VOLT?) keeps its
  // pairing until the reply arrives: replacing m_pending would make a late
  // reply look like the next measurement. One tick is skipped before the
  // query (never the write) goes again, so a reply still on its way is not
  // asked for twice; after kQueuedRetries the query is dropped and the
  // measurements go on.
  if (m_pending && m_pending->step >= m_plan.size())
  {
    ++m_missed;
    ++m_missedInRow;
    m_missedKnown |= m_answered.contains(m_pending->query) && !neverAnswered(m_pending->query);
    if (++m_queuedWaits % 2 == 1)
      return {};
    // one only read and never answered yet, perhaps not known: it has the time
    // of the plan's. Whoever needs it asks again, and three waits for it are a
    // silence in which the connection counts as lost (R36-12)
    const bool unknown = m_pending->step == m_plan.size() && m_pending->terminal == 0 && m_pending->command.isEmpty()
                         && !m_answered.contains(m_pending->query);
    if (!unknown && m_queuedWaits / 2 <= kQueuedRetries)
    {
      ++m_late;   // both may be answered
      m_lineNoFrame = false;
      return m_pending->query + m_terminator;
    }
    ++m_late;
    if (unknown)
      m_missedNow << m_pending->query;
    giveUpQueued();
  }
  if (m_pending)
  {
    ++m_missed;
    ++m_missedInRow;
    m_missedKnown |= m_answered.contains(m_pending->query) && !neverAnswered(m_pending->query);
    ++m_silent;
    if (answerWaitMs() > 0)
      ++m_late;
    if (!m_lineNoFrame && m_silent < kSilentAnswers)
      m_missedNow << m_pending->query;
    // a question the device does not know leaves an entry of its own
    if (m_drain == Drain::None)
      m_drain = Drain::BeforeCommand;
  }

  if (m_errorCheck)
    return askError();

  if (!std::exchange(m_started, true))
    queueStart();

  Queued queued;
  {
    QMutexLocker lock(&m_queueMutex);
    if (!m_queries.isEmpty() && !(errorsAsked() && m_drain != Drain::None && !m_queries.head().command.isEmpty()))
      queued = m_queries.dequeue();
    else if (errorsAsked() && (!m_queries.isEmpty() || (m_drain == Drain::WhenIdle && !m_plan.isEmpty() && m_step >= m_plan.size())))
      m_errorCheck = ErrorCheck();
  }
  if (m_errorCheck)
  {
    m_drain = Drain::None;
    return askError();
  }
  if (!queued.query.isEmpty())
  {
    m_queuedWaits = 0;
    if (queued.terminal != 0)
      m_drain = Drain::BeforeCommand;   // its errors are the terminal's
    return ask({ int(m_plan.size()), 0, queued.query, queued.terminal, queued.command }, queued.before, queued.settleMs);
  }
  // a plan without steps (ScpiCapture, a ScpiCustom without its file): only what was queued
  if (m_plan.isEmpty())
  {
    m_pending.reset();
    return {};
  }

  const Asked asked = next();
  const Step &s = m_plan[asked.step];
  return ask(asked, withChannel(s.before, asked.channel), s.settleMs);
}

void DecoderScpi::giveUpQueued() const
{
  // pollRequest() is const for FrameReader; the signal changes nothing here
  if (const quint64 tag = m_pending->terminal)
    Q_EMIT const_cast<DecoderScpi *>(this)->terminalNoAnswer(tag);
  if (m_pending->step == errorStep())
  {
    m_errorsSilent = true;
    m_errorCheck.reset();
  }
  else
    checkCommand(*m_pending);
  m_pending.reset();
}

void DecoderScpi::queueStart() const
{
  const QByteArrayList commands = startCommands();
  if (commands.isEmpty())
    return;
  const QByteArray lines = commands.join(m_terminator);
  QMutexLocker lock(&m_queueMutex);
  m_queries.prepend({ keyReadBack(), lines, 0, startSettleMs(), lines });
}

void DecoderScpi::checkCommand(const Asked &asked) const
{
  if (!asked.command.isEmpty() && errorsAsked())
    m_errorCheck = ErrorCheck { asked.query };
}

QByteArray DecoderScpi::askError() const
{
  m_queuedWaits = 0;
  return ask({ errorStep(), 0, QByteArrayLiteral("SYST:ERR?") }, {}, 0);
}

bool DecoderScpi::readError(const QString &line)
{
  // -113,"Undefined header"; a number first, so a reading or a function
  // ("RES +1.0E+03,+1.0E-03") is none
  bool isCode = false;
  const QStringList items = Scpi::list(line);
  if (items.size() > 1)
    items.first().trimmed().toInt(&isCode);
  if (!isCode)
    return false;
  if (!m_errorCheck)
    return true;
  const Scpi::Error error = Scpi::error(line);
  if (error.isError() && !m_errorCheck->query.isEmpty())
    // the first entry is the reason, the rest only read
    Q_EMIT commandRefused(std::exchange(m_errorCheck->query, QByteArray()), error.message);
  if (!error.isError())
    m_errorCheck.reset();
  else if (--m_errorCheck->left <= 0)
    m_errorCheck.reset();
  return true;
}

QByteArray DecoderScpi::ask(const Asked &asked, const QByteArray &before, int settleMs) const
{
  if (!before.isEmpty() && settleMs > 0)
  {
    // the question counts as asked only once it goes: an answer that comes
    // meanwhile belongs to the one before
    m_held = Held { asked, settleMs };
    return before + m_terminator;
  }
  m_pending = asked;
  m_lineNoFrame = false;
  return (before.isEmpty() ? QByteArray() : before + m_terminator) + asked.query + m_terminator;
}

QByteArray DecoderScpi::followUp() const
{
  if (!m_held)
    return {};
  m_pending = m_held->asked;
  m_lineNoFrame = false;
  m_held.reset();
  return m_pending->query + m_terminator;
}

DecoderScpi::Asked DecoderScpi::next() const
{
  const int channels = qMax(1, planChannels());
  if (m_soon >= 0 && m_soon < m_plan.size())
  {
    const int step = std::exchange(m_soon, -1);
    const int ch = m_plan[step].perChannel ? 1 : 0;
    return { step, ch, withChannel(m_plan[step].query, ch) };
  }
  // at most every step of every channel once in each round until one is due
  int longest = 1;
  for (const Step &s : m_plan)
    longest = qMax(longest, s.every);
  for (int tries = int(m_plan.size()) * channels * longest; tries >= 0; --tries)
  {
    if (m_step >= m_plan.size())
    {
      m_step = 0;
      m_channel = 1;
      ++m_round;
    }
    const Step &s = m_plan[m_step];
    const int ch = s.perChannel ? qMin(m_channel, channels) : 0;
    const bool due = s.every <= 1 || m_round % s.every == 0;
    const Asked asked { int(m_step), ch, withChannel(s.query, ch) };
    if (s.perChannel && m_channel < channels)
      ++m_channel;
    else
    {
      m_channel = 1;
      ++m_step;
    }
    if (due)
      return asked;
  }
  return { 0, 0, m_plan[0].query };   // not reached: a step asked every round is there (constructor)
}

QByteArray DecoderScpi::withChannel(const QByteArray &text, int ch)
{
  if (ch <= 0)
    return text;
  QByteArray out = text;
  return out.replace("{ch}", QByteArray::number(ch));
}

DmmDecoder::DmmResponse DecoderScpi::reading(const Scpi::Number &n, const Scpi::Function &f, int id)
{
  DmmResponse result;
  DmmChannel &main = result.main();
  main.id = id;
  main.special = f.special;
  if (n.kind == Scpi::Number::Kind::Overload)
  {
    main.val = n.negative() ? QStringLiteral("-OL") : QStringLiteral("OL");
    main.unit = f.unit;
    main.dval = 0;
    return result;
  }
  main.dval = n.value;
  // temperatures and percentages without a prefix, a diode in volts as
  // the meter shows it
  if (f.unit == "C" || f.unit == "dF" || f.unit == "%" || f.special == "DI")
  {
    main.val = QString::number(n.value, 'f', f.special == "DI" ? 3 : 2);
    main.unit = f.unit;
    return result;
  }
  QString prefix;
  main.val = SiPrefix::format(n.value, &prefix);
  main.unit = prefix + f.unit;
  return result;
}
