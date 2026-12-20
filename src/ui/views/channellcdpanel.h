// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>

#include "ui/views/lcdpanel.h"

class QTimer;

/// The part GenLcdWidget and PsuLcdWidget share: an LCD of channel blocks,
/// each with its name on its colour, a row of annunciators and SET (or ERR)
/// at the right end. SET is lit for hold() after markSet() and blinks
/// meanwhile; a subclass says per channel whether SET is shown (setLit()).
class ChannelLcdPanel : public LcdPanel
{
  Q_OBJECT
public:
  virtual int channelCount() const = 0;

protected:
  ChannelLcdPanel(int hold, QWidget *parent);

  /// Whether SET of channel @p ch is shown now (lit or in its blink).
  virtual bool setLit(int ch) const = 0;
  /// SET on at once and blinking from there; the time it is held until.
  qint64 startSet();
  /// Whether @p until (from startSet()) is still ahead.
  bool before(qint64 until) const { return m_clock.elapsed() < until; }
  bool blinkOn() const { return m_blinkOn; }

  /// @p v with @p decimals, empty for NaN.
  static QString format(double v, int decimals);
  /// Digits of a field for values up to @p max with @p decimals.
  static int digits(double max, int decimals);
  /// Number and unit in @p row, aligned left or right; @p signCell: the
  /// field has a cell for a minus sign.
  QRectF valueRect(const QRectF &row, double h, int digits, const QString &unit,
                   Qt::Alignment align = Qt::AlignRight, bool signCell = false) const;
  /// The width the channel's name takes on its label.
  double labelWidth(const QString &label, double fontPx) const;
  /// The width SET or ERR takes at the right end.
  /// The width of SET / ERR, or of the widest of @p codes shown instead of ERR.
  double setWidth(double fontPx, const QStringList &codes = {}) const;
  /// The channel's name on its colour, lettered light or dark to read on it,
  /// at the left of @p r; returns its box.
  QRectF drawLabel(QPainter &p, const QRectF &r, double fontPx, const QString &label, const QColor &color) const;
  /// SET at the right end of @p r, ERR in its place while @p error is set.
  /// The annunciator at the right end: SET, or with an @p error ERR - @p
  /// code instead when given (OCP).
  static QString setFlagText(const QString &error, const QString &code = {});
  /// setFlagText(), lit with an error or when @p lit.
  void drawSet(QPainter &p, const QRectF &r, double fontPx, const QString &error, bool lit,
               const QString &code = {}) const;

  int m_hold;

private:
  void blink();

  QElapsedTimer m_clock;
  QTimer *m_blink;
  bool m_blinkOn = true;
};
