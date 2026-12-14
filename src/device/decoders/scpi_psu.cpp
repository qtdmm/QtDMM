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

namespace
{
enum StepIndex { kVoltage = 0, kCurrent = 1 };
}   // namespace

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

const DecoderScpiPsu::Commands &DecoderScpiPsu::commands(Family family)
{
  // libsigrok profiles.c: rigol_dp700/dp800_cmd, keysight_e36300a/agilent_n5700a/hp_6630b_cmd,
  // rs_hmc8043/nge100b/hmp4040_cmd
  static const Commands rigol { ":INST:NSEL", ":SOUR:VOLT", ":SOUR:CURR", ":OUTP?", ":OUTP ON", ":OUTP OFF",
                                ":OUTP:OVP:VAL", ":OUTP:OCP:VAL", ":OUTP:MODE?" };
  static const Commands keysight { ":INST:NSEL", ":SOUR:VOLT", ":SOUR:CURR", "OUTP:STAT?", "OUTP:STAT ON", "OUTP:STAT OFF",
                                   ":VOLT:PROT", {}, {} };
  static const Commands rs { "INST:NSEL", "VOLT", "CURR", "OUTP?", "OUTP ON", "OUTP OFF", "VOLT:PROT:LEV", {}, {} };
  switch (family)
  {
    case Family::Keysight: return keysight;
    case Family::RohdeSchwarz: return rs;
    case Family::Rigol: break;
  }
  return rigol;
}

namespace
{
// @p command after the channel's choice in one line, the channel @p ch as
// text ("2", the plan's "{ch}"): the second header from the root again
// (";:"), so an R&S "VOLT" is not taken as INST:VOLT
QByteArray selected(const QByteArray &select, const QByteArray &ch, const QByteArray &command)
{
  auto rooted = [](const QByteArray &c) { return c.startsWith(':') ? c.mid(1) : c; };
  return ':' + rooted(select) + ' ' + ch + ";:" + rooted(command);
}
}   // namespace

QByteArray DecoderScpiPsu::onChannel(Family family, int channels, int ch, const QByteArray &command)
{
  return channels <= 1 ? command : selected(commands(family).select, QByteArray::number(ch), command);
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

QList<DecoderScpi::Step> DecoderScpiPsu::planOf(Family family, int channels)
{
  // every family chooses the channel with INST:NSEL, as libsigrok does
  // (Rigol and Keysight with a colon in front); one channel: no choice
  const QByteArray colon = family == Family::RohdeSchwarz ? QByteArray() : QByteArrayLiteral(":");
  const bool many = channels > 1;
  const QByteArray select = many ? colon + "INST:NSEL {ch}" : QByteArray();
  QList<Step> plan { { colon + "MEAS:VOLT?", select, 0, 1, many }, { colon + "MEAS:CURR?", select, 0, 1, many } };
  // read back now and then, for the front panel (ScpiPowerSupply): the
  // output and the mode every 4th round, the setpoints every 8th; one line
  // with the channel, so the answer names it
  const Commands &cmd = commands(family);
  auto control = [&](const QByteArray &query, int every)
  { plan << Step { many ? selected(cmd.select, "{ch}", query) : query, {}, 0, every, many, true }; };
  control(cmd.outputQuery, 4);
  if (!cmd.mode.isEmpty())
    control(cmd.mode, 4);
  control(cmd.voltage + '?', 8);
  control(cmd.current + '?', 8);
  return plan;
}

DecoderScpiPsu::DecoderScpiPsu(FrameFormat::DataFormat df) : DecoderScpi(df, planOf(Family::Rigol, 1))
{
  m_name = "ScpiPsu";
}

void DecoderScpiPsu::setModel(const QString &model)
{
  const Profile *p = profileOf(model);
  m_channels = p ? qBound(1, p->channels, 4) : 1;
  m_family = p ? p->family : Family::Rigol;
  setPlan(planOf(m_family, m_channels));
  for (double &u : m_voltage)
    u = 0;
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
  // a bare number cannot tell what it is: only with its question
  if (!asked.isValid() || asked.step > kCurrent)
    return std::nullopt;
  const Scpi::Number n = Scpi::number(line);
  if (!n.isValue())
    return std::nullopt;
  const int ch = qBound(1, asked.channel > 0 ? asked.channel : 1, m_channels);
  const int base = (ch - 1) * kValuesPerChannel;
  const QString suffix = m_channels > 1 ? QStringLiteral(" %1").arg(ch) : QString();

  m_result = {};
  if (asked.step == kVoltage)
  {
    m_voltage[ch - 1] = n.value;
    fill(m_result.main(), base, n.value, QStringLiteral("V"), tr("Voltage") + suffix);
    return m_result;
  }
  fill(m_result.main(), base + 1, n.value, QStringLiteral("A"), tr("Current") + suffix);
  fill(m_result.addChannel(base + 2), base + 2, m_voltage[ch - 1] * n.value, QStringLiteral("W"), tr("Power") + suffix);
  return m_result;
}
