// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/relaychannelseditor.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>

namespace
{
enum Column { Number, Name, Shown, Stays, Ask };
}

RelayChannelsEditor::RelayChannelsEditor(QWidget *parent) : QWidget(parent), m_grid(new QGridLayout(this))
{
  m_grid->setContentsMargins(0, 0, 0, 0);
  m_grid->setHorizontalSpacing(12);
  auto head = [this](Column c, const QString &text, const QString &tip)
  {
    auto *label = new QLabel(text, this);
    label->setToolTip(tip);
    m_grid->addWidget(label, 0, c, c == Name ? Qt::AlignLeft : Qt::AlignHCenter);
  };
  head(Number, tr("Relay"), QString());
  head(Name, tr("Name"), tr("On the tile, in the values and alarms; empty: the card's own (R1)"));
  head(Shown, tr("Shown"), tr("On the front, as a value and for “All off”; at least one relay stays shown"));
  head(Stays, tr("Exempt from “All off”"), tr("“All off” leaves it as it is (a fan); the emergency off switches it off all the same"));
  head(Ask, tr("Ask before on"), tr("A click switches it on only after a question, unless ARMed; off never asks"));
  m_grid->setColumnStretch(Name, 1);
}

void RelayChannelsEditor::load(const RelayCard *card)
{
  qDeleteAll(m_cells);
  m_cells.clear();
  m_rows.clear();
  if (!card)
    return;
  for (int ch = 0; ch < card->channelCount(); ++ch)
  {
    const RelayCard::ChannelSettings s = card->settings(ch);
    const int line = ch + 1;
    auto *number = new QLabel(QString::number(ch + 1), this);
    Row row;
    row.name = new QLineEdit(s.name, this);
    row.name->setPlaceholderText(card->ownName(ch));
    row.name->setObjectName(QStringLiteral("ui_relayName%1").arg(ch + 1));
    auto box = [this](bool on)
    {
      auto *b = new QCheckBox(this);
      b->setChecked(on);
      connect(b, &QCheckBox::toggled, this, &RelayChannelsEditor::changed);
      return b;
    };
    row.shown = box(s.shown);
    row.stays = box(s.stays);
    row.ask = box(s.ask);
    row.ask->setEnabled(m_asking);
    row.color = s.color;
    connect(row.name, &QLineEdit::textChanged, this, &RelayChannelsEditor::changed);
    connect(row.shown, &QCheckBox::toggled, this, &RelayChannelsEditor::keepOneShown);
    m_grid->addWidget(number, line, Number, Qt::AlignHCenter);
    m_grid->addWidget(row.name, line, Name);
    m_grid->addWidget(row.shown, line, Shown, Qt::AlignHCenter);
    m_grid->addWidget(row.stays, line, Stays, Qt::AlignHCenter);
    m_grid->addWidget(row.ask, line, Ask, Qt::AlignHCenter);
    m_cells << number << row.name << row.shown << row.stays << row.ask;
    m_rows << row;
  }
  // the free height below the last row, not between the lines
  for (int line = 0; line < m_grid->rowCount(); ++line)
    m_grid->setRowStretch(line, 0);
  m_grid->setRowStretch(card->channelCount() + 1, 1);
  keepOneShown();
}

void RelayChannelsEditor::keepOneShown()
{
  int shown = 0;
  for (const Row &r : std::as_const(m_rows))
    shown += r.shown->isChecked() ? 1 : 0;
  for (const Row &r : std::as_const(m_rows))
    r.shown->setEnabled(!(shown == 1 && r.shown->isChecked()));
}

void RelayChannelsEditor::setAsking(bool asking)
{
  m_asking = asking;
  for (const Row &r : std::as_const(m_rows))
    r.ask->setEnabled(asking);
}

QList<RelayCard::ChannelSettings> RelayChannelsEditor::settings() const
{
  QList<RelayCard::ChannelSettings> list;
  for (const Row &r : m_rows)
  {
    RelayCard::ChannelSettings s;
    s.shown = r.shown->isChecked();
    s.color = r.color;
    s.name = r.name->text().trimmed();
    s.stays = r.stays->isChecked();
    s.ask = r.ask->isChecked();
    list << s;
  }
  return list;
}

void RelayChannelsEditor::apply(RelayCard *card) const
{
  if (!card)
    return;
  const QList<RelayCard::ChannelSettings> list = settings();
  for (int ch = 0; ch < int(list.size()) && ch < card->channelCount(); ++ch)
    card->setSettings(ch, list[ch]);
}

QLineEdit *RelayChannelsEditor::nameEdit(int k) const
{
  return k >= 0 && k < rowCount() ? m_rows[k].name : nullptr;
}

QCheckBox *RelayChannelsEditor::shownBox(int k) const
{
  return k >= 0 && k < rowCount() ? m_rows[k].shown : nullptr;
}

QCheckBox *RelayChannelsEditor::staysBox(int k) const
{
  return k >= 0 && k < rowCount() ? m_rows[k].stays : nullptr;
}

QCheckBox *RelayChannelsEditor::askBox(int k) const
{
  return k >= 0 && k < rowCount() ? m_rows[k].ask : nullptr;
}
