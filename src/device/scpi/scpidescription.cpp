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
#include "device/decoders/rigol_dg.h"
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

/// Reads the lines of a supply or generator. With several channels each has
/// to name its channel, unless a "select" goes out before it.
struct ChannelLines
{
  bool needsChannel = false;

  QByteArray checked(Fields &fields, const char *key, const QByteArray &line) const
  {
    // without the channel it would be for whichever one is chosen
    if (needsChannel && !line.isEmpty() && !line.contains("{ch}"))
      fields.fail(key, QStringLiteral("with several channels {ch} is expected for the channel's number, here or in a supply's or load's \"select\""));
    return line;
  }
  QByteArray question(Fields &fields, const char *key) const
  {
    const QByteArray line = fields.line(key);
    if (!line.isEmpty() && !Scpi::isQuery(line))
      fields.fail(key, QStringLiteral("a question ending in ? is expected"));
    return checked(fields, key, line);
  }
  /// A command without its value.
  QByteArray setting(Fields &fields, const char *key) const
  {
    const QByteArray line = fields.line(key);
    if (std::any_of(line.cbegin(), line.cend(), [](char c) { return c == ' ' || c == ';' || c == '?'; }))
      fields.fail(key, QStringLiteral("a command without its value is expected, \"?\" behind it reads it back"));
    return checked(fields, key, line);
  }
  QByteArray switching(Fields &fields, const char *key) const
  {
    const QByteArray line = fields.line(key);
    if (Scpi::isQuery(line))
      fields.fail(key, QStringLiteral("a command without an answer is expected"));
    return checked(fields, key, line);
  }
};

