// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/genchannelseditor.h"

#include <QDoubleSpinBox>

#include <cmath>

namespace
{
enum Box { AmpMax, OffsetMax, AmpCoarse, AmpFine, OffsetCoarse, OffsetFine };
}

GenChannelsEditor::GenChannelsEditor(QWidget *parent)
  : ChannelsEditor(tr("On the LCD, the knobs and the keys"),
                   { { tr("Highest amplitude"),
                       tr("The highest amplitude (peak to peak) the knob sets: protects what is connected") },
                     { tr("Highest offset"),
                       tr("The highest offset the knob sets, either way; offset and half the amplitude stay within it") },
                     step(tr("Amplitude step")),
                     fineStep(),
                     step(tr("Offset step")),
                     fineStep() },
                   parent)
{
}

void GenChannelsEditor::load(const FunctionGenerator *generator)
{
  clear();
  m_infos.clear();
  if (!generator)
    return;
  for (int ch = 0; ch < generator->channelCount(); ++ch)
  {
    const FunctionGenerator::ChannelInfo info = generator->channel(ch);
    const FunctionGenerator::ChannelSettings s = generator->settings(ch);
    Row &row = addRow(info.name, s.shown, generator->color(ch));
    const QString volt = QStringLiteral("V");
    const double ampResolution = std::pow(10.0, -info.ampDecimals);
    const double offsetResolution = std::pow(10.0, -info.offsetDecimals);
    addBox(row, std::isnan(s.ampMax) ? info.ampMax : s.ampMax, info.ampMin, info.ampMax, info.ampDecimals,
           QStringLiteral("Vpp"));
    addBox(row, std::isnan(s.offsetMax) ? info.offsetMax : s.offsetMax, 0, info.offsetMax, info.offsetDecimals, volt);
    addBox(row, s.ampStepCoarse, ampResolution, info.ampMax, info.ampDecimals, volt);
    addBox(row, s.ampStepFine, ampResolution, info.ampMax, info.ampDecimals, volt);
    addBox(row, s.offsetStepCoarse, offsetResolution, info.offsetMax, info.offsetDecimals, volt);
    addBox(row, s.offsetStepFine, offsetResolution, info.offsetMax, info.offsetDecimals, volt);
    m_infos << info;
  }
  keepOneShown();
}

QList<FunctionGenerator::ChannelSettings> GenChannelsEditor::settings() const
{
  QList<FunctionGenerator::ChannelSettings> list;
  for (int ch = 0; ch < int(rows().size()); ++ch)
  {
    const Row &r = rows()[ch];
    FunctionGenerator::ChannelSettings s;
    readCommon(r, FunctionGenerator::defaultColor(ch), s);
    s.ampMax = limitOf(r.boxes[AmpMax], m_infos[ch].ampMax);
    s.offsetMax = limitOf(r.boxes[OffsetMax], m_infos[ch].offsetMax);
    s.ampStepCoarse = r.boxes[AmpCoarse]->value();
    s.ampStepFine = r.boxes[AmpFine]->value();
    s.offsetStepCoarse = r.boxes[OffsetCoarse]->value();
    s.offsetStepFine = r.boxes[OffsetFine]->value();
    list << s;
  }
  return list;
}

void GenChannelsEditor::apply(FunctionGenerator *generator) const
{
  if (!generator)
    return;
  const QList<FunctionGenerator::ChannelSettings> list = settings();
  for (int ch = 0; ch < int(list.size()); ++ch)
    generator->setSettings(ch, list[ch]);
}
