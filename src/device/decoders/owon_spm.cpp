// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/owon_spm.h"

#include <QRegularExpression>

#include <cmath>
#include <utility>

#include "core/siprefix.h"

// OWON SPM series, from OWON's SPM programming manual; the SPM6103 tried
// on a device (11/2026), the others not yet, hence their "*". USB CDC
// serial, 115200 as TestController uses; 4½ digits
// in the multimeter (200.00 Ohm, 2.0000 V): 20000 counts.
static const bool registered = []() {
  DmmDecoder::addConfig({"OWON", "SPM3051 *", "", 115200, FrameFormat::OwonSPM, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"OWON", "SPM6053 *", "", 115200, FrameFormat::OwonSPM, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"OWON", "SPM3103 *", "", 115200, FrameFormat::OwonSPM, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"OWON", "SPM6103", "", 115200, FrameFormat::OwonSPM, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 4});
  // SPE series: the same supply without the multimeter (SPE6053, SPE6103
  // tried by others: github.com/Xorlent/OWON-SPE6053, kakuteki/owon-spe6103-mcp)
  // P4000 series: RS-232 (USB module optional), the same commands but U and
  // I asked one by one (HKJ's TestController, Owon P4xxxx.txt); the baud rate
  // is the user's, 9600 until known
  DmmDecoder::addConfig({"OWON", "P4305 *", "", 9600, FrameFormat::OwonP4000, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "P4603 *", "", 9600, FrameFormat::OwonP4000, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "SPE3051 *", "", 115200, FrameFormat::OwonSPE, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "SPE3102 *", "", 115200, FrameFormat::OwonSPE, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "SPE3103 *", "", 115200, FrameFormat::OwonSPE, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "SPE6053 *", "", 115200, FrameFormat::OwonSPE, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "SPE6102 *", "", 115200, FrameFormat::OwonSPE, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"OWON", "SPE6103 *", "", 115200, FrameFormat::OwonSPE, 8, 1, 1, 0, 20000, 0, 0, 0, "", "", 3});
  return true;
}();

namespace
{
// The supply's answer to MEAS:ALL:INFO?: U I P OV OC OT mode
constexpr int kSupplyFields = 7;
// The multimeter's answer to CONF:ALL?: function,value,AUTO|Manual,range
constexpr int kMultimeterFields = 4;

QStringList supplyFields(const QString &line)
{
  static const QRegularExpression kSeparators(QStringLiteral("[\\s,]+"));
  return line.split(kSeparators, Qt::SkipEmptyParts);
}

bool isSupply(const QStringList &f)
{
  if (f.size() != kSupplyFields)
    return false;
  bool ok = false;
  f[0].toDouble(&ok);
  return ok;
}

bool isMultimeter(const QStringList &f)
{
  return f.size() == kMultimeterFields && !f[0].isEmpty() && f[0][0].isLetter();
}

// 1|ON a fault, 0|OFF none
bool on(const QString &field)
{
  return field == QLatin1String("1") || field.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0;
}

// A multimeter function of CONF:ALL?: its decoder special and base unit
struct Function
{
  const char *name;
  const char *special;
  const char *unit;
};

constexpr Function kFunctions[] = {
  { "VOLT:DC", "DC", "V" },    { "VOLT:AC", "AC", "V" }, { "CURR:DC", "DC", "A" },  { "CURR:AC", "AC", "A" },
  { "RES", "OH", "Ohm" },      { "CAP", "CA", "F" },     { "DIOD", "DI", "V" },     { "CONT", "BUZ", "Ohm" },
};

const Function *function(const QString &name)
{
  for (const Function &f : kFunctions)
    if (name.compare(QLatin1String(f.name), Qt::CaseInsensitive) == 0)
      return &f;
  return nullptr;
}

// The unit as the multimeter writes it, in QtDMM's spelling: "KOhm" and
// "kΩ" are "kOhm", "uF" is "µF"
QString unitOf(QString unit)
{
  unit.replace(QStringLiteral("Ω"), QStringLiteral("Ohm"));
  unit.replace(QStringLiteral("ohm"), QStringLiteral("Ohm"));
  if (unit.startsWith('K'))
    unit[0] = 'k';
  if (unit.startsWith('u'))
    unit[0] = QChar(0x00B5);
  return unit;
}
}   // namespace

