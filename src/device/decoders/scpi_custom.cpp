// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/scpi_custom.h"

#include "core/siprefix.h"
#include "device/decoders/rigol_dg.h"
#include "device/decoders/scpi_psu.h"

namespace
{
constexpr int kFunctionRounds = 10;

/// The elements of an answer: "1.2,3.4", and "1.2;3.4" of a question of
/// several parts.
QStringList elements(const QString &line)
{
  QStringList out;
  for (const QString &item : Scpi::list(line))
    if (item.startsWith('"') || item.startsWith('\''))
      out << item;
    else
      for (const QString &part : item.split(';'))
        out << part.trimmed();
  return out;
}
}   // namespace

void DecoderScpiCustom::setModel(const QString &model)
{
  const ScpiDescription *d = ScpiDescription::of(model);
  m_description = d ? *d : ScpiDescription();
  m_functionQueries.clear();
  m_functions.clear();
  m_voltages.clear();
  m_amplitudeUnits.clear();
  if (m_description.supply)
  {
    setPlan(m_description.supply->plan());
    return;
  }
  if (m_description.generator)
  {
    setPlan(m_description.generator->plan());
    return;
  }
  if (m_description.load)
  {
    setPlan(m_description.load->plan());
    return;
  }
  QList<Step> plan;
  for (const ScpiDescription::Value &v : std::as_const(m_description.values))
    if (!v.function.isEmpty() && !m_functionQueries.contains(v.function))
    {
      m_functionQueries << v.function;
      plan << Step { .query = v.function, .every = kFunctionRounds, .control = true };
    }
  for (const ScpiDescription::Query &q : std::as_const(m_description.queries))
    plan << Step { .query = q.query, .before = q.before, .settleMs = q.settleMs, .every = q.every };
  setPlan(plan);
}

int DecoderScpiCustom::planChannels() const
{
  if (m_description.supply)
    return m_description.supply->channelCount();
  if (m_description.load)
    return m_description.load->channelCount();
  return m_description.generator ? m_description.generator->channelCount() : 1;
}

QByteArray DecoderScpiCustom::keyRequest(const QString &key) const
{
  const ScpiDescription::Key *k = m_description.key(key);
  return k ? k->command : QByteArray();
}

int DecoderScpiCustom::keySettleMs(const QString &key) const
{
  const ScpiDescription::Key *k = m_description.key(key);
  return k ? k->settleMs : 0;
}

bool DecoderScpiCustom::hasKey(const QString &key, const QString &model) const
{
  const ScpiDescription *d = ScpiDescription::of(model);
  return d && d->key(key);
}

QList<DmmDecoder::OwnKey> DecoderScpiCustom::ownKeys(const QString &model) const
{
  QList<OwnKey> own;
  if (const ScpiDescription *d = ScpiDescription::of(model))
    for (const ScpiDescription::Key &k : d->keys)
      if (!k.label.isEmpty())
        own.append({ k.name, k.label, QString::fromLatin1(k.command) });
  return own;
}

bool DecoderScpiCustom::fill(DmmChannel &c, int id, const ScpiDescription::Value &v, const QStringList &fields) const
{
  const Scpi::Function f = v.function.isEmpty() ? Scpi::Function { v.unit, v.special } : m_functions.value(v.function);
  Scpi::Number n = Scpi::number(fields.value(v.field - 1));
  c.id = id;
  c.name = v.name;
  if ((!v.function.isEmpty() && !f.isValid()) || (n.kind != Scpi::Number::Kind::Value && n.kind != Scpi::Number::Kind::Overload))
  {
    // the instrument has no value there (NAN), or not what the file says
    c.val = QStringLiteral("----");
    c.unit = f.unit;
    c.special = f.special;
    c.noValue = true;
    return n.kind == Scpi::Number::Kind::NotANumber;
  }
  n.value *= v.factor;
  c = reading(n, f, id).main();
  c.name = v.name;
  // ppm, %RH, dB: never with a prefix; nor a number without a unit
  if (n.isValue() && f.special != QLatin1String("DI") && f.unit != QLatin1String("C") && f.unit != QLatin1String("dF")
      && f.unit != QLatin1String("%") && !SiPrefix::takesPrefix(f.unit))
  {
    c.val = QString::number(n.value, 'g', 12);
    c.unit = f.unit;
  }
  return true;
}

std::optional<DmmDecoder::DmmResponse> DecoderScpiCustom::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  if (m_description.supply)
    return DecoderScpiPsu::reading(*m_description.supply, m_voltages, asked, line);
  if (m_description.generator)
    return DecoderRigolDG::reading(*m_description.generator, m_amplitudeUnits, asked, line);
  if (const auto &load = m_description.load)
    return DecoderScpiPsu::reading(load->channelCount(), !load->measurePower.isEmpty(), m_voltages, asked, line);
  // a bare number cannot tell what it is: only with its question
  if (!asked.isValid())
    return std::nullopt;
  if (asked.step >= plan().size())
  {
    // behind a key: the function may be another one now
    if (m_functionQueries.contains(asked.query))
      m_functions[asked.query] = Scpi::function(line);
    else if (!m_functionQueries.isEmpty())
      askSoon(0);
    return std::nullopt;
  }
  if (asked.step < m_functionQueries.size())
  {
    m_functions[m_functionQueries[asked.step]] = Scpi::function(line);
    return std::nullopt;
  }
  const QStringList fields = elements(line);
  const ScpiDescription::Query &query = m_description.queries[asked.step - m_functionQueries.size()];
  DmmResponse result;
  bool any = false;
  bool first = true;
  for (const int value : query.values)
  {
    DmmChannel &c = first ? result.main() : result.addChannel(value);
    first = false;
    any |= fill(c, value, m_description.values[value], fields);
  }
  if (!any)
    return std::nullopt;
  return result;
}
