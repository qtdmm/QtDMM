// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/jds6600.h"

#include <QRegularExpression>

#include <cmath>

#include "core/siprefix.h"

// From libsigrok juntek-jds6600; no device tried here, hence the "*".
// 115200 8N1; CH1/CH2 frequency and amplitude.
static const bool registered = []() {
  DmmDecoder::addConfig({"Juntek", "JDS6600 *", "", 115200, FrameFormat::JDS6600, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  return true;
}();

DecoderJDS6600::DecoderJDS6600(FrameFormat::DataFormat df)
  : DecoderScpi(df, { { ":r23=0." }, { ":r25=0." }, { ":r24=0." }, { ":r26=0." } }, QByteArrayLiteral("\r\n"))
{
  m_name = "JDS6600";
}

std::optional<DmmDecoder::DmmResponse> DecoderJDS6600::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(asked);   // the answer names its register
  Q_UNUSED(id);
  static const QRegularExpression re(QStringLiteral("^:r(2[3-6])=([0-9]+)(?:,([0-4]))?\\.?$"));
  const QRegularExpressionMatch m = re.match(line.trimmed());
  if (!m.hasMatch())
    return std::nullopt;
  const int reg = m.captured(1).toInt();
  const bool frequency = reg <= 24;
  const int channel = frequency ? reg - 22 : reg - 24;
  double value = m.captured(2).toDouble();
  if (frequency)
  {
    // centi-hertz, then the scale: 0-2 Hz, 3 mHz, 4 µHz
    static const double scales[] = { 1, 1, 1, 1e-3, 1e-6 };
    value = value / 100.0 * scales[m.captured(3).isEmpty() ? 0 : m.captured(3).toInt()];
  }
  else
    value /= 1000.0;   // mV

  DmmResponse result;
  DmmChannel &main = result.main();
  main.id = (channel - 1) * 2 + (frequency ? 0 : 1);
  main.name = frequency ? tr("CH%1 Frequency").arg(channel) : tr("CH%1 Amplitude").arg(channel);
  const QString base = frequency ? QStringLiteral("Hz") : QStringLiteral("V");
  QString prefix;
  main.val = SiPrefix::format(value, base, &prefix);
  main.unit = prefix + base;
  main.special = frequency ? QString() : QStringLiteral("Vpp");   // r25/r26: mVpp, as the SDS says it
  main.dval = value;
  return result;
}
