// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpidescription.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "core/sampletypes.h"
#include "device/scpi/scpi.h"

namespace
{
/// Reads the fields of one JSON object; the first wrong one is the error,
/// the ones nobody asked for are unknown().
class Fields
{
public:
  Fields(const QJsonObject &object, const QString &where, QString *error) : m_object(object), m_where(where), m_error(error) {}

  bool has(const char *key)
  {
    m_known << QString::fromLatin1(key);
    return m_object.contains(m_known.last());
  }
  QJsonValue value(const char *key) const { return m_object.value(QLatin1String(key)); }

  QString text(const char *key)
  {
    if (!has(key))
      return {};
    if (!value(key).isString())
      fail(key, QStringLiteral("a text is expected"));
    return value(key).toString().trimmed();
  }
  int number(const char *key, int fallback, int min, int max)
  {
    if (!has(key))
      return fallback;
    const double n = value(key).toDouble(std::nan(""));
    if (!(n >= min && n <= max) || n != std::floor(n))
    {
      fail(key, QStringLiteral("a whole number from %1 to %2 is expected").arg(min).arg(max));
      return fallback;
    }
    return int(n);
  }
  /// A line for the instrument: printable ASCII, so nothing in it ends the
  /// line early.
  QByteArray line(const char *key)
  {
    const QString t = text(key);
    if (std::any_of(t.cbegin(), t.cend(), [](QChar c) { return c.unicode() < 0x20 || c.unicode() > 0x7e; }))
      fail(key, QStringLiteral("only printable ASCII characters are possible"));
    return t.toLatin1();
  }
  void fail(const char *key, const QString &what)
  {
    if (m_error->isEmpty())
      *m_error = QStringLiteral("%1\"%2\": %3").arg(m_where, QLatin1String(key), what);
  }
  QStringList unknown() const
  {
    QStringList out;
    for (const QString &key : m_object.keys())
      if (!m_known.contains(key) && key != QLatin1String("comment"))
        out << m_where + '"' + key + '"';
    return out;
  }

private:
  QJsonObject m_object;
  QString     m_where;
  QString    *m_error;
  QStringList m_known;
};

/// The unit as the decoders spell it (ReadingAdapter).
QString decoderUnit(const QString &unit)
{
  static const QHash<QString, QString> spellings = {
    { QStringLiteral("°C"), "C" }, { QStringLiteral("°F"), "dF" }, { QStringLiteral("Ω"), "Ohm" }, { "ohm", "Ohm" },
    { QStringLiteral("Ω"), "Ohm" }, { "rpm", "RPM" },
  };
  return spellings.value(unit, unit);
}

/// The decoders' mode code for the file's @p mode, and where it names none
/// the one that goes with @p unit. Nothing for an unknown mode.
std::optional<QString> modeCode(const QString &mode, const QString &unit)
{
  static const QHash<QString, QString> modes = { { "DC", "DC" }, { "AC", "AC" }, { "AC+DC", "ACDC" }, { "DIODE", "DI" }, { "CONT", "BUZ" } };
  static const QHash<QString, QString> ofUnit = { { "Ohm", "OH" }, { "F", "CA" }, { "Hz", "FR" }, { "C", "TE" }, { "dF", "TE" }, { "K", "TE" } };
  if (mode.isEmpty())
    return ofUnit.value(unit);
  const auto it = modes.constFind(mode.toUpper());
  return it == modes.cend() ? std::nullopt : std::optional<QString>(*it);
}

/// The loaded ones; a pointer handed out stays valid.
std::vector<std::unique_ptr<const ScpiDescription>> &loaded()
{
  static std::vector<std::unique_ptr<const ScpiDescription>> list;
  return list;
}

QString bareModel(QString model)
{
  if (model.endsWith(QLatin1String(" *")))
    model.chop(2);
  return model.trimmed();
}

void readSerial(Fields &root, ScpiDescription &d, QString *error, QStringList &unknown)
{
  if (!root.has("serial"))
    return;
  if (!root.value("serial").isObject())
    root.fail("serial", QStringLiteral("an object is expected"));
  Fields serial(root.value("serial").toObject(), QStringLiteral("\"serial\" "), error);
  d.baud = serial.number("baud", d.baud, 300, 4000000);
  d.bits = serial.number("bits", d.bits, 5, 8);
  d.stopBits = serial.number("stopBits", d.stopBits, 1, 2);
  static const QStringList parities { "none", "even", "odd" };   // DMMInfo::parity
  if (const QString parity = serial.text("parity"); !parity.isEmpty())
  {
    d.parity = int(parities.indexOf(parity));
    if (d.parity < 0)
      serial.fail("parity", QStringLiteral("none, even or odd is expected"));
  }
  unknown << serial.unknown();
}

void readValue(const QJsonValue &json, ScpiDescription &d, QString *error, QStringList &unknown)
{
  const int id = int(d.values.size());
  Fields f(json.toObject(), QStringLiteral("value %1 ").arg(id + 1), error);

  ScpiDescription::Query q;
  q.query = f.line("query");
  if (!Scpi::isQuery(q.query))
    f.fail("query", QStringLiteral("a question ending in ? is expected"));
  q.before = f.line("before");
  if (Scpi::isQuery(q.before))
    f.fail("before", QStringLiteral("only commands without an answer are possible"));
  q.settleMs = f.number("settle", 0, 0, 10000);
  q.every = f.number("every", 1, 1, 1000);

  ScpiDescription::Value v;
  v.field = f.number("field", 1, 1, 100);
  v.name = f.text("name");
  if (f.has("factor"))
  {
    v.factor = f.value("factor").toDouble();
    if (v.factor == 0)
      f.fail("factor", QStringLiteral("a number other than 0 is expected"));
  }
  v.function = f.line("function");
  v.unit = decoderUnit(f.text("unit"));
  const QString mode = f.text("mode");
  if (!v.function.isEmpty())
  {
    if (!Scpi::isQuery(v.function))
      f.fail("function", QStringLiteral("a question ending in ? is expected"));
    if (!v.unit.isEmpty() || !mode.isEmpty())
      f.fail("function", QStringLiteral("it tells unit and mode, they cannot be given too"));
  }
  else if (const auto code = modeCode(mode, v.unit))
    v.special = *code;
  else
    f.fail("mode", QStringLiteral("DC, AC, AC+DC, DIODE or CONT is expected"));
  unknown << f.unknown();

  // the same question once: its answer has several values
  const auto same = std::find_if(d.queries.begin(), d.queries.end(), [&](const ScpiDescription::Query &o)
                                 { return o.query == q.query && o.before == q.before && o.settleMs == q.settleMs && o.every == q.every; });
  (same == d.queries.end() ? d.queries.emplace_back(q) : *same).values << id;
  d.values << v;
}
}   // namespace

