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
  : DecoderScpi(df, { { question(Frequency) }, { question(Amplitude) }, { question(Frequency + 1) }, { question(Amplitude + 1) } }, QByteArrayLiteral("\r\n"))
{
  m_name = "JDS6600";
  QList<Step> steps = plan();
  auto now = [&steps](int reg, int every) { steps << Step { .query = question(reg), .every = every, .control = true }; };
  now(Outputs, 4);
  for (const int reg : { Waveform, Offset, Duty })
  {
    now(reg, 8);
    now(reg + 1, 8);
  }
  now(Model, 64);   // its highest frequency, does not change
  setPlan(steps);
}

QByteArray DecoderJDS6600::question(int reg)
{
  // the register in two digits: "more reliable" (libsigrok)
  return ":r" + QByteArray::number(reg).rightJustified(2, '0') + "=0.";
}

std::optional<DecoderJDS6600::Answer> DecoderJDS6600::answer(const QString &line)
{
  static const QRegularExpression re(QStringLiteral("^:r([0-9]{1,2})=([0-9]+(?:,[0-9]+)*)\\.?$"));
  const QRegularExpressionMatch m = re.match(line.trimmed());
  if (!m.hasMatch())
    return std::nullopt;
  Answer a;
  a.reg = m.captured(1).toInt();
  for (const QString &v : m.captured(2).split(','))
    a.values << v.toDouble();
  return a;
}

double DecoderJDS6600::hertz(const Answer &a)
{
  // centi-hertz, then the scale: 0-2 Hz, 3 mHz, 4 µHz
  static const double scales[] = { 1, 1, 1, 1e-3, 1e-6 };
  const int scale = int(a.values.value(1, 0));
  return a.values.isEmpty() || scale > 4 ? std::nan("") : a.values[0] / 100.0 * scales[scale];
}

std::optional<DmmDecoder::DmmResponse> DecoderJDS6600::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(asked);   // the answer names its register
  Q_UNUSED(id);
  const std::optional<Answer> a = answer(line);
  if (!a || a->reg < Frequency || a->reg > Amplitude + 1)
    return std::nullopt;
  const bool frequency = a->reg < Amplitude;
  const int channel = a->reg - (frequency ? Frequency : Amplitude) + 1;
  const double value = frequency ? hertz(*a) : a->values[0] / 1000.0;   // mV
  if (std::isnan(value))
    return std::nullopt;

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
