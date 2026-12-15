// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/channelseditor.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>

#include <cmath>

#include "ui/colorbutton.h"

namespace
{
enum FixedColumn { Shown, Colour, FirstValue };
}

ChannelsEditor::ChannelsEditor(const QString &colorTip, const QList<Column> &columns, QWidget *parent)
  : QWidget(parent), m_grid(new QGridLayout(this))
{
  m_grid->setContentsMargins(0, 0, 0, 0);
  const QList<Column> all = QList<Column> {
    { tr("Channel"), tr("Shown on the front, recorded; a channel not shown is never switched by QtDMM") },
    { tr("Colour"), colorTip },
  } + columns;
  for (int c = 0; c < int(all.size()); ++c)
  {
    auto *head = new QLabel(all[c].head, this);
    head->setToolTip(all[c].tip);
    m_grid->addWidget(head, 0, c);
  }
}

ChannelsEditor::Column ChannelsEditor::step(const QString &head)
{
  return { head, tr("Per wheel step or drag step") };
}

ChannelsEditor::Column ChannelsEditor::fineStep()
{
  return { tr("Fine step"), tr("Per step with Shift held") };
}

void ChannelsEditor::clear()
{
  for (const Row &r : std::as_const(m_rows))
  {
    delete r.shown;
    delete r.color;
    qDeleteAll(r.boxes);
  }
  m_rows.clear();
}

ChannelsEditor::Row &ChannelsEditor::addRow(const QString &name, bool shown, const QColor &color)
{
  Row r;
  const int line = int(m_rows.size()) + 1;
  r.shown = new QCheckBox(name, this);
  r.shown->setChecked(shown);
  r.color = new ColorButton(this);
  r.color->setColor(color);
  m_grid->addWidget(r.shown, line, Shown);
  m_grid->addWidget(r.color, line, Colour);
  connect(r.shown, &QCheckBox::toggled, this, [this] { keepOneShown(); Q_EMIT changed(); });
  connect(r.color, qOverload<>(&ColorButton::valueChanged), this, &ChannelsEditor::changed);
  m_rows << r;
  return m_rows.last();
}

QDoubleSpinBox *ChannelsEditor::addBox(Row &row, double value, double lo, double hi, int decimals, const QString &unit)
{
  auto *box = new QDoubleSpinBox(this);
  box->setDecimals(decimals);
  box->setRange(lo, hi);
  box->setSuffix(' ' + unit);
  box->setValue(value);
  m_grid->addWidget(box, int(m_rows.size()), FirstValue + int(row.boxes.size()));
  connect(box, &QDoubleSpinBox::valueChanged, this, &ChannelsEditor::changed);
  row.boxes << box;
  return box;
}

void ChannelsEditor::keepOneShown()
{
  int shown = 0;
  for (const Row &r : std::as_const(m_rows))
    shown += r.shown->isChecked();
  for (const Row &r : std::as_const(m_rows))
    r.shown->setEnabled(!(shown == 1 && r.shown->isChecked()));
}

void ChannelsEditor::readCommon(const Row &row, const QColor &defaultColor, OutputDevice::SettingsCommon &s)
{
  s.shown = row.shown->isChecked();
  s.color = row.color->color() == defaultColor ? QColor() : row.color->color();
}

double ChannelsEditor::limitOf(const QDoubleSpinBox *box, double limit)
{
  const double halfDigit = std::pow(10.0, -box->decimals()) / 2;
  return std::abs(box->value() - limit) < halfDigit ? OutputDevice::kNone : box->value();
}
