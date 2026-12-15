// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/qtdmm_remote.h"

#include <cmath>

#include "core/siprefix.h"
#include "device/scpi/scpi.h"

// another QtDMM's SCPI server (TCPIP host:5025; the baud rate unused); its
// values are counted as they come
static const bool registered = []() {
  DmmDecoder::addConfig({"QtDMM", "Remote instance", "", 115200, FrameFormat::QtDMMRemote, 8, 1, 1, 0, 1000000, 0, 0, 0, "", "", 1});
  return true;
}();

namespace
{
QList<DecoderScpi::Step> remotePlan(int values)
{
  const QByteArray read = values > 1 ? QByteArray("READ? (@1:%1)").replace("%1", QByteArray::number(values)) : QByteArray("READ? (@1)");
  // StepId: the catalog every 2 s, *IDN? and the keys every 10 s
  return { { read, {}, 0, 1, false, false },
           { "QTDMM:CHANnel:CATalog?", {}, 0, 8, false, true },
           { "*IDN?", {}, 0, 40, false, true },
           { "QTDMM:KEY:CATalog?", {}, 0, 40, false, true } };
}
}   // namespace

DecoderQtDMMRemote::DecoderQtDMMRemote(FrameFormat::DataFormat df) : DecoderScpi(df, remotePlan(1))
{
  m_name = "QtDMMRemote";
}

std::pair<QString, QString> DecoderQtDMMRemote::unitAndMode(const QString &port, const QString &unit)
{
  const PortKey key = PortKey::fromString(port);
  QString mode;
  if (key.defining & SampleFlag::Diode)
    mode = QStringLiteral("DI");
  else if (key.quantity == Quantity::Continuity)
    mode = QStringLiteral("BUZ");
  else if (key.quantity == Quantity::Temperature)
    mode = QStringLiteral("TE");
  else if (key.defining & SampleFlag::AC)
    mode = (key.defining & SampleFlag::DC) ? QStringLiteral("ACDC") : QStringLiteral("AC");
  else if (key.defining & SampleFlag::DC)
    mode = QStringLiteral("DC");
  // the server's ASCII spelling back to the decoders' (ScpiServer::unit())
  QString base = unit;
  if (key.quantity == Quantity::Temperature && unit == QLatin1String("F"))
    base = QStringLiteral("dF");
  else if (unit == QLatin1String("lx*h"))
    base = QStringLiteral("lx·h");
  else if (key.quantity == Quantity::RelativeHumidity && unit == QLatin1String("%"))
    base = QStringLiteral("%RH");
  return { base, mode };
}

std::optional<DmmDecoder::DmmResponse> DecoderQtDMMRemote::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  const QString text = line.trimmed();
  int step = asked.isValid() ? asked.step : -1;
  if (step > Keys)
    return std::nullopt;   // *OPC? behind a key
  // without a question (a test vector) the answer tells what it is
  if (step < 0)
    step = text.startsWith(QLatin1String("QtDMM,"), Qt::CaseInsensitive) ? Identify
           : text.startsWith('"') ? Keys : text.contains('"') ? Catalog : Read;

  if (step == Identify)
  {
    const Scpi::Identity idn = Scpi::identity(text);
    m_notQtDMM = idn.vendor.compare(QLatin1String("QtDMM"), Qt::CaseInsensitive) == 0 ? QString() : text;
    return std::nullopt;
  }
  if (step == Catalog)
  {
    readCatalog(Scpi::list(text));
    return std::nullopt;
  }
  if (step == Keys)
  {
    readKeys(Scpi::list(text));
    return std::nullopt;
  }
  return readValues(Scpi::list(text));
}

QByteArray DecoderQtDMMRemote::keyRequest(const QString &key) const
{
  QMutexLocker lock(&m_keysMutex);
  return m_keys.contains(key) ? "QTDMM:KEY \"" + key.toLatin1() + '"' : QByteArray();
}

QList<DmmDecoder::OwnKey> DecoderQtDMMRemote::ownKeys(const QString &model) const
{
  Q_UNUSED(model);
  QMutexLocker lock(&m_keysMutex);
  QList<OwnKey> own;
  for (const QString &key : m_keys)
    if (key.startsWith(kOwnKey))
      own.append({ key, key.mid(kOwnKey.size()).toUpper(), QString() });
  return own;
}

void DecoderQtDMMRemote::readKeys(const QStringList &items)
{
  // only names known here: they go back in a command, and the bar has their
  // text; a key of the other meter alone has its label in its name
  QStringList keys;
  for (const QString &item : items)
    if (const QString key = Scpi::unquote(item).toLower(); keyNames().contains(key) || (key.startsWith(kOwnKey) && !key.contains('"')))
      keys << key;
  {
    QMutexLocker lock(&m_keysMutex);
    if (keys == m_keys)
      return;
    m_keys = keys;
  }
  Q_EMIT keysChanged();
}

void DecoderQtDMMRemote::readCatalog(const QStringList &items)
{
  // <n>,"<port>","<unit>" for each value
  QList<Value> values;
  for (qsizetype i = 0; i + 2 < items.size(); i += 3)
  {
    const auto [unit, mode] = unitAndMode(Scpi::unquote(items[i + 1]), Scpi::unquote(items[i + 2]));
    values.append({ unit, mode });
  }
  const bool countChanged = values.size() != m_values.size();
  m_values = values;
  if (countChanged && !values.isEmpty())
    setPlan(remotePlan(int(values.size())));
}

std::optional<DmmDecoder::DmmResponse> DecoderQtDMMRemote::readValues(const QStringList &items)
{
  if (items.isEmpty())
    return std::nullopt;
  QList<Scpi::Number> numbers;
  for (const QString &item : items)
  {
    const Scpi::Number n = Scpi::number(item);
    if (n.kind == Scpi::Number::Kind::Invalid)
      return std::nullopt;   // an error message, not readings
    numbers << n;
  }

  m_result = {};
  for (qsizetype i = 0; i < numbers.size(); ++i)
  {
    DmmChannel &c = i == 0 ? m_result.main() : m_result.addChannel(int(i));
    const Value v = m_values.value(i);
    c.special = v.mode;
    const Scpi::Number &n = numbers[i];
    if (n.kind == Scpi::Number::Kind::NotANumber)
    {
      // no reading there yet, or an old one: a gap
      c.val = QStringLiteral("----");
      c.unit = v.unit;
      c.noValue = true;
    }
    else if (n.kind == Scpi::Number::Kind::Overload)
    {
      c.val = n.negative() ? QStringLiteral("-OL") : QStringLiteral("OL");
      c.unit = v.unit;
      c.dval = n.value;
    }
    else
    {
      QString prefix;
      // the server sends 7 digits of a double: 6 as a meter would show them
      c.val = SiPrefix::format(QString::number(n.value, 'g', 6).toDouble(), v.unit, &prefix);
      c.unit = prefix + v.unit;
      c.dval = n.value;
    }
  }
  if (!m_notQtDMM.isEmpty())
    m_result.error = tr("not a QtDMM (%1)").arg(m_notQtDMM);
  return m_result;
}