/// The command that chooses a channel; it goes out before every question.
QByteArray readSelect(Fields &f)
{
  const QByteArray select = f.line("select");
  if (!select.isEmpty() && (Scpi::isQuery(select) || !select.contains("{ch}")))
    f.fail("select", QStringLiteral("a command with {ch} for the channel's number is expected"));
  else if (!ScpiDescription::notAtStart(select).isEmpty())
    f.fail("select", QStringLiteral("it must not set or switch anything"));
  return select;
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

  s.select = readSelect(f);

  const ChannelLines lines { s.channels.size() > 1 && s.select.isEmpty() };
  Fields measure(f.object("measure"), QStringLiteral("\"supply\" \"measure\" "), error);
  s.measureVoltage = lines.question(measure, "voltage");
  s.measureCurrent = lines.question(measure, "current");
  if (s.measureVoltage.isEmpty())
    measure.fail("voltage", QStringLiteral("it is missing"));
  if (s.measureCurrent.isEmpty())
    measure.fail("current", QStringLiteral("it is missing"));
  s.voltage = lines.setting(f, "voltage");
  s.current = lines.setting(f, "current");
  s.ovp = lines.setting(f, "ovp");
  s.ocp = lines.setting(f, "ocp");
  s.mode = lines.question(f, "mode");
  Fields output(f.object("output"), QStringLiteral("\"supply\" \"output\" "), error);
  s.outputQuery = lines.question(output, "query");
  s.outputOn = lines.switching(output, "on");
  s.outputOff = lines.switching(output, "off");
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

/// A channel of a load; a rating it lacks is 0.
ScpiLoad::Channel readLoadChannel(const QJsonValue &json, int number, QString *error, QStringList &unknown)
{
  Fields f(json.toObject(), QStringLiteral("\"load\" channel %1 ").arg(number), error);
  ScpiLoad::Channel c;
  c.name = f.text("name");
  if (c.name.isEmpty())
    c.name = QStringLiteral("CH%1").arg(number);
  for (const auto &[key, rating] : { std::pair<const char *, double *>{ "iMax", &c.iMax }, { "uMax", &c.uMax }, { "pMax", &c.pMax },
                                     { "rMin", &c.rMin }, { "rMax", &c.rMax } })
  {
    *rating = f.real(key, 0);
    if (f.has(key) && *rating <= 0)
      f.fail(key, QStringLiteral("a number above 0 is expected"));
  }
  if (f.has("rMax") && c.rMax <= c.rMin)
    f.fail("rMax", QStringLiteral("a number above \"rMin\" is expected"));
  unknown << f.unknown();
  return c;
}

void readLoad(Fields &root, ScpiDescription &d, QString *error, QStringList &unknown)
{
  using Mode = ElectronicLoad::Mode;
  // per mode: its word's field, its setpoint's and the rating that limits it
  static const char *const kWords[] = { "cc", "cv", "cr", "cp" };
  static const char *const kSetpoints[] = { "current", "voltage", "resistance", "power" };
  static const char *const kRatings[] = { "iMax", "uMax", "rMax", "pMax" };
  Fields f(root.object("load"), QStringLiteral("\"load\" "), error);
  ScpiLoad s;

  f.has("channels");
  const QJsonArray channels = f.value("channels").toArray();
  if (channels.isEmpty() || channels.size() > ElectronicLoad::kMaxChannels)
    f.fail("channels", QStringLiteral("a list of 1 to %1 channels is expected").arg(ElectronicLoad::kMaxChannels));
  else
    for (const QJsonValue &channel : channels)
      s.channels << readLoadChannel(channel, int(s.channels.size()) + 1, error, unknown);
  s.select = readSelect(f);

  const ChannelLines lines { s.channels.size() > 1 && s.select.isEmpty() };
  Fields measure(f.object("measure"), QStringLiteral("\"load\" \"measure\" "), error);
  s.measureVoltage = lines.question(measure, "voltage");
  s.measureCurrent = lines.question(measure, "current");
  s.measurePower = lines.question(measure, "power");
  if (s.measureVoltage.isEmpty())
    measure.fail("voltage", QStringLiteral("it is missing"));
  if (s.measureCurrent.isEmpty())
    measure.fail("current", QStringLiteral("it is missing"));
  Fields mode(f.object("mode"), QStringLiteral("\"load\" \"mode\" "), error);
  s.mode = lines.setting(mode, "set");
  for (Mode m : ElectronicLoad::kAllModes)
  {
    s.words[size_t(m)] = mode.line(kWords[int(m)]);
    s.setpoints[size_t(m)] = lines.setting(f, kSetpoints[int(m)]);
  }
  Fields input(f.object("input"), QStringLiteral("\"load\" \"input\" "), error);
  s.inputQuery = lines.question(input, "query");
  s.inputOn = lines.switching(input, "on");
  s.inputOff = lines.switching(input, "off");
  if (!s.inputOff.isEmpty() && s.inputOn.compare(s.inputOff, Qt::CaseInsensitive) == 0)
    input.fail("off", QStringLiteral("it is the same as \"on\""));
  unknown << f.unknown() << measure.unknown() << mode.unknown() << input.unknown();

  // everything or nothing, as a supply: no setpoint without its limit and its
  // mode, no input that cannot be switched off and seen to be off
  QString missing;
  auto need = [&missing](bool there, const QString &what)
  {
    if (!there && missing.isEmpty())
      missing = QStringLiteral("\"load\" ") + what;
  };
  bool sets = !(s.inputOn + s.inputOff + s.mode).isEmpty();
  bool any = false;
  for (Mode m : ElectronicLoad::kAllModes)
  {
    if (s.setpoints[size_t(m)].isEmpty())
      continue;
    sets = any = true;
    need(!s.words[size_t(m)].isEmpty(), QStringLiteral("\"mode\" \"%1\"").arg(QLatin1String(kWords[int(m)])));
    for (int ch = 0; ch < s.channelCount(); ++ch)
      need(s.channels[ch].limit(m) > 0, QStringLiteral("channel %1 \"%2\"").arg(ch + 1).arg(QLatin1String(kRatings[int(m)])));
  }
  need(any, QStringLiteral("\"current\""));
  need(!s.mode.isEmpty(), QStringLiteral("\"mode\" \"set\""));
  need(!s.inputQuery.isEmpty(), QStringLiteral("\"input\" \"query\""));
  need(!s.inputOn.isEmpty(), QStringLiteral("\"input\" \"on\""));
  need(!s.inputOff.isEmpty(), QStringLiteral("\"input\" \"off\""));
  if (!missing.isEmpty())
  {
    if (sets)
      d.readOnly = missing;
    for (QByteArray *command : { &s.mode, &s.inputQuery, &s.inputOn, &s.inputOff })
      command->clear();
    s.setpoints.fill({});
  }
  s.errors = root.flag("errors");
  d.load = s;
}

/// A channel of a generator; what it lacks for being set goes to @p missing.
FunctionGenerator::ChannelInfo readGeneratorChannel(const QJsonValue &json, int number, QString *error, QStringList &unknown, QString &missing)
{
  using Shape = FunctionGenerator::Shape;
  const QString where = QStringLiteral("\"generator\" channel %1 ").arg(number);
  Fields f(json.toObject(), where, error);
  FunctionGenerator::ChannelInfo c;
  c.name = f.text("name");
  if (c.name.isEmpty())
    c.name = QStringLiteral("CH%1").arg(number);
  c.fDigits = 8;
  c.fMin = f.real("fMin", 1e-6);
  if (c.fMin <= 0)
    f.fail("fMin", QStringLiteral("a number above 0 is expected"));

  // the shapes it has, each with its highest frequency
  Fields highest(f.object("fMax"), where + QStringLiteral("\"fMax\" "), error);
  c.shapes.clear();
  c.fMax.fill(0);
  for (int k = 0; k < FunctionGenerator::kBasicShapes; ++k)
  {
    const QByteArray name = FunctionGenerator::shapeName(Shape(k)).toLatin1();
    if (!highest.has(name))
      continue;
    c.shapes << Shape(k);
    c.fMax[size_t(k)] = highest.real(name, 0);
    if (c.fMax[size_t(k)] <= c.fMin)
      highest.fail(name, QStringLiteral("a number above \"fMin\" is expected"));
  }
  // a shape chosen on the device that QtDMM does not know: what all can do
  if (!c.shapes.isEmpty())
  {
    double lowest = c.fMax[size_t(c.shapes.first())];
    for (const Shape shape : std::as_const(c.shapes))
      lowest = qMin(lowest, c.fMax[size_t(shape)]);
    c.fMax[size_t(Shape::Arbitrary)] = lowest;
  }
  else if (f.has("fMax"))
    f.fail("fMax", QStringLiteral("at least one of sine, square, ramp and pulse is expected"));

  c.ampMin = f.real("ampMin", 0.01);
  c.ampMax = f.real("ampMax", 0);
  c.offsetMax = f.real("offsetMax", 0);
  if (c.ampMin <= 0)
    f.fail("ampMin", QStringLiteral("a number above 0 is expected"));
  if (f.has("ampMax") && c.ampMax <= c.ampMin)
    f.fail("ampMax", QStringLiteral("a number above \"ampMin\" is expected"));
  if (f.has("offsetMax") && c.offsetMax <= 0)
    f.fail("offsetMax", QStringLiteral("a number above 0 is expected"));
  for (const char *key : { "fMax", "ampMax", "offsetMax" })
    if (!f.has(key) && missing.isEmpty())
      missing = where + '"' + QLatin1String(key) + '"';
  unknown << f.unknown() << highest.unknown();
  return c;
}

void readGenerator(Fields &root, ScpiDescription &d, QString *error, QStringList &unknown)
{
  using Shape = FunctionGenerator::Shape;
  using Value = FunctionGenerator::Value;
  Fields f(root.object("generator"), QStringLiteral("\"generator\" "), error);
  ScpiGenerator g;
  QString missing;

  f.has("channels");
  const QJsonArray channels = f.value("channels").toArray();
  if (channels.isEmpty() || channels.size() > FunctionGenerator::kMaxChannels)
    f.fail("channels", QStringLiteral("a list of 1 to %1 channels is expected").arg(FunctionGenerator::kMaxChannels));
  else
    for (const QJsonValue &channel : channels)
      g.channels << readGeneratorChannel(channel, int(g.channels.size()) + 1, error, unknown, missing);

  const ChannelLines lines { g.channels.size() > 1 };
  auto value = [&g](Value v) -> QByteArray & { return g.values[size_t(v)]; };
  value(Value::Frequency) = lines.setting(f, "frequency");
  value(Value::Amplitude) = lines.setting(f, "amplitude");
  for (const char *key : { "frequency", "amplitude" })
    if (f.text(key).isEmpty())
      f.fail(key, QStringLiteral("it is missing"));
  g.amplitudeUnit = lines.setting(f, "amplitudeUnit");
  g.shape = lines.setting(f, "shape");
  value(Value::Offset) = lines.setting(f, "offset");
  value(Value::Duty) = lines.setting(f, "duty");
  value(Value::Symmetry) = lines.setting(f, "symmetry");
  for (FunctionGenerator::ChannelInfo &c : g.channels)
  {
    c.duty = !value(Value::Duty).isEmpty();
    c.symmetry = !value(Value::Symmetry).isEmpty();
  }

  Fields names(f.object("shapes"), QStringLiteral("\"generator\" \"shapes\" "), error);
  for (int k = 0; k < FunctionGenerator::kBasicShapes; ++k)
  {
    const QByteArray key = FunctionGenerator::shapeName(Shape(k)).toLatin1();
    if (!names.has(key))
      continue;
    const QByteArray name = names.line(key);
    if (name.isEmpty() || !std::all_of(name.cbegin(), name.cend(), [](char c) { return isalnum(uchar(c)) || c == '_'; }))
      names.fail(key, QStringLiteral("the shape's name as the instrument has it is expected"));
    g.shapeNames[size_t(k)] = name;
  }

  Fields output(f.object("output"), QStringLiteral("\"generator\" \"output\" "), error);
  g.outputQuery = lines.question(output, "query");
  g.outputOn = lines.switching(output, "on");
  g.outputOff = lines.switching(output, "off");
  if (!g.outputOff.isEmpty() && g.outputOn.compare(g.outputOff, Qt::CaseInsensitive) == 0)
    output.fail("off", QStringLiteral("it is the same as \"on\""));
  unknown << f.unknown() << names.unknown() << output.unknown();

  // everything or nothing, as for a supply; without the offset's command
  // QtDMM would not know how far the peaks go
  const bool sets = !(g.shape + value(Value::Offset) + value(Value::Duty) + value(Value::Symmetry) + g.outputOn + g.outputOff).isEmpty();
  auto need = [&missing](const QByteArray &line, const char *what)
  {
    if (line.isEmpty() && missing.isEmpty())
      missing = QStringLiteral("\"generator\" ") + QLatin1String(what);
  };
  need(g.shape, "\"shape\"");
  need(value(Value::Offset), "\"offset\"");
  need(g.outputQuery, "\"output\" \"query\"");
  need(g.outputOn, "\"output\" \"on\"");
  need(g.outputOff, "\"output\" \"off\"");
  if (!missing.isEmpty())
  {
    if (sets)
      d.readOnly = missing;
    for (QByteArray *command : { &g.shape, &value(Value::Offset), &value(Value::Duty), &value(Value::Symmetry), &g.outputQuery, &g.outputOn, &g.outputOff })
      command->clear();
  }
  d.generator = g;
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
    const bool generator = root.has("generator");
    const bool load = root.has("load");
    const bool outputs = supply || generator || load;
    if (supply)
      d.type = DeviceType::PowerSupply;
    else if (generator)
      d.type = DeviceType::FunctionGenerator;
    else if (load)
      d.type = DeviceType::ElectronicLoad;
    if (const QString type = root.text("type"); !type.isEmpty())
    {
      if (const auto known = DeviceType::fromId(type))
        d.type = *known;
      else
        root.fail("type", QStringLiteral("no kind of device: ") + type);
    }
    readIdn(root, d);
    d.interval = outputs ? root.number("interval", kSupplyInterval, 50, kSupplyIntervalAtMost) : root.number("interval", d.interval, 50, kIntervalAtMost);
    readSerial(root, d, &why, left);
    if (supply && generator)
      root.fail("supply", QStringLiteral("\"generator\" cannot be given too"));
    else if (load && (supply || generator))
      root.fail("load", QStringLiteral("\"supply\" or \"generator\" cannot be given too"));
    else if (root.has("values") && outputs)
      root.fail(supply ? "supply" : generator ? "generator" : "load", QStringLiteral("\"values\" cannot be given too"));
    else if (supply)
      readSupply(root, d, &why, left);
    else if (generator)
      readGenerator(root, d, &why, left);
    else if (load)
      readLoad(root, d, &why, left);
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
  info.channels = int(values.size());
  if (supply)
    info.channels = supply->channelCount() * DecoderScpiPsu::kValuesPerChannel;
  else if (generator)
    info.channels = generator->channelCount() * DecoderRigolDG::kValuesPerChannel;
  else if (load)
    info.channels = load->channelCount() * DecoderScpiPsu::kValuesPerChannel;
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
        problems << prefix + (description->generator ? QStringLiteral("the generator is only read, not set: %1 is missing")
                              : description->load    ? QStringLiteral("the load is only measured, not set: %1 is missing")
                                                     : QStringLiteral("the supply is only measured, not set: %1 is missing"))
                              .arg(description->readOnly);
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