QList<DecoderScpi::Step> DecoderOwonSPM::stepsFor(FrameFormat::DataFormat df)
{
  QList<Step> steps = { { "MEAS:ALL:INFO?" },
                        { "OUTP?", {}, 0, 3, false, true },
                        { "VOLT?", {}, 0, 4, false, true },
                        { "CURR?", {}, 0, 4, false, true },
                        { "VOLT:LIM?", {}, 0, 8, false, true },
                        { "CURR:LIM?", {}, 0, 8, false, true } };
  // the SPE has no multimeter
  if (df == FrameFormat::OwonSPM)
    steps.insert(1, { "CONF:ALL?" });
  // the P4000 answers U and I one by one; MEAS:VOLT? gives no reading itself
  if (df == FrameFormat::OwonP4000)
  {
    steps[0] = { "MEAS:VOLT?", {}, 0, 1, false, true };
    steps.insert(1, { "MEAS:CURR?" });
  }
  return steps;
}

DecoderOwonSPM::DecoderOwonSPM(FrameFormat::DataFormat df)
  : DecoderScpi(df, stepsFor(df))
{
  m_name = "OwonSPM";
}

bool DecoderOwonSPM::isFrame(QByteArrayView line) const
{
  const QString text = QString::fromLatin1(line);
  bool numeric = false;
  text.trimmed().toDouble(&numeric);
  const QString state = text.trimmed();
  const bool outputState = state == QLatin1String("0") || state == QLatin1String("1")
                           || state.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0
                           || state.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0;
  return numeric || outputState || isSupply(supplyFields(text)) || isMultimeter(text.split(','));
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonSPM::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  // Control-query replies are status, never a DMM response (avoids clearing the LCD).
  const QByteArray query = asked.query.toUpper();
  // (the supply's front reads them from MeterConnection::scpiAnswer)
  if (query == QByteArrayLiteral("VOLT?") || query == QByteArrayLiteral("CURR?") || query == QByteArrayLiteral("OUTP?")
      || query == QByteArrayLiteral("VOLT:LIM?") || query == QByteArrayLiteral("CURR:LIM?"))
    return std::nullopt;
  // P4000: the voltage, then the current makes the reading (P = U·I; no
  // protection or mode in these answers: mode -1 tells nothing)
  if (query == QByteArrayLiteral("MEAS:VOLT?") || query == QByteArrayLiteral("MEAS:CURR?"))
  {
    bool ok = false;
    const double value = line.trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(value))
      return std::nullopt;
    if (query == QByteArrayLiteral("MEAS:VOLT?"))
    {
      m_p4Voltage = value;
      return std::nullopt;
    }
    if (!m_p4Voltage)
      return std::nullopt;
    const double u = *std::exchange(m_p4Voltage, std::nullopt);
    return decodeSupply({ QString::number(u, 'f', 3), QString::number(value, 'f', 3), QString::number(u * value, 'f', 3),
                          QStringLiteral("0"), QStringLiteral("0"), QStringLiteral("0"), QStringLiteral("-1") });
  }
  // the answers tell what they are; a line that is neither (an echo, an
  // error, before the answer in the frame) gives nothing
  if (const QStringList f = supplyFields(line); isSupply(f))
    return decodeSupply(f);
  if (const QStringList f = line.split(','); isMultimeter(f))
    return decodeMultimeter(f);
  return std::nullopt;
}

