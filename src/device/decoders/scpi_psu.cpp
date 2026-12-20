// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/scpi_psu.h"

#include "core/siprefix.h"
#include "device/scpi/scpi.h"

// SCPI bench supplies over USBTMC (the baud rate unused), from libsigrok
// scpi-pps; no device tried here, hence the "*". U, I, P per channel.
static const bool registered = []() {
  for (const DecoderScpiPsu::Profile &p : DecoderScpiPsu::profiles())
    DmmDecoder::addConfig({ p.vendor, QString::fromLatin1(p.model) + " *", "", 115200, FrameFormat::ScpiPsu, 8, 1, 1, 0, 10000,
                            0, 0, 0, "", "", p.channels * DecoderScpiPsu::kValuesPerChannel });
  return true;
}();

const QList<DecoderScpiPsu::Profile> &DecoderScpiPsu::profiles()
{
  // the ratings from libsigrok's channel_spec (the HMC8041/8042 and
  // HMP4030 from their data sheets)
  using F = Family;
  static const QList<Profile> list = {
    { "Rigol", "DP711", F::Rigol, 1, { { 0, 30, 5 } } },
    { "Rigol", "DP712", F::Rigol, 1, { { 0, 50, 3 } } },
    { "Rigol", "DP821A", F::Rigol, 2, { { 0, 60, 1 }, { 0, 8, 10 } } },
    { "Rigol", "DP831A", F::Rigol, 3, { { 0, 8, 5 }, { 0, 30, 2 }, { -30, 0, 2 } } },
    { "Rigol", "DP832", F::Rigol, 3, { { 0, 30, 3 }, { 0, 30, 3 }, { 0, 5, 3 } } },
    { "Rigol", "DP832A", F::Rigol, 3, { { 0, 30, 3 }, { 0, 30, 3 }, { 0, 5, 3 } } },
    { "Keysight", "E36311A", F::Keysight, 3, { { 0, 6.18, 5.15 }, { 0, 25.75, 1.03 }, { -25.75, 0, 1.03 } } },
    { "Keysight", "E36312A", F::Keysight, 3, { { 0, 6.18, 5.15 }, { 0, 25.75, 1.03 }, { 0, 25.75, 1.03 } } },
    { "Keysight", "E36313A", F::Keysight, 3, { { 0, 6.18, 10.3 }, { 0, 25.75, 2.06 }, { 0, 25.75, 2.06 } } },
    // the commands of the E36300 in libsigrok too (agilent_n5700a_cmd, hp_6630b_cmd)
    { "Agilent", "N5763A", F::Keysight, 1, { { 0, 12.5, 120 } } },
    { "Agilent", "N5767A", F::Keysight, 1, { { 0, 60, 25 } } },
    { "HP", "6611C", F::Keysight, 1, { { 0, 8.19, 5.1188 } } },
    { "HP", "6612C", F::Keysight, 1, { { 0, 20.475, 2.0475 } } },
    { "HP", "6613C", F::Keysight, 1, { { 0, 51.188, 1.0238 } } },
    { "HP", "6614C", F::Keysight, 1, { { 0, 102.38, 0.5118 } } },
    { "HP", "6631B", F::Keysight, 1, { { 0, 8.19, 10.237 } } },
    { "HP", "6632B", F::Keysight, 1, { { 0, 20.475, 5.1188 } } },
    { "HP", "6633B", F::Keysight, 1, { { 0, 51.188, 2.0475 } } },
    { "HP", "6634B", F::Keysight, 1, { { 0, 102.38, 1.0238 } } },
    { "HP", "66312A", F::Keysight, 1, { { 0, 20.475, 2.0475 } } },
    { "HP", "66332A", F::Keysight, 1, { { 0, 20.475, 5.1188 } } },
    { "Rohde & Schwarz", "HMC8041", F::RohdeSchwarz, 1, { { 0, 32.05, 10 } } },
    { "Rohde & Schwarz", "HMC8042", F::RohdeSchwarz, 2, { { 0, 32.05, 5 }, { 0, 32.05, 5 } } },
    { "Rohde & Schwarz", "HMC8043", F::RohdeSchwarz, 3, { { 0, 32.05, 3 }, { 0, 32.05, 3 }, { 0, 32.05, 3 } } },
    { "Rohde & Schwarz", "NGE102B", F::RohdeSchwarz, 2, { { 0, 32.05, 3 }, { 0, 32.05, 3 } } },
    { "Rohde & Schwarz", "NGE103B", F::RohdeSchwarz, 3, { { 0, 32.05, 3 }, { 0, 32.05, 3 }, { 0, 32.05, 3 } } },
    { "Rohde & Schwarz", "HMP2020", F::RohdeSchwarz, 2, { { 0, 32.05, 10.01 }, { 0, 32.05, 5.01 } } },
    { "Rohde & Schwarz", "HMP2030", F::RohdeSchwarz, 3, { { 0, 32.05, 5.01 }, { 0, 32.05, 5.01 }, { 0, 32.05, 5.01 } } },
    { "Rohde & Schwarz", "HMP4030", F::RohdeSchwarz, 3, { { 0, 32.05, 10.01 }, { 0, 32.05, 10.01 }, { 0, 32.05, 10.01 } } },
    { "Rohde & Schwarz", "HMP4040", F::RohdeSchwarz, 4,
      { { 0, 32.05, 10.01 }, { 0, 32.05, 10.01 }, { 0, 32.05, 10.01 }, { 0, 32.05, 10.01 } } },
  };
  return list;
}

