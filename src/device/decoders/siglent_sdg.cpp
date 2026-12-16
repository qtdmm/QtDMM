// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/siglent_sdg.h"

#include <QRegularExpression>

#include <cmath>
#include <limits>

#include "core/siprefix.h"

// USBTMC and network (port 5025), the baud rate unused; four values:
// frequency and amplitude per channel.
static const bool registered = []() {
  DmmDecoder::addConfig({"Siglent", "SDG1032X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG1062X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG1022X Plus *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG1032X Plus *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG1062X Plus *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG2042X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG2082X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG2122X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG6022X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG6032X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Siglent", "SDG6052X *", "", 115200, FrameFormat::SiglentSDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  return true;
}();

namespace
{
using Shape = FunctionGenerator::Shape;

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kAbove = std::numeric_limits<double>::infinity();

/// An amplitude up to a frequency (into high-Z).
struct Tier
{
  double upTo;   ///< Hz, included
  double vpp;
};

// Sine, square, ramp, pulse, arbitrary maximum in Hz, from the data sheets
struct Model
{
  const char *name;
  std::array<double, 5> fMax;
};
const Model kModels[] = {
  { "SDG1032X", { 30e6, 30e6, 0.5e6, 12.5e6, 6e6 } },
  { "SDG1062X", { 60e6, 60e6, 0.5e6, 12.5e6, 6e6 } },
  { "SDG1022X PLUS", { 25e6, 20e6, 2e6, 20e6, 20e6 } },
  { "SDG1032X PLUS", { 30e6, 20e6, 2e6, 20e6, 20e6 } },
  { "SDG1062X PLUS", { 60e6, 20e6, 2e6, 20e6, 20e6 } },
  { "SDG2042X", { 40e6, 25e6, 1e6, 25e6, 20e6 } },
  { "SDG2082X", { 80e6, 25e6, 1e6, 25e6, 20e6 } },
  { "SDG2122X", { 120e6, 25e6, 1e6, 25e6, 20e6 } },
  { "SDG6022X", { 200e6, 80e6, 5e6, 80e6, 50e6 } },
  { "SDG6032X", { 350e6, 120e6, 5e6, 150e6, 50e6 } },
  { "SDG6052X", { 500e6, 120e6, 5e6, 150e6, 50e6 } },
};

QString bare(QString model)
{
  if (model.endsWith(QLatin1String(" *")))
    model.chop(2);
  return model.trimmed().toUpper();
}

QList<Tier> tiers(const QString &model, Shape shape)
{
  const QString name = bare(model);
  if (name.startsWith(QLatin1String("SDG6")))
    switch (shape)
    {
      case Shape::Sine:      return { { 40e6, 20 }, { 120e6, 10 }, { 160e6, 5 }, { 350e6, 3 }, { kAbove, 1.28 } };
      case Shape::Pulse:     return { { 20e6, 20 }, { 120e6, 10 }, { kAbove, 5 } };
      case Shape::Ramp:      return { { kAbove, 20 } };
      case Shape::Square:
      case Shape::Arbitrary: return { { 20e6, 20 }, { kAbove, 10 } };
    }
  const bool x1 = name.startsWith(QLatin1String("SDG1")) && !name.endsWith(QLatin1String("PLUS"));
  return { { x1 ? 10e6 : 20e6, 20 }, { kAbove, 10 } };
}

/// The number of @p key in "…,FRQ,100HZ,…". The unit has to be behind it:
/// with a separator set on the generator "1,000HZ" would be taken for 1.
double field(const QString &answer, const char *key, const char *unit)
{
  const QRegularExpression re(QStringLiteral("[ ,]%1,([-+]?[0-9.]+(?:E[-+]?[0-9]+)?)%2(?:,|$)").arg(QLatin1String(key), QLatin1String(unit)),
                              QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch m = re.match(answer);
  bool ok = false;
  const double value = m.captured(1).toDouble(&ok);
  return ok && std::isfinite(value) ? value : kNaN;
}
}   // namespace

DecoderSiglentSDG::DecoderSiglentSDG(FrameFormat::DataFormat df)
  : DecoderScpi(df, { { "C{ch}:OUTP?", {}, 0, 4, true, true }, { "C{ch}:BSWV?", {}, 0, 1, true } })
{
  m_name = "SiglentSDG";
}

FunctionGenerator::ChannelInfo DecoderSiglentSDG::channelInfo(const QString &model)
{
  FunctionGenerator::ChannelInfo info;
  info.fMin = 1e-6;
  info.ampMin = 0.002;
  info.ampMax = 20;
  info.offsetMax = 10;
  info.fDigits = 15;   // 1 uHz
  info.fMax = kModels[0].fMax;
  for (const Model &m : kModels)
    if (bare(model).endsWith(QLatin1String(m.name)))
      info.fMax = m.fMax;
  return info;
}

double DecoderSiglentSDG::maxAmplitude(const QString &model, Shape shape, double frequency)
{
  const QList<Tier> all = tiers(model, shape);
  for (const Tier &t : all)
    if (frequency <= t.upTo)
      return t.vpp;
  return all.last().vpp;   // NaN
}

std::optional<DecoderSiglentSDG::Wave> DecoderSiglentSDG::wave(const QString &answer)
{
  static const QRegularExpression re(QStringLiteral("^C([12]):(?:BSWV|BASIC_WAVE) WVTP,([A-Z]+)(?:,|$)"), QRegularExpression::CaseInsensitiveOption);
  const QString line = answer.trimmed();
  const QRegularExpressionMatch m = re.match(line);
  if (!m.hasMatch())
    return std::nullopt;
  Wave w;
  w.channel = m.captured(1).toInt();
  w.type = m.captured(2).toUpper();
  w.frequency = field(line, "FRQ", "HZ");
  w.amplitude = field(line, "AMP", "V");
  w.offset = field(line, "OFST", "V");
  w.duty = field(line, "DUTY", "%?");
  w.symmetry = field(line, "SYM", "%?");
  return w;
}

std::optional<DecoderSiglentSDG::Output> DecoderSiglentSDG::output(const QString &answer)
{
  static const QRegularExpression re(QStringLiteral("^C([12]):OUTP(?:UT)? (ON|OFF)(?:,|$)"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression load(QStringLiteral(",LOAD,(HZ|[0-9.]+)(?:OHM)?(?:,|$)"), QRegularExpression::CaseInsensitiveOption);
  const QString line = answer.trimmed();
  const QRegularExpressionMatch m = re.match(line);
  if (!m.hasMatch())
    return std::nullopt;
  Output o;
  o.channel = m.captured(1).toInt();
  o.on = m.captured(2).compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0;
  if (const QString ohm = load.match(line).captured(1); !ohm.isEmpty())
    o.load = ohm.compare(QLatin1String("HZ"), Qt::CaseInsensitive) == 0 ? kAbove : ohm.toDouble();
  return o;
}

std::optional<DmmDecoder::DmmResponse> DecoderSiglentSDG::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  // a setting's read-back is SiglentSdgGenerator's
  if (asked.isValid() && asked.step >= plan().size())
    return std::nullopt;
  const std::optional<Wave> w = wave(line);
  if (!w)
    return std::nullopt;

  DmmResponse result;
  const int first = (w->channel - 1) * kValuesPerChannel;
  auto fill = [](DmmChannel &c, int channelId, const QString &name, double value, const QString &base)
  {
    c.id = channelId;
    c.name = name;
    c.unit = base;
    if (std::isnan(value))
    {
      c.val = QStringLiteral("----");   // noise, DC
      c.noValue = true;
      return;
    }
    QString prefix;
    c.val = SiPrefix::format(value, base, &prefix);
    c.unit = prefix + base;
    c.dval = value;
  };
  fill(result.main(), first, tr("CH%1 Frequency").arg(w->channel), w->frequency, QStringLiteral("Hz"));
  DmmChannel &amplitude = result.addChannel(first + 1);
  fill(amplitude, first + 1, tr("CH%1 Amplitude").arg(w->channel), w->amplitude, QStringLiteral("V"));
  amplitude.special = QStringLiteral("Vpp");
  return result;
}
