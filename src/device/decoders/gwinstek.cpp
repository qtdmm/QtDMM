// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/gwinstek.h"

#include <QRegularExpression>

#include <cmath>

#include "core/siprefix.h"
#include "device/scpi/scpi.h"

// From libsigrok gwinstek-gpd and gwinstek-psp and HKJ's TestController
// (GWInstek GPD-3303S*.txt); no device tried here, hence the "*".
static const bool registered = []() {
  // GPD: 9600 8N1 (57600, 115200 settable on the supply); U1, I1, U2, I2
  DmmDecoder::addConfig({"GW Instek", "GPD-2303S *", "", 9600, FrameFormat::GwInstekGPD, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"GW Instek", "GPD-3303S *", "", 9600, FrameFormat::GwInstekGPD, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 6});
  // PSP: 2400 8N1; U, I, P
  DmmDecoder::addConfig({"GW Instek", "PSP-405 *", "", 2400, FrameFormat::GwInstekPSP, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"GW Instek", "PSP-603 *", "", 2400, FrameFormat::GwInstekPSP, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"GW Instek", "PSP-2010 *", "", 2400, FrameFormat::GwInstekPSP, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 3});
  return true;
}();

namespace
{
struct Column
{
  int id;
  double value;
  int decimals;
  const char *unit;
  QString name;
};

DmmDecoder::DmmResponse response(const QList<Column> &columns)
{
  DmmDecoder::DmmResponse result;
  result.channels.clear();   // filled below: never empty
  for (const Column &column : columns)
  {
    DmmDecoder::DmmChannel c;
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
}   // namespace

QList<DecoderScpi::Step> DecoderGwInstek::stepsFor(FrameFormat::DataFormat df)
{
  if (df == FrameFormat::GwInstekPSP)
    return { { "L" } };
  // the first three give no reading: control steps, no error shown
  return { { "VOUT1?", {}, 0, 1, false, true },
           { "IOUT1?", {}, 0, 1, false, true },
           { "VOUT2?", {}, 0, 1, false, true },
           { "IOUT2?" } };
}

DecoderGwInstek::DecoderGwInstek(FrameFormat::DataFormat df)
  : DecoderScpi(df, stepsFor(df), df == FrameFormat::GwInstekPSP ? QByteArrayLiteral("\r\n") : QByteArrayLiteral("\n"))
{
  m_name = "GW Instek";
}

std::optional<DmmDecoder::DmmResponse> DecoderGwInstek::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  if (m_type == FrameFormat::GwInstekPSP)
    return decodePsp(line);

  // "12.000V", "0.500A": the number, the unit after it
  const Scpi::Number n = Scpi::number(line);
  if (!asked.isValid() || !n.isValue() || asked.step > 3)
    return std::nullopt;
  m_values[asked.step] = n.value;   // the steps in the order of m_values
  if (asked.step != 3)
    return std::nullopt;   // the reading with IOUT2?, the last answer of the round
  return response({ { 0, m_values[0], 3, "V", tr("Voltage") + " 1" },
                    { 1, m_values[1], 3, "A", tr("Current") + " 1" },
                    { 2, m_values[2], 3, "V", tr("Voltage") + " 2" },
                    { 3, m_values[3], 3, "A", tr("Current") + " 2" },
                    // the powers after them: U2, I2 keep their ids
                    { 4, m_values[0] * m_values[1], 3, "W", tr("Power") + " 1" },
                    { 5, m_values[2] * m_values[3], 3, "W", tr("Power") + " 2" } });
}

std::optional<DmmDecoder::DmmResponse> DecoderGwInstek::decodePsp(const QString &line)
{
  static const QRegularExpression re(QStringLiteral("^V([0-9.]+)A([0-9.]+)W([0-9.]+)U([0-9]+)I([0-9.]+)"));
  const QRegularExpressionMatch m = re.match(line);
  if (!m.hasMatch() || line.size() < 33)
    return std::nullopt;
  const bool output = line.at(31) == QLatin1Char('1');
  const double u = output ? m.captured(1).toDouble() : 0;
  const double i = m.captured(2).toDouble();
  const double p = m.captured(3).toDouble();
  auto result = response({ { 0, u, 2, "V", tr("Voltage") }, { 1, i, 3, "A", tr("Current") }, { 2, p, 1, "W", tr("Power") } });
  if (line.at(32) == QLatin1Char('1'))
    result.error = QStringLiteral("OTP");
  return result;
}
