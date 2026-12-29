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
constexpr int kUnitStep = 0;    // VOLT:UNIT?: what VOLT? answers in, asked first (R22-05)
constexpr int kFrequency = 1;   // FREQ?, a reading
constexpr int kAmplitude = 2;   // VOLT?, a reading

QList<DecoderScpi::Step> stepsOf()
{
  return { { "SOUR{ch}:VOLT:UNIT?", {}, 0, 8, true, true },
           { "SOUR{ch}:FREQ?", {}, 0, 1, true },
           { "SOUR{ch}:VOLT?", {}, 0, 1, true },
           // the rest now and then (a change on the generator's keys)
           { "SOUR{ch}:FUNC?", {}, 0, 8, true, true },
           { "SOUR{ch}:VOLT:OFFS?", {}, 0, 8, true, true },
           { "OUTP{ch}?", {}, 0, 8, true, true } };
}
}   // namespace

DecoderRigolDG::DecoderRigolDG(FrameFormat::DataFormat df) : DecoderScpi(df, stepsOf())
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

void DecoderRigolDG::setModel(const QString &model)
{
  m_channels = channelsOf(model);
}

std::optional<DmmDecoder::DmmResponse> DecoderRigolDG::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  // the unit set with an amplitude (RigolDgGenerator): at once, not a few rounds later
  if (asked.isValid() && asked.step >= stepsOf().size())
  {
    for (int ch = 1; ch <= 2; ++ch)
      if (asked.query == "SOUR" + QByteArray::number(ch) + ":VOLT:UNIT?")
        m_amplitudeUnit[ch - 1] = line.trimmed().toUpper();
    return std::nullopt;
  }
  if (!asked.isValid() || asked.channel < 1 || asked.channel > 2)
    return std::nullopt;
  if (asked.step == kUnitStep)
  {
    // VPP (from the works), VRMS or DBM, as set on the generator
    m_amplitudeUnit[asked.channel - 1] = line.trimmed().toUpper();
    return std::nullopt;
  }
  if (asked.step != kFrequency && asked.step != kAmplitude)
    return std::nullopt;
  bool ok = false;
  const double value = line.trimmed().toDouble(&ok);
  if (!ok || !std::isfinite(value))
    return std::nullopt;
  const bool frequency = asked.step == kFrequency;
  m_result = {};
  DmmChannel &main = m_result.main();
  main.id = Value((asked.channel - 1) * 2 + (frequency ? 0 : 1));
  main.name = frequency ? tr("CH%1 Frequency").arg(asked.channel) : tr("CH%1 Amplitude").arg(asked.channel);
  const QString unit = m_amplitudeUnit[asked.channel - 1];
  if (!frequency && unit == QLatin1String("DBM"))
  {
    main.val = QString::number(value, 'f', 2);
    main.unit = QStringLiteral("dBm");
    main.dval = value;
    return m_result;
  }
  const QString base = frequency ? QStringLiteral("Hz") : QStringLiteral("V");
  QString prefix;
  main.val = SiPrefix::format(value, base, &prefix);   // 1.000000E+03 Hz: "1" kHz
  main.unit = prefix + base;
  // peak to peak from the works (as the SDS says it), RMS when set so
  if (!frequency)
    main.special = unit == QLatin1String("VRMS") ? QStringLiteral("AC") : QStringLiteral("Vpp");
  main.dval = value;
  return m_result;
}