std::optional<ScpiDescription> ScpiDescription::fromJson(const QByteArray &json, QString *error, QStringList *unknown)
{
  QString why;
  QStringList left;
  ScpiDescription d;
  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
  if (!doc.isObject())
    why = doc.isNull() ? parseError.errorString() : QStringLiteral("an object is expected");
  else
  {
    Fields root(doc.object(), QString(), &why);
    d.vendor = root.text("vendor");
    if (d.vendor.isEmpty())
      root.fail("vendor", QStringLiteral("it is missing"));
    d.model = bareModel(root.text("model"));
    if (d.model.isEmpty())
      root.fail("model", QStringLiteral("it is missing"));
    if (const QString type = root.text("type"); !type.isEmpty())
    {
      if (const auto known = DeviceType::fromId(type))
        d.type = *known;
      else
        root.fail("type", QStringLiteral("no kind of device: ") + type);
    }
    d.interval = root.number("interval", d.interval, 50, 60000);
    readSerial(root, d, &why, left);
    root.has("values");
    const QJsonArray values = root.value("values").toArray();
    if (values.isEmpty() || values.size() > kMaxValues)
      root.fail("values", QStringLiteral("a list of 1 to %1 values is expected").arg(kMaxValues));
    else
      for (const QJsonValue &value : values)
        readValue(value, d, &why, left);
    if (std::none_of(d.queries.cbegin(), d.queries.cend(), [](const Query &q) { return q.every == 1; }))
      root.fail("values", QStringLiteral("one of them has to be asked in every round"));
    left << root.unknown();
  }
  if (unknown)
    *unknown = left;
  if (error)
    *error = why;
  return why.isEmpty() ? std::optional<ScpiDescription>(d) : std::nullopt;
}

DmmDecoder::DMMInfo ScpiDescription::info() const
{
  DmmDecoder::DMMInfo info;
  info.vendor = vendor;
  info.model = model;
  info.baud = baud;
  info.protocol = FrameFormat::ScpiCustom;
  info.bits = bits;
  info.stopBits = stopBits;
  info.parity = parity;
  info.display = 1000000;
  info.channels = int(values.size());
  return info;
}

QString ScpiDescription::folder(const QString &configDir)
{
  return QDir(configDir).filePath(QStringLiteral("scpi-devices"));
}

QStringList ScpiDescription::loadDir(const QString &dir)
{
  QStringList problems;
  for (const QString &name : QDir(dir).entryList({ QStringLiteral("*.json") }, QDir::Files, QDir::Name))
  {
    const QString path = QDir(dir).filePath(name);
    QFile file(path);
    QString error;
    QStringList unknown;
    if (!file.open(QIODevice::ReadOnly))
      error = file.errorString();
    else if (const auto description = fromJson(file.readAll(), &error, &unknown))
      add(*description, &error);
    const QString prefix = QDir::toNativeSeparators(path) + QStringLiteral(": ");
    if (!error.isEmpty())
      problems << prefix + error;
    else if (!unknown.isEmpty())
      problems << prefix + QStringLiteral("not known, left out: ") + unknown.join(QStringLiteral(", "));
  }
  return problems;
}

bool ScpiDescription::add(const ScpiDescription &description, QString *error)
{
  const DmmDecoder::DMMInfo info = description.info();
  const std::vector<DmmDecoder::DMMInfo> table = DmmDecoder::getDeviceConfigurations();
  // the decoder is told the model without its maker, so that alone is unique
  // among the descriptions
  const bool taken = of(description.model)
                     || std::any_of(table.cbegin(), table.cend(), [&](const DmmDecoder::DMMInfo &other)
                                    { return DmmDecoder::sameModel(other.name, info.vendor + ' ' + info.model); });
  if (taken)
  {
    if (error)
      *error = QStringLiteral("the model %1 %2 exists already").arg(info.vendor, info.model);
    return false;
  }
  loaded().push_back(std::make_unique<const ScpiDescription>(description));
  DmmDecoder::addConfig(info);
  return true;
}

const ScpiDescription *ScpiDescription::of(const QString &model)
{
  const QString bare = bareModel(model);
  for (const auto &d : loaded())
    if (d->model == bare)
      return d.get();
  return nullptr;
}
