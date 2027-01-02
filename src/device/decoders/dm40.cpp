// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/dm40.h"

#include <cmath>

#include "core/siprefix.h"
#include "device/scpi/scpi.h"

// From opendm40's SCPI reference and the answers dmm-tools recorded from a
// DM40C (opendm40 0.4.1); no device tried here, hence the "*".
static const bool registered = []() {
  DmmDecoder::addConfig({"Alientek", "DM40A *", "", 9600, FrameFormat::OpenDM40, 8, 1, 1, 0, 60000, 0, 0, 0});
  DmmDecoder::addConfig({"Alientek", "DM40B *", "", 9600, FrameFormat::OpenDM40, 8, 1, 1, 0, 60000, 0, 0, 0});
  DmmDecoder::addConfig({"Alientek", "DM40C *", "", 9600, FrameFormat::OpenDM40, 8, 1, 1, 0, 60000, 0, 0, 0});
  return true;
}();

namespace
{
/// The answers of kPoll in their order; those behind the value may be missing.
enum Field { Conf, TempUnit, VoltAuto, CurrAuto, ResAuto, CapAuto, FreqAuto, Statistics, Value, PowVoltRange, PowCurrRange, VoltCoupling, CurrCoupling, Logger };
constexpr int kNeeded = Value + 1;
const char kPoll[] = "CONF?;UNIT:TEMP?;VOLT:RANG:AUTO?;CURR:RANG:AUTO?;RES:RANG:AUTO?;CAP:RANG:AUTO?;FREQ:RANG:AUTO?;"
                     "CALC:AVER:STAT?;READ?;POW:VOLT:RANG?;POW:CURR:RANG?;VOLT:COUP?;CURR:COUP?;LOG:STAT?";

/// How the meter writes a value: in which unit, with how many decimals.
struct Shown
{
  QString prefix;
  int     decimals = 0;
};

/// The prefix the meter shows a range of @p unit in.
QString prefixOf(const QString &unit, double range)
{
  if (unit == "V")
    return range < 1 ? "m" : "";
  if (unit == "A")
    return range < 0.01 ? "µ" : range < 1 ? "m" : "";
  if (unit == "F")
    return range < 1e-6 ? "n" : "µ";
  return range < 1e3 ? "" : range < 1e6 ? "k" : "M";   // Ohm, Hz
}

/// By range and last digit of CONF?.
Shown shownAs(const Scpi::Function &f, const QStringList &conf)
{
  if (f.unit == "C" || f.unit == "dF")
    return { {}, 1 };
  if (f.special == "DI")
    return { {}, 4 };
  if (f.special == "BUZ")
    return { {}, 2 };
  const double range = Scpi::number(conf.value(0)).value;
  const double step = Scpi::number(conf.value(1)).value;
  Shown s { prefixOf(f.unit, range), 4 };
  if (std::isfinite(step) && step > 0)
    s.decimals = qBound(0, int(std::lround(-std::log10(step / SiPrefix::factor(s.prefix)))), 9);
  return s;
}

/// The power meter: by the product of its two ranges ("AUTO,+6.000000E+02").
Shown powerShownAs(const QString &volts, const QString &amps)
{
  const double full = Scpi::number(Scpi::list(volts).value(1)).value * Scpi::number(Scpi::list(amps).value(1)).value;
  if (!std::isfinite(full) || full <= 0)
    return { {}, 3 };
  const QString prefix = full < 1 ? "m" : full < 9000 ? "" : "k";
  return { prefix, qBound(0, 4 - int(std::floor(std::log10(full / SiPrefix::factor(prefix)))), 9) };
}

/// Autorange or fixed, of the function that has ranges.
QString rangeMode(const Scpi::Function &f, const QStringList &fields)
{
  int field = -1;
  if (f.unit == "V" && f.special != "DI")
    field = VoltAuto;
  else if (f.unit == "A")
    field = CurrAuto;
  else if (f.special == "OH")
    field = ResAuto;
  else if (f.unit == "F")
    field = CapAuto;
  else if (f.unit == "Hz")
    field = FreqAuto;
  return field < 0 ? QString() : fields[field] == "1" ? QStringLiteral("AUTO") : QStringLiteral("MANU");
}
}   // namespace

DecoderDM40::DecoderDM40(FrameFormat::DataFormat df)
  : DecoderScpi(df, { { .query = kPoll } })
{
  m_name = "opendm40";
}

int DecoderDM40::answerWaitMs() const
{
  // behind the port's own wait
  return DecoderScpi::answerWaitMs() > 0 ? kPortWaitMs + 100 : 0;
}

QByteArray DecoderDM40::pollRequest() const
{
  const QByteArray request = DecoderScpi::pollRequest();
  return m_noValue && request.startsWith(kPoll) ? "*CLS;" + request : request;
}

QByteArray DecoderDM40::keyRequest(const QString &key) const
{
  // what the queue has from the last reading is none of the key's
  const QByteArray command = functionCommand(key);
  return command.isEmpty() ? command : "*CLS;" + command;
}

std::optional<DmmDecoder::DmmResponse> DecoderDM40::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(asked);   // only the poll has this many parts
  const QStringList fields = line.split(u';');   // no answer of these has one inside its quotes
  if (fields.size() < kNeeded || (fields[TempUnit] != "C" && fields[TempUnit] != "F"))
    return std::nullopt;
  const QString conf = Scpi::unquote(fields[Conf]);
  const QString name = conf.section(' ', 0, 0);
  Scpi::Function f = name == "POW" ? Scpi::Function { "W", {} } : Scpi::function(conf);
  if (!f.isValid())
    return std::nullopt;
  if (f.special == "TE" && fields[TempUnit] == "F")
    f.unit = "dF";
  // the coupling the meter chose: not known from CONF?
  if (name.endsWith(QLatin1String(":AUTO")))
    f.special = Scpi::list(fields.value(f.unit == "V" ? VoltCoupling : CurrCoupling)).value(1);

  const Shown shown = f.unit == "W" ? powerShownAs(fields.value(PowVoltRange), fields.value(PowCurrRange))
                                    : shownAs(f, Scpi::list(conf.section(' ', 1)));
  Scpi::Number n = Scpi::number(fields[Value]);
  if (n.kind == Scpi::Number::Kind::Invalid)
    return std::nullopt;
  if (n.kind == Scpi::Number::Kind::Overload && fields.value(Logger) == "1")
    n.kind = Scpi::Number::Kind::NotANumber;
  m_noValue = n.kind == Scpi::Number::Kind::NotANumber;
  DmmResponse result;
  result.range = rangeMode(f, fields);
  DmmChannel &main = result.main();
  main.id = id;
  main.special = f.special;
  main.unit = shown.prefix + f.unit;
  if (n.kind == Scpi::Number::Kind::NotANumber)
  {
    // it settles, the function changed meanwhile, or the data logger runs
    main.val = QStringLiteral("----");
    main.noValue = true;
    return result;
  }
  result.showBar = true;
  if (n.kind == Scpi::Number::Kind::Overload)
  {
    main.val = n.negative() ? QStringLiteral("-OL") : QStringLiteral("OL");
    return result;
  }
  main.dval = n.value;
  // with its high resolution the meter shows a digit more than its counts
  if (!result.range.isEmpty())
    main.full = Scpi::number(Scpi::list(conf.section(' ', 1)).value(0)).value;
  main.val = QString::number(n.value / SiPrefix::factor(shown.prefix), 'f', shown.decimals);
  // rounded to zero from below: the meter shows no sign
  if (main.val.startsWith('-') && main.val.toDouble() == 0)
    main.val.remove(0, 1);
  return result;
}
