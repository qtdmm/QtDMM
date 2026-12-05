// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/owon_vds.h"

#include "core/siprefix.h"
#include "device/scpi/scpi.h"

// OWON VDS PC oscilloscopes through the SCPI server of OWON's software
// (TCPIP 127.0.0.1:5188; the baud rate unused)
static const bool registered = []() {
  DmmDecoder::addConfig({"OWON", "VDS1022", "", 115200, FrameFormat::OwonVDS, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 2 * DecoderOwonVDS::kValuesPerChannel});
  return true;
}();

namespace
{
// One value of a channel: its question, its name, its base unit and its mark
struct Item
{
  const char *query;
  const char *name;
  const char *unit;
  const char *special;
};

// per channel, `{ch}` 1 or 2; the frequency from the hardware counter, which
// counts a square wave too where FREQuency? answers "?"
const Item kItems[] = {
  { ":MEASure{ch}:PKPK?", QT_TRANSLATE_NOOP("DecoderOwonVDS", "CH%1 Peak-to-peak"), "V", "Vpp" },
  { ":CHANnel{ch}:HARDfreq?", QT_TRANSLATE_NOOP("DecoderOwonVDS", "CH%1 Frequency"), "Hz", "" },
  { ":MEASure{ch}:CYCRms?", QT_TRANSLATE_NOOP("DecoderOwonVDS", "CH%1 RMS"), "V", "AC" },
  { ":MEASure{ch}:MAX?", QT_TRANSLATE_NOOP("DecoderOwonVDS", "CH%1 Maximum"), "V", "" },
  { ":MEASure{ch}:MIN?", QT_TRANSLATE_NOOP("DecoderOwonVDS", "CH%1 Minimum"), "V", "" },
  { ":MEASure{ch}:AVERage?", QT_TRANSLATE_NOOP("DecoderOwonVDS", "CH%1 Average"), "V", "" },
};

QList<DecoderScpi::Step> itemPlan()
{
  QList<DecoderScpi::Step> steps;
  for (const Item &item : kItems)
    steps.append({ QByteArray(item.query), {}, 0, 1, true });
  return steps;
}
}   // namespace

DecoderOwonVDS::DecoderOwonVDS(FrameFormat::DataFormat df) : DecoderScpi(df, itemPlan())
{
  m_name = "OwonVDS";
}

CompanionInfo DecoderOwonVDS::companion() const
{
  // its SCPI server runs as soon as the program does (no switch for it in
  // ~/.owon-vds-tiny/preferences.ini, only ScpiPort)
  return { QStringLiteral("owon-vds-tiny"), tr("OWON VDS software") };
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonVDS::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  // the answer names nothing: the question tells which value it is; without
  // one (a test vector) it is taken as CH1's peak-to-peak
  const int step = asked.isValid() ? asked.step : 0;
  const int channel = asked.isValid() ? asked.channel : 1;
  if (step >= int(std::size(kItems)))
    return std::nullopt;
  const Item &item = kItems[step];
  const QString text = line.trimmed();
  const Scpi::Number number = Scpi::number(text);
  // a command the server does not know: no value of the item
  if (number.kind == Scpi::Number::Kind::Invalid && text != QLatin1String("?"))
    return std::nullopt;

  m_result = {};
  DmmChannel &main = m_result.main();
  main.id = (channel - 1) * kValuesPerChannel + step;
  main.name = tr(item.name).arg(channel);
  main.special = QString::fromLatin1(item.special);
  const QString base = QString::fromLatin1(item.unit);
  if (!number.isValue())
  {
    // "?": nothing measured (clipped, not a whole period on screen)
    main.val = QStringLiteral("----");
    main.unit = base;
    main.noValue = true;
    return m_result;
  }
  QString prefix;
  // "5999.97 Hz" from the counter; the server sends all digits of a double ("0.7178161324461857"); 4 as the scope shows
  main.val = SiPrefix::format(QString::number(number.value, 'g', 4).toDouble(), base, &prefix);
  main.unit = prefix + base;
  main.dval = number.value;
  return m_result;
}
