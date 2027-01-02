// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/korad.h"

#include <QMutexLocker>

#include <algorithm>
#include <cmath>

#include "core/siprefix.h"

// From libsigrok korad-kaxxxxp (api.c); no device tried here, hence the "*".
// 9600 8N1; three values: U, I, P.
static const bool registered = []() {
  DmmDecoder::addConfig({"Korad", "KA3005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KD3005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KD6005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  // from HKJ's TestController (Korad KAxxxxP.txt, 30.11.2026)
  DmmDecoder::addConfig({"Korad", "KA3003P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KA3010P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KA6002P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KA6003P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KA6005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"RND", "320-KA3005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"RND", "320-KD3005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Stamos Soldering", "S-LS-31 *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Tenma", "72-2535 *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Tenma", "72-2540 *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Tenma", "72-2550 *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Tenma", "72-2705 *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Tenma", "72-2710 *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Velleman", "LABPS3005D *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Velleman", "PS3005D *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  return true;
}();

namespace
{
const QByteArray kRound[] = { QByteArrayLiteral("VOUT1?"), QByteArrayLiteral("IOUT1?"), QByteArrayLiteral("STATUS?"),
                              QByteArrayLiteral("VSET1?"), QByteArrayLiteral("ISET1?") };
const QByteArray kStatus = kRound[2];
constexpr int kMeasuredSteps = 3;
constexpr int kAllSteps = 5;

// the 5 characters of a value; a sixth byte (ISET1?) and stray ones dropped
bool value(const QByteArray &data, double &out)
{
  bool ok = false;
  out = QString::fromLatin1(data.left(5)).trimmed().toDouble(&ok);
  return ok && std::isfinite(out);
}
}   // namespace

DecoderKorad::DecoderKorad(FrameFormat::DataFormat df)
  : DmmDecoder(df)
{
  m_name = "Korad";
}

void DecoderKorad::ranges(const QString &model, double &voltageMax, double &currentMax)
{
  // the model's volts and amps: KA3005P 30 V 5 A, KA6002P 60 V 2 A,
  // KA3010P 30 V 10 A; the Tenmas by their numbers
  struct Range
  {
    const char *model;
    double volts, amps;
  };
  static const Range kRanges[] = {
    { "3003P", 30, 3 }, { "3005P", 30, 5 }, { "3010P", 30, 10 }, { "6002P", 60, 2 }, { "6003P", 60, 3 },
    { "6005P", 60, 5 }, { "S-LS-31", 30, 5 }, { "72-2535", 30, 3 }, { "72-2540", 30, 5 }, { "72-2550", 60, 3 },
    { "72-2705", 30, 3 }, { "72-2710", 30, 5 },
  };
  voltageMax = 30;
  currentMax = 5;
  const QString m = model.toUpper();
  for (const Range &r : kRanges)
    if (m.contains(QLatin1String(r.model)))
    {
      voltageMax = r.volts;
      currentMax = r.amps;
      return;
    }
}

bool DecoderKorad::checkFormat(const char *data, size_t idx)
{
  // not used: frames are cut by the pause (frameGapMs())
  Q_UNUSED(data);
  Q_UNUSED(idx);
  return false;
}

void DecoderKorad::queueQuery(const QByteArray &query, const QByteArray &before)
{
  QMutexLocker lock(&m_mutex);
  m_queued.enqueue({ query, before });
}

void DecoderKorad::queueUrgent(const QByteArray &query, const QByteArray &command, bool dropCommands)
{
  QMutexLocker lock(&m_mutex);
  // a value from after the off, for its status; a repetition does not start over
  if (std::none_of(m_queued.cbegin(), m_queued.cend(), [&](const auto &q) { return q.first == query && q.second.isEmpty(); }))
    m_heard = false;
  m_queued.removeIf([&](const QPair<QByteArray, QByteArray> &q) { return q.first == query || (dropCommands && !q.second.isEmpty()); });
  m_queued.prepend({ query, QByteArray() });
  m_urgent = command;   // one channel: one output
}

QByteArray DecoderKorad::urgentRequest() const
{
  QMutexLocker lock(&m_mutex);
  return std::exchange(m_urgent, QByteArray());
}

int DecoderKorad::answerWaitMs() const
{
  QMutexLocker lock(&m_mutex);
  return m_asked.isEmpty() ? 0 : kAnswerWaitMs;
}

void DecoderKorad::connectionClosed()
{
  QMutexLocker lock(&m_mutex);
  m_queued.clear();
  m_urgent.clear();
  m_asked.clear();
  m_heard = m_valueFirst = m_haveVoltage = m_haveCurrent = false;
}

QByteArray DecoderKorad::pollRequest() const
{
  QMutexLocker lock(&m_mutex);
  if (!m_asked.isEmpty())
    m_heard = m_haveVoltage = m_haveCurrent = false;   // no answer: a value from before a silence is no reading after it
  while (true)
  {
    const bool queued = !m_queued.isEmpty();
    // a queued command goes out alone, its read-back on the next tick: the
    // supply needs its time for each
    if (queued && !m_queued.head().second.isEmpty())
    {
      m_asked.clear();
      return std::exchange(m_queued.head().second, QByteArray());
    }
    const QByteArray next = queued ? m_queued.head().first : kRound[m_step];
    const bool status = next == kStatus;
    // the status is one byte, any noise looks like it: it is asked right
    // behind a value that came, and else left out
    if (status && !m_heard && !std::exchange(m_valueFirst, true))
    {
      m_asked = kRound[0];
      m_askedQueued = false;
      return m_asked;
    }
    const bool leftOut = status && !m_heard;
    m_valueFirst = false;
    if (queued)
      m_queued.dequeue();
    else if (++m_step >= (m_round % kSetpointRounds == 0 ? kAllSteps : kMeasuredSteps))
    {
      m_step = 0;
      ++m_round;
    }
    if (leftOut)
      continue;
    m_heard = false;
    m_asked = next;
    m_askedQueued = queued;
    return m_asked;
  }
}

std::optional<DmmDecoder::DmmResponse> DecoderKorad::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  QByteArray asked;
  bool queued = false;
  {
    QMutexLocker lock(&m_mutex);
    asked = m_asked;
    queued = m_askedQueued;
    m_asked.clear();
  }
  m_lastQueuedAnswer = true;
  m_toldStatus = false;
  if (asked.isEmpty() || data.isEmpty())
    return std::nullopt;

  // a value is 5 characters, the status one byte: an answer that comes too
  // late is the one before's, and "05.00" would read as the output off
  constexpr int kValueSize = 5;
  if ((asked == kStatus) == (data.size() >= kValueSize))
    return std::nullopt;

  if (asked == kStatus)
  {
    const auto status = uint8_t(data[0]);
    const bool output = status & 0x40;
    m_toldStatus = true;
    Q_EMIT powerStatus(output, output ? ((status & 0x01) ? 1 : 2) : 0);
    if (queued)
      Q_EMIT answerReceived(asked, QString::number(status));
    if (!m_haveVoltage || !m_haveCurrent)
      return std::nullopt;
    m_haveVoltage = m_haveCurrent = false;
    m_lastQueuedAnswer = false;

    DmmResponse result;
    result.channels.clear();   // filled below: never empty
    addDcColumns(result, { { Voltage, m_voltage, 2, "V", tr("Voltage") },
                           { Current, m_current, 3, "A", tr("Current") },
                           { Power, m_voltage * m_current, 3, "W", tr("Power") } });
    return result;
  }

  double v = 0;
  if (!value(data, v))
    return std::nullopt;
  {
    QMutexLocker lock(&m_mutex);
    m_heard = true;
  }
  if (asked == "VOUT1?" && !queued)
  {
    m_voltage = v;
    m_haveVoltage = true;
  }
  else if (asked == "IOUT1?" && !queued)
  {
    m_current = v;
    m_haveCurrent = true;
  }
  else
    Q_EMIT answerReceived(asked, QString::fromLatin1(data.left(5)));
  return std::nullopt;
}
