// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/rigol_dg.h"

#include <cmath>

#include "core/siprefix.h"

// Rigol DG800/DG900/DG1000Z over USBTMC (the baud rate unused), from
// libsigrok rigol-dg; four values: frequency and amplitude per channel.
static const bool registered = []() {
  DmmDecoder::addConfig({"Rigol", "DG811 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG812 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG821 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG822 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG831 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG832 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG952 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG972 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG992 *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG1022Z *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG1032Z *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Rigol", "DG1062Z *", "", 115200, FrameFormat::RigolDG, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  return true;
}();

namespace
{
// Sine, square, ramp, pulse, arbitrary maximum in Hz (libsigrok rigol-dg)
struct Model
{
  const char *prefix;
  std::array<double, 5> fMax;
};
const Model kModels[] = {
  { "DG81", { 10e6, 5e6, 0.2e6, 5e6, 5e6 } },
  { "DG82", { 25e6, 10e6, 0.5e6, 10e6, 10e6 } },
  { "DG83", { 35e6, 10e6, 1e6, 10e6, 10e6 } },
  { "DG952", { 50e6, 15e6, 1.5e6, 15e6, 15e6 } },
  { "DG972", { 70e6, 20e6, 1.5e6, 20e6, 20e6 } },
  { "DG992", { 100e6, 25e6, 2e6, 25e6, 25e6 } },
  { "DG1022Z", { 25e6, 25e6, 0.5e6, 15e6, 10e6 } },
  { "DG1032Z", { 30e6, 25e6, 0.5e6, 15e6, 10e6 } },
  { "DG1062Z", { 60e6, 25e6, 1e6, 25e6, 10e6 } },
};
}   // namespace

DecoderRigolDG::DecoderRigolDG(FrameFormat::DataFormat df) : DecoderScpi(df, generatorOf({}).plan())
{
  m_name = "RigolDG";
}

int DecoderRigolDG::channelsOf(const QString &model)
{
  const QString m = model.toUpper();
  return m.startsWith(QLatin1String("DG811")) || m.startsWith(QLatin1String("DG821"))
             || m.startsWith(QLatin1String("DG831"))
           ? 1
           : 2;
}

ScpiGenerator DecoderRigolDG::generatorOf(const QString &model)
{
  // 1 µHz up; 1 mVpp to 10 Vpp into 50 Ω (20 Vpp high-Z), offset within ±5 V (50 Ω)
  FunctionGenerator::ChannelInfo info;
  info.fMin = 1e-6;
  info.ampMin = 0.001;
  info.ampMax = 10;
  info.offsetMax = 5;
  info.fDigits = 8;
  const QString upper = model.toUpper();
  for (const Model &m : kModels)
    if (upper.startsWith(QLatin1String(m.prefix)))
      info.fMax = m.fMax;

  ScpiGenerator g;
  for (int ch = 1; ch <= channelsOf(model); ++ch)
  {
    info.name = QStringLiteral("CH%1").arg(ch);
    g.channels << info;
  }
  g.shape = "SOUR{ch}:FUNC";
  // frequency, amplitude, offset, duty (of a pulse), symmetry
  g.values = { "SOUR{ch}:FREQ", "SOUR{ch}:VOLT", "SOUR{ch}:VOLT:OFFS", "SOUR{ch}:FUNC:PULS:DCYC", "SOUR{ch}:FUNC:RAMP:SYMM" };
  g.amplitudeUnit = "SOUR{ch}:VOLT:UNIT";
  g.outputQuery = "OUTP{ch}?";
  g.outputOn = "OUTP{ch} ON";
  g.outputOff = "OUTP{ch} OFF";
  return g;
}

void DecoderRigolDG::setModel(const QString &model)
{
  m_generator = generatorOf(model);
}

std::optional<DmmDecoder::DmmResponse> DecoderRigolDG::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  return reading(m_generator, m_amplitudeUnits, asked, line);
}

std::optional<DmmDecoder::DmmResponse> DecoderRigolDG::reading(const ScpiGenerator &generator, AmplitudeUnits &units, const Asked &asked,
                                                              const QString &line)
{
  using Value = ScpiGenerator::Value;
  if (!asked.isValid())
    return std::nullopt;
  // VPP (from the works), VRMS or DBM: the plan's question, or the one
  // behind the unit set with an amplitude (ScpiFunctionGenerator)
  if (const int ch = generator.channelAsked(asked.query, ScpiGenerator::readBack(generator.amplitudeUnit)); ch > 0)
  {
    units[ch] = line.trimmed().toUpper();
    return std::nullopt;
  }
  if (asked.channel < 1 || asked.channel > generator.channelCount())
    return std::nullopt;   // a setting's read-back
  const bool frequency = generator.channelAsked(asked.query, ScpiGenerator::readBack(generator.command(Value::Frequency))) > 0;
  if (!frequency && generator.channelAsked(asked.query, ScpiGenerator::readBack(generator.command(Value::Amplitude))) == 0)
    return std::nullopt;
  bool ok = false;
  const double value = line.trimmed().toDouble(&ok);
  if (!ok || !std::isfinite(value))
    return std::nullopt;
  DmmResponse result;
  DmmChannel &main = result.main();
  main.id = (asked.channel - 1) * kValuesPerChannel + (frequency ? 0 : 1);
  main.name = (frequency ? tr("%1 Frequency") : tr("%1 Amplitude")).arg(generator.channels[asked.channel - 1].name);
  main.dval = value;
  const QString unit = units.value(asked.channel, QStringLiteral("VPP"));
  if (!frequency && unit == QLatin1String("DBM"))
  {
    main.val = QString::number(value, 'f', 2);
    main.unit = QStringLiteral("dBm");
    return result;
  }
  const QString base = frequency ? QStringLiteral("Hz") : QStringLiteral("V");
  QString prefix;
  main.val = SiPrefix::format(value, base, &prefix);   // 1.000000E+03 Hz: "1" kHz
  main.unit = prefix + base;
  // peak to peak from the works (as the SDS says it), RMS when set so
  if (!frequency)
    main.special = unit == QLatin1String("VRMS") ? QStringLiteral("AC") : QStringLiteral("Vpp");
  return result;
}
