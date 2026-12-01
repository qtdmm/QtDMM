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
  using F = Family;
  static const QList<Profile> list = {
    { "Rigol", "DP711", F::Rigol, 1 },
    { "Rigol", "DP712", F::Rigol, 1 },
    { "Rigol", "DP821A", F::Rigol, 2 },
    { "Rigol", "DP831A", F::Rigol, 3 },
    { "Rigol", "DP832", F::Rigol, 3 },
    { "Rigol", "DP832A", F::Rigol, 3 },
    { "Keysight", "E36311A", F::Keysight, 3 },
    { "Keysight", "E36312A", F::Keysight, 3 },
    { "Keysight", "E36313A", F::Keysight, 3 },
    { "Rohde & Schwarz", "HMC8041", F::RohdeSchwarz, 1 },
    { "Rohde & Schwarz", "HMC8042", F::RohdeSchwarz, 2 },
    { "Rohde & Schwarz", "HMC8043", F::RohdeSchwarz, 3 },
    { "Rohde & Schwarz", "NGE102B", F::RohdeSchwarz, 2 },
    { "Rohde & Schwarz", "NGE103B", F::RohdeSchwarz, 3 },
    { "Rohde & Schwarz", "HMP2020", F::RohdeSchwarz, 2 },
    { "Rohde & Schwarz", "HMP2030", F::RohdeSchwarz, 3 },
    { "Rohde & Schwarz", "HMP4030", F::RohdeSchwarz, 3 },
    { "Rohde & Schwarz", "HMP4040", F::RohdeSchwarz, 4 },
  };
  return list;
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
  const bool one = channels <= 1;
  switch (family)
  {
    case Family::Rigol:
      if (one)
        return { { ":MEAS:VOLT?" }, { ":MEAS:CURR?" } };
      return { { ":MEAS:VOLT? CH{ch}", {}, 0, 1, true }, { ":MEAS:CURR? CH{ch}", {}, 0, 1, true } };
    case Family::Keysight:
      return { { "MEAS:VOLT? (@{ch})", {}, 0, 1, true }, { "MEAS:CURR? (@{ch})", {}, 0, 1, true } };
    case Family::RohdeSchwarz:
      return { { "MEAS:VOLT?", "INST:NSEL {ch}", 0, 1, true }, { "MEAS:CURR?", "INST:NSEL {ch}", 0, 1, true } };
  }
  return {};
}

DecoderScpiPsu::DecoderScpiPsu(FrameFormat::DataFormat df) : DecoderScpi(df, planOf(Family::Rigol, 1))
{
  m_name = "ScpiPsu";
}

void DecoderScpiPsu::setModel(const QString &model)
{
  const Profile *p = profileOf(model);
  m_channels = p ? qBound(1, p->channels, 4) : 1;
  setPlan(planOf(p ? p->family : Family::Rigol, m_channels));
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
