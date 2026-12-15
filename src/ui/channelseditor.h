// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QWidget>

#include "core/outputdevice.h"

class ColorButton;
class QCheckBox;
class QDoubleSpinBox;
class QGridLayout;

/// What the channel settings of devices with outputs share
/// (PsuChannelsEditor, GenChannelsEditor): one row per channel, shown on the
/// front or not (at least one channel stays shown), its colour, then the
/// subclass's values, a spin box each. A limit left at the device's, a
/// colour left at the channel's own, stays "the device's" (NaN, invalid in
/// the settings), so they follow the device.
///
/// A subclass names its columns in the constructor; its load() calls
/// clear(), addRow() and addBox() for each column, then keepOneShown().
class ChannelsEditor : public QWidget
{
  Q_OBJECT
Q_SIGNALS:
  void    changed();

protected:
  struct Column
  {
    QString head, tip;
  };
  struct Row
  {
    QCheckBox     *shown = nullptr;
    ColorButton   *color = nullptr;
    QList<QDoubleSpinBox *> boxes;   ///< one per column of the subclass
  };

  /// @p colorTip: what has the channel's colour; @p columns: the values.
  ChannelsEditor(const QString &colorTip, const QList<Column> &columns, QWidget *parent = nullptr);

  /// A knob's step as column @p head, and the one with Shift held.
  static Column step(const QString &head);
  static Column fineStep();

  void    clear();
  /// The row of the next channel.
  Row    &addRow(const QString &name, bool shown, const QColor &color);
  /// The next column's spin box in @p row, the last one added.
  QDoubleSpinBox *addBox(Row &row, double value, double lo, double hi, int decimals, const QString &unit);
  /// The last channel shown cannot be unticked.
  void    keepOneShown();

  const QList<Row> &rows() const { return m_rows; }
  /// "Shown" and the colour of @p row into @p s.
  static void readCommon(const Row &row, const QColor &defaultColor, OutputDevice::SettingsCommon &s);
  /// The value of @p box; NaN when it is the device's @p limit.
  static double limitOf(const QDoubleSpinBox *box, double limit);

private:
  QGridLayout *m_grid;
  QList<Row>   m_rows;
};
