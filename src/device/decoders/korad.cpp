// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/korad.h"

#include <QMutexLocker>

#include <cmath>

#include "core/siprefix.h"

// From libsigrok korad-kaxxxxp (api.c); no device tried here, hence the "*".
// 9600 8N1; three values: U, I, P.
static const bool registered = []() {
  DmmDecoder::addConfig({"Korad", "KA3005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KD3005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Korad", "KD6005P *", "", 9600, FrameFormat::Korad, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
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
  const QString m = model.toUpper();
  voltageMax = m.contains(QLatin1String("6005")) || m.contains(QLatin1String("72-2550")) ? 60 : 30;
  currentMax = m.contains(QLatin1String("72-2535")) || m.contains(QLatin1String("72-2550"))
                   || m.contains(QLatin1String("72-2705"))
                 ? 3
                 : 5;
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

QByteArray DecoderKorad::pollRequest() const
{
  QMutexLocker lock(&m_mutex);
  // a queued command goes out alone, its read-back on the next tick: the
  // supply needs its time for each
  if (!m_queued.isEmpty())
  {
    auto &[query, before] = m_queued.head();
    if (!before.isEmpty())
    {
      const QByteArray command = before;
      before.clear();
      m_asked.clear();
      return command;
    }
    m_asked = m_queued.dequeue().first;
    m_askedQueued = true;
    return m_asked;
  }
  const int steps = m_round % kSetpointRounds == 0 ? kAllSteps : kMeasuredSteps;
  m_asked = kRound[m_step];
  m_askedQueued = false;
  if (++m_step >= steps)
  {
    m_step = 0;
    ++m_round;
  }
  return m_asked;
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
  if (asked.isEmpty() || data.isEmpty())
    return std::nullopt;

  if (asked == "STATUS?")
  {
    const auto status = uint8_t(data[0]);
    const bool output = status & 0x40;
    Q_EMIT powerStatus(output, output ? ((status & 0x01) ? 1 : 2) : 0);
    if (queued)
      Q_EMIT answerReceived(asked, QString::number(status));
    if (!m_haveVoltage || !m_haveCurrent)
      return std::nullopt;
    m_haveVoltage = m_haveCurrent = false;
    m_lastQueuedAnswer = false;

    struct Column
    {
      Value id;
      double value;
      int decimals;
      const char *unit;
      QString name;
    };
    const Column columns[] = { { Voltage, m_voltage, 2, "V", tr("Voltage") },
                               { Current, m_current, 3, "A", tr("Current") },
                               { Power, m_voltage * m_current, 3, "W", tr("Power") } };
    DmmResponse result;
    result.channels.clear();   // filled below: never empty
    for (const Column &column : columns)
    {
      DmmChannel c;
      c.id = column.id;
      c.dval = column.value;
      c.val = SiPrefix::withoutLeadingZeros(QString::number(column.value, 'f', column.decimals));
      c.unit = QString::fromLatin1(column.unit);
      c.special = QStringLiteral("DC");
      c.name = column.name;
      result.channels.append(c);
    }
    return result;
  }

  double v = 0;
  if (!value(data, v))
    return std::nullopt;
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
