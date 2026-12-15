// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/psuchannelseditor.h"

#include <QDoubleSpinBox>

#include <cmath>

namespace
{
enum Box { Min, Max, Coarse, Fine };
}

PsuChannelsEditor::PsuChannelsEditor(QWidget *parent)
  : ChannelsEditor(tr("On the LCD, the knob and the key"),
                   { { tr("Lowest"), tr("The lowest voltage the knob sets") },
                     { tr("Highest"), tr("The highest voltage the knob sets") },
                     step(tr("Step")),
                     fineStep() },
                   parent)
{
}

void PsuChannelsEditor::load(const PowerSupply *supply)
{
  clear();
  m_infos.clear();
  if (!supply)
    return;
  for (int ch = 0; ch < supply->channelCount(); ++ch)
  {
    const PowerSupply::ChannelInfo info = supply->channel(ch);
    const PowerSupply::ChannelSettings s = supply->settings(ch);
    Row &row = addRow(info.name, s.shown, supply->color(ch));
    auto volts = [&](double value, double lo, double hi)
    { return addBox(row, value, lo, hi, info.uDecimals, QStringLiteral("V")); };
    QDoubleSpinBox *lowest = volts(supply->minimum(ch, PowerSupply::Value::Voltage), info.uMin, info.uMax);
    QDoubleSpinBox *highest = volts(supply->maximum(ch, PowerSupply::Value::Voltage), info.uMin, info.uMax);
    const double resolution = std::pow(10.0, -info.uDecimals);
    volts(s.stepCoarse, resolution, info.uMax);
    volts(s.stepFine, resolution, info.uMax);
    // the lowest never above the highest
    connect(lowest, &QDoubleSpinBox::valueChanged, highest, [highest](double v) { highest->setMinimum(v); });
    highest->setMinimum(lowest->value());
    m_infos << info;
  }
  keepOneShown();
}

QList<PowerSupply::ChannelSettings> PsuChannelsEditor::settings() const
{
  QList<PowerSupply::ChannelSettings> list;
  for (int ch = 0; ch < int(rows().size()); ++ch)
  {
    const Row &r = rows()[ch];
    PowerSupply::ChannelSettings s;
    readCommon(r, PowerSupply::defaultColor(ch), s);
    s.uMin = limitOf(r.boxes[Min], m_infos[ch].uMin);
    s.uMax = limitOf(r.boxes[Max], m_infos[ch].uMax);
    s.stepCoarse = r.boxes[Coarse]->value();
    s.stepFine = r.boxes[Fine]->value();
    list << s;
  }
  return list;
}

void PsuChannelsEditor::apply(PowerSupply *supply) const
{
  if (!supply)
    return;
  const QList<PowerSupply::ChannelSettings> list = settings();
  for (int ch = 0; ch < int(list.size()); ++ch)
    supply->setSettings(ch, list[ch]);
}