namespace
{
/// The commands of @p family, without channels: libsigrok profiles.c,
/// rigol_dp700/dp800_cmd, keysight_e36300a/agilent_n5700a/hp_6630b_cmd,
/// rs_hmc8043/nge100b/hmp4040_cmd. All choose the channel with INST:NSEL.
ScpiSupply familySupply(DecoderScpiPsu::Family family)
{
  ScpiSupply s;
  s.select = ":INST:NSEL {ch}";
  s.measureVoltage = ":MEAS:VOLT?";
  s.measureCurrent = ":MEAS:CURR?";
  s.voltage = ":SOUR:VOLT";
  s.current = ":SOUR:CURR";
  switch (family)
  {
    case DecoderScpiPsu::Family::Rigol:
      s.ovp = ":OUTP:OVP:VAL";
      s.ocp = ":OUTP:OCP:VAL";
      s.outputQuery = ":OUTP?";
      s.outputOn = ":OUTP ON";
      s.outputOff = ":OUTP OFF";
      s.mode = ":OUTP:MODE?";
      break;   // SYST:ERR? not found documented for the DP
    case DecoderScpiPsu::Family::Keysight:
      s.ovp = ":VOLT:PROT";
      s.outputQuery = "OUTP:STAT?";
      s.outputOn = "OUTP:STAT ON";
      s.outputOff = "OUTP:STAT OFF";
      s.errors = true;
      break;
    case DecoderScpiPsu::Family::RohdeSchwarz:
      s.select = "INST:NSEL {ch}";
      s.measureVoltage = "MEAS:VOLT?";
      s.measureCurrent = "MEAS:CURR?";
      s.voltage = "VOLT";
      s.current = "CURR";
      s.ovp = "VOLT:PROT:LEV";
      s.outputQuery = "OUTP?";
      s.outputOn = "OUTP ON";
      s.outputOff = "OUTP OFF";
      s.errors = true;
      break;
  }
  return s;
}
}   // namespace

ScpiSupply DecoderScpiPsu::supplyOf(const QString &model)
{
  const Profile *p = profileOf(model);
  ScpiSupply s = familySupply(p ? p->family : Family::Rigol);
  const int channels = p ? qBound(1, p->channels, 4) : 1;
  if (channels == 1)
    s.select.clear();
  for (int ch = 0; ch < channels; ++ch)
  {
    const Rating r = p ? p->ratings[ch] : Rating();
    s.channels << ScpiSupply::Channel { QStringLiteral("CH%1").arg(ch + 1), r.uMin, r.uMax, r.iMax };
  }
  return s;
}

const DecoderScpiPsu::Profile *DecoderScpiPsu::profileOf(const QString &model)
{
  QString name = model.trimmed();
  if (name.endsWith(QLatin1String(" *")))
    name.chop(2);
  for (const Profile &p : profiles())
  {
    const QString own = QString::fromLatin1(p.model);
    if (name.compare(own, Qt::CaseInsensitive) == 0
        || name.compare(QString::fromLatin1(p.vendor) + ' ' + own, Qt::CaseInsensitive) == 0)
      return &p;
  }
  return nullptr;
}

DecoderScpiPsu::DecoderScpiPsu(FrameFormat::DataFormat df) : DecoderScpi(df, {}), m_supply(supplyOf({}))
{
  m_name = "ScpiPsu";
  setPlan(m_supply.plan());
}

void DecoderScpiPsu::setModel(const QString &model)
{
  m_supply = supplyOf(model);
  setPlan(m_supply.plan());
  m_voltages.clear();
}

void DecoderScpiPsu::fill(DmmChannel &c, int id, double value, const QString &unit, const QString &name)
{
  c.id = id;
  c.name = name;
  c.dval = value;
  QString prefix;
  c.val = SiPrefix::format(value, unit, &prefix);
  c.unit = prefix + unit;
  c.special = QStringLiteral("DC");
}

std::optional<DmmDecoder::DmmResponse> DecoderScpiPsu::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  const auto result = reading(m_supply, m_voltages, asked, line);
  if (result)
    m_result = *result;
  return result;
}

std::optional<DmmDecoder::DmmResponse> DecoderScpiPsu::reading(int channels, bool power, QList<double> &voltages,
                                                               const Asked &asked, const QString &line)
{
  // a bare number cannot tell what it is: only with its question
  if (!asked.isValid() || asked.step > (power ? ScpiSupply::MeasurePower : ScpiSupply::MeasureCurrent))
    return std::nullopt;
  const Scpi::Number n = Scpi::number(line);
  if (!n.isValue())
    return std::nullopt;
  voltages.resize(channels);
  const int ch = qBound(1, asked.channel, channels);
  const int base = (ch - 1) * kValuesPerChannel;
  const QString suffix = channels > 1 ? QStringLiteral(" %1").arg(ch) : QString();

  DmmResponse result;
  if (asked.step == ScpiSupply::MeasureVoltage)
  {
    voltages[ch - 1] = n.value;
    fill(result.main(), base, n.value, QStringLiteral("V"), tr("Voltage") + suffix);
    return result;
  }
  if (asked.step == ScpiSupply::MeasurePower)
  {
    fill(result.main(), base + 2, n.value, QStringLiteral("W"), tr("Power") + suffix);
    return result;
  }
  fill(result.main(), base + 1, n.value, QStringLiteral("A"), tr("Current") + suffix);
  if (!power)
    fill(result.addChannel(base + 2), base + 2, voltages[ch - 1] * n.value, QStringLiteral("W"), tr("Power") + suffix);
  return result;
}
