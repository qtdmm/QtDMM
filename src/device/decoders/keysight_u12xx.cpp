// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/keysight_u12xx.h"

#include "device/scpi/scpi.h"

// The models libsigrok's agilent-dmm knows; no meter at hand, so "*", but
// the U1282A is confirmed by a user (issue #603).
// Display counts from the data sheets' "counts" (U123x 6000, U124x 10000,
// U125x 50000, U127x 30000, U128x 60000).
static const bool registered = []() {
  DmmDecoder::addConfig({"Agilent", "U1231A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 6000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1232A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 6000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1233A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 6000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1241A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 10000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1241B *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 10000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1242A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 10000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1242B *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 10000, 0, 0, 0});
  DmmDecoder::addConfig({"Keysight", "U1241C *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 10000, 0, 0, 0});
  DmmDecoder::addConfig({"Keysight", "U1242C *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 10000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1251A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 50000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1251B *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 50000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1252A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 50000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1252B *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 50000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1253A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 50000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1253B *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 50000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1271A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 30000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1272A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 30000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "U1273A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 30000, 0, 0, 0});
  DmmDecoder::addConfig({"Keysight", "U1273AX *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 30000, 0, 0, 0});
  DmmDecoder::addConfig({"Keysight", "U1281A *", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 60000, 0, 0, 0});
  DmmDecoder::addConfig({"Keysight", "U1282A", "", 9600, FrameFormat::KeysightU12xx, 8, 1, 1, 0, 60000, 0, 0, 0});
  return true;
}();

DecoderKeysightU12xx::DecoderKeysightU12xx(FrameFormat::DataFormat df)
  // the function now and then even without a switch message, in case one
  // got lost (every 10 s at 5 Hz); the terminator as libsigrok sends it
  : DecoderScpi(df, { { .query = "CONF?", .every = 50 }, { .query = "FETC?" } }, QByteArrayLiteral("\n\r\n"))
{
  m_name = "KeysightU12xx";
}

bool DecoderKeysightU12xx::isFrame(QByteArrayView line) const
{
  // Not every line: a frame ends with the line of a FETC? answer, an NR3
  // number. Other lines (the CONF? answer, a switch message "*3", an error
  // "*E") stay in the buffer and come with the next value.
  return Scpi::isNr3(line);
}

bool DecoderKeysightU12xx::parseConf(const QString &conf, Function *f)
{
  *f = Function();
  // U124x/U125x/U128x: "VOLT:AC +6.000000E+00,+1.000000E-03", "TEMP:K CEL"
  if (conf.contains(' ') || !conf.contains(','))
  {
    f->what = Scpi::function(conf);
    return f->what.isValid();   // square wave out, switch counter, NCV: no reading
  }
  // U123x/U127x: "V,0,DC" - function, resolution, coupling
  const QStringList p = conf.split(',');
  const QString name = p[0];
  const QString coupling = p.size() > 2 ? p[2] : QString();
  struct Row { const char *name; const char *unit; double scale; };
  static const Row rows[] = {
    { "V", "V", 1 }, { "MV", "V", 1e-3 }, { "A", "A", 1 }, { "MA", "A", 1e-3 }, { "UA", "A", 1e-6 },
    { "FREQ", "Hz", 1 }, { "RES", "Ohm", 1 }, { "CAP", "F", 1 },
  };
  for (const Row &r : rows)
    if (name == QLatin1String(r.name))
    {
      f->what.unit = r.unit;
      f->scale = r.scale;
    }
  const QString &unit = f->what.unit;
  if (unit.isEmpty())
    return false;
  if (unit == "Ohm")
    f->what.special = "OH";
  else if (unit == "F")
    f->what.special = "CA";
  else if (unit == "Hz")
    f->what.special = "FR";
  else
    f->what.special = coupling == "AC" ? "AC" : coupling == "ACDC" ? "ACDC" : "DC";
  return true;
}

std::optional<DmmDecoder::DmmResponse> DecoderKeysightU12xx::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(asked);   // the answers tell what they are
  if (line.startsWith('*'))
  {
    // "*3": the rotary switch turned - another function, unknown until
    // CONF? says it; "*E": an error, nothing to read
    if (line.size() > 1 && line.at(1).isDigit())
    {
      m_function = Function();
      askSoon(0);
    }
    return std::nullopt;
  }
  if (line.startsWith('"') && line.endsWith('"') && line.size() > 2)
  {
    const QString conf = Scpi::unquote(line);
    // STAT? would answer digits only; CONF? starts with a letter. An
    // unknown function (square wave out, NCV) shows nothing until the
    // switch turns again
    if (conf.at(0).isLetter())
      parseConf(conf, &m_function);
    return std::nullopt;
  }
  if (!m_function.what.isValid())
    return std::nullopt;
  // FETC?: an NR3 number alone, ±9.9E37 for overload
  Scpi::Number n = Scpi::number(line);
  if ((n.kind != Scpi::Number::Kind::Value && n.kind != Scpi::Number::Kind::Overload) || !n.suffix.isEmpty())
    return std::nullopt;
  if (n.kind == Scpi::Number::Kind::Value)
    n.value *= m_function.scale;
  m_result = reading(n, m_function.what, id);
  m_result.showBar = true;
  return m_result;
}
