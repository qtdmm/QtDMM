// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QWidget>

#include "core/relaycard.h"

class QCheckBox;
class QGridLayout;
class QLineEdit;

/// The relays of a card in its settings, one row each: its number, its
/// name (empty: the card's own, "R1"), shown on the front, exempted from
/// ALL OFF, asked before on. At least one relay stays shown.
class RelayChannelsEditor : public QWidget
{
  Q_OBJECT
public:
  explicit RelayChannelsEditor(QWidget *parent = nullptr);

  /// The relays of @p card with their settings.
  void    load(const RelayCard *card);
  /// The settings as edited, one per relay loaded.
  QList<RelayCard::ChannelSettings> settings() const;
  /// settings() into @p card.
  void    apply(RelayCard *card) const;
  /// "Ask before on" can be ticked: the card asks at all.
  void    setAsking(bool asking);
  int     rowCount() const { return int(m_rows.size()); }
  /// For the tests: the widgets of row @p k.
  QLineEdit *nameEdit(int k) const;
  QCheckBox *shownBox(int k) const;
  QCheckBox *staysBox(int k) const;
  QCheckBox *askBox(int k) const;

Q_SIGNALS:
  void    changed();

private:
  struct Row
  {
    QLineEdit *name = nullptr;
    QCheckBox *shown = nullptr, *stays = nullptr, *ask = nullptr;
    QColor     color;   ///< kept as loaded
  };
  void    keepOneShown();

  QGridLayout *m_grid;
  QList<Row>   m_rows;
  QList<QWidget *> m_cells;   ///< the rows' widgets, gone with load()
  bool         m_asking = true;
};
