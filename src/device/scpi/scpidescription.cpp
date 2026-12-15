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
#include "device/decoders/scpi_psu.h"
#include "device/scpi/scpi.h"

namespace
{
constexpr int kOwnKeysAtMost = 12;
constexpr int kLabelAtMost = 12;
constexpr int kInitAtMost = 20;
constexpr int kIntervalAtMost = 10000;      // StaleRule: a value is stale after 30 s at the latest
constexpr int kSupplyChannels = 4;         // PowerSupply::kMaxChannels
constexpr int kSupplyInterval = 200;
// "off" waits for the next tick and is repeated every OffKeeper::kRetryMs
// until read back: a slower supply would never get to the read-back
constexpr int kSupplyIntervalAtMost = 300;

bool isPrintableAscii(const QString &text)
{
  return std::none_of(text.cbegin(), text.cend(), [](QChar c) { return c.unicode() < 0x20 || c.unicode() > 0x7e; });
}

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
  double real(const char *key, double fallback)
  {
    if (!has(key))
      return fallback;
    if (!value(key).isDouble())
      fail(key, QStringLiteral("a number is expected"));
    return value(key).toDouble();
  }
  /// The fields of the object @p key, none when it is missing.
  QJsonObject object(const char *key)
  {
    if (has(key) && !value(key).isObject())
      fail(key, QStringLiteral("an object is expected"));
    return value(key).toObject();
  }
  bool flag(const char *key)
  {
    if (has(key) && !value(key).isBool())
      fail(key, QStringLiteral("true or false is expected"));
    return value(key).toBool();
  }
  /// A line for the instrument: printable ASCII, so nothing in it ends the
  /// line early.
  QByteArray line(const char *key)
  {
    const QString t = text(key);
    if (!isPrintableAscii(t))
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

/// An *IDN? answer, or the start of one, without the blanks around its commas.
QString plainIdn(const QString &text)
{
  QStringList fields = text.split(',');
  for (QString &field : fields)
    field = field.simplified();
  return fields.join(',');
}

void readIdn(Fields &root, ScpiDescription &d)
{
  if (!root.has("idn"))
    return;
  const QJsonValue value = root.value("idn");
  const QJsonArray list = value.isArray() ? value.toArray() : QJsonArray { value };
  for (const QJsonValue &item : list)
  {
    const QString idn = plainIdn(item.toString());
    // a maker alone would claim every instrument of its
    if (idn.section(',', 0, 0).isEmpty() || idn.section(',', 1, 1).isEmpty())
      root.fail("idn", QStringLiteral("the start of the *IDN? answer is expected, maker and model: \"ACME,DMM100,\""));
    d.idn << idn;
  }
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

/// A channel of a supply; what it lacks for being set goes to @p missing.
ScpiSupply::Channel readChannel(const QJsonValue &json, int number, QString *error, QStringList &unknown, QString &missing)
{
  const QString where = QStringLiteral("\"supply\" channel %1 ").arg(number);
  Fields f(json.toObject(), where, error);
  ScpiSupply::Channel c;
  c.name = f.text("name");
  if (c.name.isEmpty())
    c.name = QStringLiteral("CH%1").arg(number);
  c.uMin = f.real("uMin", 0);
  c.uMax = f.real("uMax", 0);
  c.iMax = f.real("iMax", 0);
  for (const char *key : { "uMax", "iMax" })
    if (!f.has(key) && missing.isEmpty())
      missing = where + '"' + QLatin1String(key) + '"';
  if (f.has("uMax") && c.uMax <= c.uMin)
    f.fail("uMax", QStringLiteral("a number above \"uMin\" is expected"));
  if (f.has("iMax") && c.iMax <= 0)
    f.fail("iMax", QStringLiteral("a number above 0 is expected"));
  unknown << f.unknown();
  return c;
}

void readSupply(Fields &root, ScpiDescription &d, QString *error, QStringList &unknown)
{
  Fields f(root.object("supply"), QStringLiteral("\"supply\" "), error);
  ScpiSupply s;
  QString missing;

  f.has("channels");
  const QJsonArray channels = f.value("channels").toArray();
  if (channels.isEmpty() || channels.size() > kSupplyChannels)
    f.fail("channels", QStringLiteral("a list of 1 to %1 channels is expected").arg(kSupplyChannels));
  else
    for (const QJsonValue &channel : channels)
      s.channels << readChannel(channel, int(s.channels.size()) + 1, error, unknown, missing);

  // it goes out before every question
  s.select = f.line("select");
  if (!s.select.isEmpty() && (Scpi::isQuery(s.select) || !s.select.contains("{ch}")))
    f.fail("select", QStringLiteral("a command with {ch} for the channel's number is expected"));
  else if (!ScpiDescription::notAtStart(s.select).isEmpty())
    f.fail("select", QStringLiteral("it must not set or switch anything"));

  // a command without the channel would be for whichever one is chosen
  const bool needsChannel = s.channels.size() > 1 && s.select.isEmpty();
  auto checkChannel = [needsChannel](Fields &fields, const char *key, const QByteArray &line)
  {
    if (needsChannel && !line.isEmpty() && !line.contains("{ch}"))
      fields.fail(key, QStringLiteral("with several channels {ch} is expected, here or in \"select\""));
  };
  auto question = [&](Fields &fields, const char *key)
  {
    const QByteArray line = fields.line(key);
    if (!line.isEmpty() && !Scpi::isQuery(line))
      fields.fail(key, QStringLiteral("a question ending in ? is expected"));
    checkChannel(fields, key, line);
    return line;
  };
  auto setting = [&](const char *key)
  {
    const QByteArray line = f.line(key);
    if (std::any_of(line.cbegin(), line.cend(), [](char c) { return c == ' ' || c == ';' || c == '?'; }))
      f.fail(key, QStringLiteral("a command without its value is expected, \"?\" behind it reads it back"));
    checkChannel(f, key, line);
    return line;
  };
  auto switching = [&](Fields &fields, const char *key)
  {
    const QByteArray line = fields.line(key);
    if (Scpi::isQuery(line))
      fields.fail(key, QStringLiteral("a command without an answer is expected"));
    checkChannel(fields, key, line);
    return line;
  };

  Fields measure(f.object("measure"), QStringLiteral("\"supply\" \"measure\" "), error);
  s.measureVoltage = question(measure, "voltage");
  s.measureCurrent = question(measure, "current");
  if (s.measureVoltage.isEmpty())
    measure.fail("voltage", QStringLiteral("it is missing"));
  if (s.measureCurrent.isEmpty())
    measure.fail("current", QStringLiteral("it is missing"));
  s.voltage = setting("voltage");
  s.current = setting("current");
  s.ovp = setting("ovp");
  s.ocp = setting("ocp");
  s.mode = question(f, "mode");
  Fields output(f.object("output"), QStringLiteral("\"supply\" \"output\" "), error);
  s.outputQuery = question(output, "query");
  s.outputOn = switching(output, "on");
  s.outputOff = switching(output, "off");
  if (!s.outputOff.isEmpty() && s.outputOn.compare(s.outputOff, Qt::CaseInsensitive) == 0)
    output.fail("off", QStringLiteral("it is the same as \"on\""));
  unknown << f.unknown() << measure.unknown() << output.unknown();

  // everything or nothing: no setpoint without its limit, no output that
  // cannot be switched off and seen to be off
  const bool sets = !(s.voltage + s.current + s.ovp + s.ocp + s.outputOn + s.outputOff).isEmpty();
  auto need = [&missing](const QByteArray &line, const char *what)
  {
    if (line.isEmpty() && missing.isEmpty())
      missing = QStringLiteral("\"supply\" ") + QLatin1String(what);
  };
  need(s.voltage, "\"voltage\"");
  need(s.outputQuery, "\"output\" \"query\"");
  need(s.outputOn, "\"output\" \"on\"");
  need(s.outputOff, "\"output\" \"off\"");
  if (!missing.isEmpty())
  {
    if (sets)
      d.readOnly = missing;
    for (QByteArray *command : { &s.voltage, &s.current, &s.ovp, &s.ocp, &s.outputQuery, &s.outputOn, &s.outputOff, &s.mode })
      command->clear();
  }
  s.errors = root.flag("errors");
  d.supply = s;
}

void readValues(Fields &root, ScpiDescription &d, QString *error, QStringList &unknown)
{
  const QJsonArray values = root.value("values").toArray();
  if (values.isEmpty() || values.size() > kMaxValues)
    root.fail("values", QStringLiteral("a list of 1 to %1 values is expected").arg(kMaxValues));
  else
    for (const QJsonValue &value : values)
      readValue(value, d, error, unknown);
  if (std::none_of(d.queries.cbegin(), d.queries.cend(), [](const ScpiDescription::Query &q) { return q.every == 1; }))
    root.fail("values", QStringLiteral("one of them has to be asked in every round"));
}

void readInit(Fields &root, ScpiDescription &d)
{
  d.initSettleMs = root.number("initSettle", 0, 0, 10000);
  if (!root.has("init"))
    return;
  const QJsonArray list = root.value("init").toArray();
  if (list.isEmpty() || list.size() > kInitAtMost)
    root.fail("init", QStringLiteral("a list of 1 to %1 commands is expected").arg(kInitAtMost));
  for (const QJsonValue &item : list)
  {
    const QString text = item.toString().trimmed();
    const QByteArray command = text.toLatin1();
    if (text.isEmpty() || !isPrintableAscii(text) || Scpi::isQuery(command))
      root.fail("init", QStringLiteral("commands without an answer are expected"));
    else if (const QString why = ScpiDescription::notAtStart(command); !why.isEmpty())
      root.fail("init", text + QStringLiteral(": ") + why);
    d.init << command;
  }
}

void readKey(const QJsonValue &json, int number, ScpiDescription &d, QString *error, QStringList &unknown)
{
  Fields f(json.toObject(), QStringLiteral("key %1 ").arg(number), error);
  ScpiDescription::Key k;
  k.name = f.text("key");
  k.label = QString::fromLatin1(f.line("label"));
  k.command = f.line("command");
  k.settleMs = f.number("settle", 0, 0, 10000);
  if (k.name.isEmpty() == k.label.isEmpty())
    f.fail("key", QStringLiteral("either this or a \"label\" is expected"));
  else if (!k.label.isEmpty())
  {
    // the label is in QTDMM:KEY's list too
    if (k.label.size() > kLabelAtMost || std::any_of(k.label.cbegin(), k.label.cend(), [](QChar c) { return QStringLiteral("\"',;").contains(c); }))
      f.fail("label", QStringLiteral("up to %1 characters without quotes, comma and semicolon are possible").arg(kLabelAtMost));
    k.name = DmmDecoder::kOwnKey + k.label.toLower();
  }
  else if (!DmmDecoder::keyNames().contains(k.name))
    f.fail("key", QStringLiteral("no key QtDMM knows, use \"label\" for one of its own: ") + k.name);
  if (d.key(k.name))
    f.fail(k.label.isEmpty() ? "key" : "label", QStringLiteral("it is there twice"));
  if (k.command.isEmpty() || Scpi::isQuery(k.command))
    f.fail("command", QStringLiteral("a command without an answer is expected"));
  unknown << f.unknown();
  d.keys << k;
}

void readKeys(Fields &root, ScpiDescription &d, QString *error, QStringList &unknown)
{
  d.errors = root.flag("errors");
  d.confirm = root.line("confirm");
  if (!d.confirm.isEmpty() && !Scpi::isQuery(d.confirm))
    root.fail("confirm", QStringLiteral("a question ending in ? is expected"));
  if (d.confirm.isEmpty())
  {
    const auto f = std::find_if(d.values.cbegin(), d.values.cend(), [](const ScpiDescription::Value &v) { return !v.function.isEmpty(); });
    d.confirm = f == d.values.cend() ? QByteArrayLiteral("*OPC?") : f->function;
  }
  if (!root.has("keys"))
    return;
  if (!root.value("keys").isArray())
    root.fail("keys", QStringLiteral("a list is expected"));
  int number = 0;
  for (const QJsonValue &key : root.value("keys").toArray())
    readKey(key, ++number, d, error, unknown);
  if (std::count_if(d.keys.cbegin(), d.keys.cend(), [](const ScpiDescription::Key &k) { return !k.label.isEmpty(); }) > kOwnKeysAtMost)
    root.fail("keys", QStringLiteral("at most %1 with a label are possible").arg(kOwnKeysAtMost));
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
    const bool supply = root.has("supply");
    if (supply)
      d.type = DeviceType::PowerSupply;
    if (const QString type = root.text("type"); !type.isEmpty())
    {
      if (const auto known = DeviceType::fromId(type))
        d.type = *known;
      else
        root.fail("type", QStringLiteral("no kind of device: ") + type);
    }
    readIdn(root, d);
    d.interval = supply ? root.number("interval", kSupplyInterval, 50, kSupplyIntervalAtMost) : root.number("interval", d.interval, 50, kIntervalAtMost);
    readSerial(root, d, &why, left);
    if (root.has("values") && supply)
      root.fail("supply", QStringLiteral("\"values\" cannot be given too"));
    else if (supply)
      readSupply(root, d, &why, left);
    else
      readValues(root, d, &why, left);
    readKeys(root, d, &why, left);
    readInit(root, d);
    left << root.unknown();
  }
  if (unknown)
    *unknown = left;
  if (error)
    *error = why;
  return why.isEmpty() ? std::optional<ScpiDescription>(d) : std::nullopt;
}

const ScpiDescription::Key *ScpiDescription::key(const QString &name) const
{
  const auto it = std::find_if(keys.cbegin(), keys.cend(), [&](const Key &k) { return k.name == name; });
  return it == keys.cend() ? nullptr : &*it;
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
  info.channels = supply ? supply->channelCount() * DecoderScpiPsu::kValuesPerChannel : int(values.size());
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
    const QString prefix = QDir::toNativeSeparators(path) + QStringLiteral(": ");
    if (error.isEmpty())
      if (const auto description = fromJson(file.readAll(), &error, &unknown);
          description && add(*description, &error) && !description->readOnly.isEmpty())
        problems << prefix + QStringLiteral("the supply is only measured, not set: %1 is missing").arg(description->readOnly);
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

QStringList ScpiDescription::modelsForIdn(const QString &response)
{
  const QString answer = plainIdn(response);
  QList<std::pair<qsizetype, QString>> matches;
  for (const auto &d : loaded())
  {
    qsizetype longest = 0;
    for (const QString &idn : d->idn)
      if (answer.startsWith(idn, Qt::CaseInsensitive))
        longest = qMax(longest, idn.size());
    if (longest > 0)
      matches.append({ longest, d->vendor + ' ' + d->model });
  }
  std::stable_sort(matches.begin(), matches.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  QStringList names;
  for (const auto &match : std::as_const(matches))
    names << match.second;
  return names;
}

QString ScpiDescription::notAtStart(const QByteArray &command)
{
  static const QStringList levels { "SOUR", "SOURCE", "LEV", "LEVEL", "IMM", "IMMEDIATE", "AMPL", "AMPLITUDE" };
  static const QStringList setpoints { "VOLT", "VOLTAGE", "CURR", "CURRENT", "POW", "POWER" };
  static const QStringList loads { "INP", "INPUT", "LOAD" };
  static const QStringList outputs { "OUT", "OP", "OPALL" };
  for (const QString &unit : QString::fromLatin1(command).toUpper().split(';'))
  {
    const QString header = unit.simplified().section(' ', 0, 0);
    if (header == QLatin1String("*RST") || header == QLatin1String("*RCL"))
      return QStringLiteral("it changes all settings at each connecting");
    // the names without channel numbers: "OUTP2:STAT" is OUTP, STAT
    QStringList names = header.split(':', Qt::SkipEmptyParts);
    for (QString &name : names)
      while (!name.isEmpty() && name.back().isDigit())
        name.chop(1);
    if (names.isEmpty())
      continue;
    if (names.size() > 1 && names.first().startsWith(QLatin1String("SYST")) && names.last().startsWith(QLatin1String("PRES")))
      return QStringLiteral("it changes all settings at each connecting");
    if (names.size() > 1 && (names.last() == QLatin1String("STAT") || names.last() == QLatin1String("STATE")) && loads.contains(names.at(names.size() - 2)))
      names.removeLast();
    if (loads.contains(names.last())
        || std::any_of(names.cbegin(), names.cend(), [](const QString &n) { return n.startsWith(QLatin1String("OUTP")) || outputs.contains(n); }))
      return QStringLiteral("it switches an output or a load at each connecting");
    names.removeIf([](const QString &n) { return levels.contains(n); });
    if ((names.size() == 1 && setpoints.contains(names.first())) || (!names.isEmpty() && names.first().startsWith(QLatin1String("APPL"))))
      return QStringLiteral("it sets an output at each connecting");
  }
  return {};
}
