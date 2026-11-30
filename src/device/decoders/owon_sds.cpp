// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/owon_sds.h"

#include <QRegularExpression>

#include <cmath>

#include "core/siprefix.h"

// OWON SDS200 series over USBTMC (the port is the user's, the baud rate unused);
// the measurements show up to 4 digits.
static const bool registered = []() {
  DmmDecoder::addConfig({"OWON", "SDS215S", "", 115200, FrameFormat::OwonSDS, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 4});
  return true;
}();

namespace
{
// One value: its question, its name and the base unit when the scope shows none
struct Item
{
  DecoderOwonSDS::Value id;
  const char *query;
  const char *name;
  const char *unit;
  const char *shortName;   ///< how the answer starts ("F : ...")
};

const Item kItems[] = {
  { DecoderOwonSDS::Ch1Frequency, ":MEAS:CH1:FREQ?", QT_TRANSLATE_NOOP("DecoderOwonSDS", "CH1 Frequency"), "Hz", "F" },
  { DecoderOwonSDS::Ch1PeakToPeak, ":MEAS:CH1:PKPK?", QT_TRANSLATE_NOOP("DecoderOwonSDS", "CH1 Peak-to-peak"), "V", "Vpp" },
  { DecoderOwonSDS::Ch1Rms, ":MEAS:CH1:CYCR?", QT_TRANSLATE_NOOP("DecoderOwonSDS", "CH1 RMS"), "V", "TR" },
  { DecoderOwonSDS::Ch2PeakToPeak, ":MEAS:CH2:PKPK?", QT_TRANSLATE_NOOP("DecoderOwonSDS", "CH2 Peak-to-peak"), "V", "Vpp" },
};

QList<DecoderScpi::Step> itemPlan()
{
  QList<DecoderScpi::Step> steps;
  for (const Item &item : kItems)
    steps.append({ QByteArray(item.query) });
  // the generator's settings, read back now and then (a change on the
  // scope's keys); OwonSdsGenerator reads the answers
  for (const char *query : { ":FUNC?", ":FUNC:FREQ?", ":FUNC:AMPL?", ":FUNC:OFFS?", ":CHAN?" })
    steps.append({ QByteArray(query), {}, 0, 8, false, true });
  return steps;
}

// The scope's spelling of a unit in QtDMM's: "KHz" is "kHz", "us" is "µs"
QString unitOf(QString unit)
{
  if (unit.size() > 1 && unit.startsWith('K'))
    unit[0] = 'k';
  if (unit.size() > 1 && unit.startsWith('u'))
    unit[0] = QChar(0x00B5);
  return unit;
}
}   // namespace

DecoderOwonSDS::DecoderOwonSDS(FrameFormat::DataFormat df) : DecoderScpi(df, itemPlan())
{
  m_name = "OwonSDS";
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonSDS::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  QString text = line.trimmed();
  if (!text.endsWith(QLatin1String("->")))
    return std::nullopt;
  text.chop(2);
  QString shortName;
  if (const qsizetype colon = text.indexOf(':'); colon >= 0)
  {
    shortName = text.left(colon).trimmed();
    text = text.mid(colon + 1);
  }
  text = text.trimmed();

  // the question tells which value it is; without one (a test vector) the
  // answer's short name, taken as CH1
  const Item *item = nullptr;
  if (asked.isValid() && asked.step >= int(std::size(kItems)))
    return std::nullopt;   // the generator's settings, a queued question
  if (asked.isValid())
  {
    item = &kItems[asked.step];
    // an answer of another question (one that came late) is no value of this one
    if (!shortName.isEmpty() && shortName != QLatin1String(item->shortName))
      return std::nullopt;
  }
  else
    for (const Item &i : kItems)
      if (shortName == QLatin1String(i.shortName))
      {
        item = &i;
        break;
      }
  if (!item)
    return std::nullopt;

  m_result = {};
  DmmChannel &main = m_result.main();
  main.id = item->id;
  main.name = tr(item->name);

  // "1.120V", "2.148kHz", "51.1%"; "?" not measured, "OFF" channel off,
  // "<2Hz" below the counter's range
  static const QRegularExpression valueAndUnit(QStringLiteral("^([+-]?[0-9.]+(?:[eE][+-]?[0-9]+)?)\\s*(\\S*)$"));
  const QRegularExpressionMatch m = valueAndUnit.match(text);
  bool ok = false;
  const double shown = m.hasMatch() ? m.captured(1).toDouble(&ok) : 0.0;
  if (!ok || !std::isfinite(shown))
  {
    main.val = QStringLiteral("----");
    main.unit = QString::fromLatin1(item->unit);
    main.noValue = true;
    return m_result;
  }
  QString number = m.captured(1);
  if (number.startsWith('+'))
    number.remove(0, 1);
  main.unit = m.captured(2).isEmpty() ? QString::fromLatin1(item->unit) : unitOf(m.captured(2));
  main.val = SiPrefix::withoutLeadingZeros(number);
  main.dval = shown * SiPrefix::factor(SiPrefix::split(main.unit).prefix);
  return m_result;
}