bool DecoderOwonSPM::supplyValues(const DmmResponse &response, double &voltage, double &current, double &power)
{
  bool haveVoltage = false, haveCurrent = false, havePower = false;
  for (const DmmChannel &channel : response.channels)
  {
    if (channel.id == Voltage) { voltage = channel.dval; haveVoltage = true; }
    else if (channel.id == Current) { current = channel.dval; haveCurrent = true; }
    else if (channel.id == Power) { power = channel.dval; havePower = true; }
  }
  return haveVoltage && haveCurrent && havePower;
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonSPM::decodeSupply(const QStringList &f)
{
  struct Column
  {
    Value id;
    const char *unit;
    QString name;
  };
  const Column columns[] = { { Voltage, "V", tr("Voltage") }, { Current, "A", tr("Current") }, { Power, "W", tr("Power") } };
  QVector<DmmChannel> channels;
  for (int i = 0; i < 3; ++i)
  {
    bool ok = false;
    const double value = f[i].toDouble(&ok);
    if (!ok || !std::isfinite(value))
      return std::nullopt;
    DmmChannel c;
    c.id = columns[i].id;
    c.val = SiPrefix::withoutLeadingZeros(f[i].startsWith('+') ? f[i].mid(1) : f[i]);
    c.dval = value;
    c.unit = QString::fromLatin1(columns[i].unit);
    c.special = QStringLiteral("DC");
    c.name = columns[i].name;
    channels.append(c);
  }
  DmmResponse result;
  result.channels = channels;   // never empty: main() stays valid

  bool output = false;
  const int mode = f[6].toInt();
  if (mode >= 0 && mode <= 3)
  {
    output = mode != 0;
    Q_EMIT powerStatus(output, mode);
  }

  // a protection that tripped, or a failure: the reading's error
  QStringList errors;
  if (on(f[3]))
    errors << QStringLiteral("OVP");
  if (on(f[4]))
    errors << QStringLiteral("OCP");
  if (on(f[5]))
    errors << QStringLiteral("OTP");
  if (f[6].toInt() == 3)
    errors << tr("Failure");
  result.error = errors.join(' ');
  return result;
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonSPM::decodeMultimeter(const QStringList &f)
{
  const Function *fn = function(f[0].trimmed());
  if (!fn)
    return std::nullopt;
  m_result = {};
  DmmChannel &main = m_result.main();
  main.id = Multimeter;
  main.name = tr("Multimeter");
  main.special = QString::fromLatin1(fn->special);
  const QString mode = f[2].trimmed();
  m_result.range = mode.compare(QLatin1String("AUTO"), Qt::CaseInsensitive) == 0     ? QStringLiteral("AUTO")
                   : mode.compare(QLatin1String("Manual"), Qt::CaseInsensitive) == 0 ? QStringLiteral("MANU")
                                                                                      : QString();

  // "+000.26Ohm": the number as shown, then the unit with its prefix
  static const QRegularExpression valueAndUnit(QStringLiteral("^([+-]?[0-9.]+(?:[eE][+-]?[0-9]+)?)\\s*(.*)$"));
  const QString text = f[1].trimmed();
  const QRegularExpressionMatch m = valueAndUnit.match(text);
  if (!m.hasMatch())
  {
    // no number: an overload ("OL", "+OL.000V" - not seen yet), else nothing shown
    static const QRegularExpression unitAfterOl(QStringLiteral("OL[.0-9]*\\s*(.*)$"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch ol = unitAfterOl.match(text);
    if (ol.hasMatch())
    {
      main.val = QStringLiteral("OL");
      main.unit = ol.captured(1).isEmpty() ? QString::fromLatin1(fn->unit) : unitOf(ol.captured(1));
      main.dval = 0;
      return m_result;
    }
    main.val = QStringLiteral("----");
    main.unit = QString::fromLatin1(fn->unit);
    main.noValue = true;
    return m_result;
  }
  QString number = m.captured(1);
  if (number.startsWith('+'))
    number.remove(0, 1);
  bool ok = false;
  const double shown = number.toDouble(&ok);
  if (!ok || !std::isfinite(shown))
    return std::nullopt;
  main.unit = m.captured(2).isEmpty() ? QString::fromLatin1(fn->unit) : unitOf(m.captured(2));
  main.val = SiPrefix::withoutLeadingZeros(number);
  main.dval = shown * SiPrefix::factor(SiPrefix::split(main.unit).prefix);
  return m_result;
}
