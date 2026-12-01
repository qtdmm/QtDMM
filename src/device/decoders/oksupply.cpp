// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/oksupply.h"

#include <algorithm>

#include <cmath>

#include "core/siprefix.h"

// From libsigrok manson-hcs-3xxx and motech-lps-30x and HKJ's TestController
// (Manson HCS-3404.txt); no device tried here, hence the "*".
static const bool registered = []() {
  // Manson: 9600 8N1; U, I, P
  DmmDecoder::addConfig({"Manson", "HCS-3100 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3102 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3104 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3150 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3200 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3202 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3204 *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3300-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3302-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3304-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3400-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3402-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3404-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3600-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3602-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Manson", "HCS-3604-USB *", "", 9600, FrameFormat::Manson, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 3});
  // Motech: 2400 8N1, DTR and RTS on; U, I, P, two channels U and I each (channel 3 of the
  // LPS-304/305 is a fixed 5 V / 3.3 V output without a measurement)
  DmmDecoder::addConfig({"Motech", "LPS-301 *", "", 2400, FrameFormat::Motech, 8, 1, 1, 0, 4000, 0, 1, 1, "", "", 3});
  DmmDecoder::addConfig({"Motech", "LPS-302 *", "", 2400, FrameFormat::Motech, 8, 1, 1, 0, 4000, 0, 1, 1, "", "", 3});
  DmmDecoder::addConfig({"Motech", "LPS-303 *", "", 2400, FrameFormat::Motech, 8, 1, 1, 0, 4000, 0, 1, 1, "", "", 3});
  DmmDecoder::addConfig({"Motech", "LPS-304 *", "", 2400, FrameFormat::Motech, 8, 1, 1, 0, 4000, 0, 1, 1, "", "", 6});
  DmmDecoder::addConfig({"Motech", "LPS-305 *", "", 2400, FrameFormat::Motech, 8, 1, 1, 0, 4000, 0, 1, 1, "", "", 6});
  return true;
}();

namespace
{
const QByteArray kMotechOne[] = { QByteArrayLiteral("VOUT1"), QByteArrayLiteral("IOUT1"), QByteArrayLiteral("STATUS") };
const QByteArray kMotechTwo[] = { QByteArrayLiteral("VOUT1"), QByteArrayLiteral("IOUT1"), QByteArrayLiteral("VOUT2"),
                                  QByteArrayLiteral("IOUT2"), QByteArrayLiteral("STATUS") };

// the answer's first line that is not "OK"; empty: none (a bare OK)
QByteArray answerLine(const QByteArray &data)
{
  for (const QByteArray &line : data.split('\r'))
  {
    const QByteArray l = line.trimmed();
    if (!l.isEmpty() && l != "OK")
      return l;
  }
  return {};
}
}   // namespace

DecoderOkSupply::DecoderOkSupply(FrameFormat::DataFormat df)
  : DmmDecoder(df)
{
  m_name = df == FrameFormat::Manson ? "Manson" : "Motech";
}

int DecoderOkSupply::motechChannels(const QString &model)
{
  return model.contains(QLatin1String("304")) || model.contains(QLatin1String("305")) ? 2 : 1;
}

bool DecoderOkSupply::checkFormat(const char *data, size_t idx)
{
  // "OK" and the line end; the Motech's LF after CR starts the next frame
  // and is trimmed there
  return ringByte(data, idx, 0) == '\r' && ringByte(data, idx, 1) == 'K' && ringByte(data, idx, 2) == 'O';
}

QByteArray DecoderOkSupply::pollRequest() const
{
  if (m_type == FrameFormat::Manson)
  {
    m_asked = QByteArrayLiteral("GETD");
    return m_asked + '\r';
  }
  const bool two = m_channels == 2;
  const int steps = two ? int(std::size(kMotechTwo)) : int(std::size(kMotechOne));
  if (m_step >= steps)
    m_step = 0;
  m_asked = two ? kMotechTwo[m_step] : kMotechOne[m_step];
  ++m_step;
  return m_asked + "\r\n";
}

std::optional<DmmDecoder::DmmResponse> DecoderOkSupply::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  const QByteArray asked = m_asked;
  m_asked.clear();
  m_partial = true;
  const QByteArray line = answerLine(data);
  if (line.isEmpty())
    return std::nullopt;

  if (m_type == FrameFormat::Manson)
  {
    // VVVVCCCCM: 10 mV, 10 mA, mode
    bool okU = false, okI = false;
    const double u = line.left(4).toInt(&okU) / 100.0;
    const double i = line.mid(4, 4).toInt(&okI) / 100.0;
    if (line.size() < 9 || !okU || !okI)
      return std::nullopt;
    m_values[0] = u;
    m_values[1] = i;
    m_partial = false;
    return reading();
  }

  bool ok = false;
  const double v = line.toDouble(&ok);
  if (!ok || !std::isfinite(v))
    return std::nullopt;
  if (asked == "VOUT1")
    m_values[0] = v;
  else if (asked == "IOUT1")
    m_values[1] = v;
  else if (asked == "VOUT2")
    m_values[2] = v;
  else if (asked == "IOUT2")
    m_values[3] = v;
  else if (asked == "STATUS")
  {
    m_partial = false;
    return reading();
  }
  return std::nullopt;
}

std::optional<DmmDecoder::DmmResponse> DecoderOkSupply::reading() const
{
  const int channels = m_channels;
  DmmResponse result;
  result.channels.clear();   // filled below: never empty
  for (int ch = 0; ch < channels; ++ch)
  {
    const double u = m_values[2 * ch], i = m_values[2 * ch + 1];
    const QString suffix = channels > 1 ? QStringLiteral(" %1").arg(ch + 1) : QString();
    struct Column
    {
      int id;
      double value;
      int decimals;
      const char *unit;
      QString name;
    };
    // one channel: U, I, P; two: U1 I1 U2 I2, then P1 P2 (ids 4 5, so
    // U2 and I2 kept theirs from when four values were the limit)
    const int base = channels > 1 ? 2 * ch : 0;
    const Column all[] = { { base + Voltage, u, 2, "V", tr("Voltage") + suffix },
                           { base + Current, i, m_type == FrameFormat::Manson ? 2 : 3, "A", tr("Current") + suffix },
                           { channels > 1 ? 2 * channels + ch : int(Power), u * i, 3, "W", tr("Power") + suffix } };
    for (int k = 0; k < 3; ++k)
    {
      const Column &column = all[k];
      DmmChannel c;
      c.id = column.id;
      c.dval = column.value;
      c.val = SiPrefix::withoutLeadingZeros(QString::number(column.value, 'f', column.decimals));
      c.unit = QString::fromLatin1(column.unit);
      c.special = QStringLiteral("DC");
      c.name = column.name;
      result.channels.append(c);
    }
  }
  // in the order of their ids: P1 P2 after U2 I2
  std::sort(result.channels.begin(), result.channels.end(), [](const DmmChannel &a, const DmmChannel &b) { return a.id < b.id; });
  return result;
}
