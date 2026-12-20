// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/channellcdpanel.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QTimer>

#include <cmath>

namespace
{
const QString kSet = QStringLiteral("SET");
const QString kErr = QStringLiteral("ERR");
// the unit's size at a digit height of 1, as LcdPanel::drawUnit() draws it
constexpr double kUnitFont = 0.62;
}

ChannelLcdPanel::ChannelLcdPanel(int hold, QWidget *parent) : LcdPanel(parent), m_hold(hold), m_blink(new QTimer(this))
{
  m_clock.start();
  m_blink->setInterval(250);
  connect(m_blink, &QTimer::timeout, this, &ChannelLcdPanel::blink);
}

qint64 ChannelLcdPanel::startSet()
{
  m_blinkOn = true;
  m_blink->start();
  return m_clock.elapsed() + m_hold;
}

void ChannelLcdPanel::blink()
{
  bool any = false;
  for (int ch = 0; ch < channelCount(); ++ch)
    any = any || setLit(ch);
  m_blinkOn = !m_blinkOn || !any;
  if (!any)
    m_blink->stop();
  update();
}

QString ChannelLcdPanel::format(double v, int decimals)
{
  return std::isnan(v) ? QString() : QString::number(v, 'f', decimals);
}

int ChannelLcdPanel::digits(double max, int decimals)
{
  const int whole = max >= 1 ? int(QString::number(qint64(std::floor(max))).size()) : 1;
  return whole + qMax(0, decimals);
}

QRectF ChannelLcdPanel::valueRect(const QRectF &row, double h, int digits, const QString &unit, Qt::Alignment align,
                                  bool signCell) const
{
  const QFontMetricsF fm(sansFont(h * kUnitFont));
  const double w = numberWidth(h, digits, signCell) + h * 0.3 + fm.horizontalAdvance(unit) + 2;
  const double x = align & Qt::AlignLeft ? row.left() : row.right() - w;
  return QRectF(x, row.center().y() - h / 2, w, h);
}

double ChannelLcdPanel::labelWidth(const QString &label, double fontPx) const
{
  return QFontMetricsF(sansFont(fontPx)).horizontalAdvance(label) + fontPx * 0.7;
}

double ChannelLcdPanel::setWidth(double fontPx, const QStringList &codes) const
{
  const QFontMetricsF fm(sansFont(fontPx));
  double w = qMax(fm.horizontalAdvance(kSet), fm.horizontalAdvance(kErr));
  for (const QString &code : codes)
    w = qMax(w, fm.horizontalAdvance(code));
  return w + 2;
}

QRectF ChannelLcdPanel::drawLabel(QPainter &p, const QRectF &r, double fontPx, const QString &label,
                                  const QColor &color) const
{
  // on any LCD colour the label keeps its own background
  const QColor back = color.isValid() ? color : ink();
  const QRectF box(r.left(), r.center().y() - fontPx * 0.68, labelWidth(label, fontPx), fontPx * 1.36);
  p.save();
  p.setPen(Qt::NoPen);
  p.setBrush(back);
  p.drawRoundedRect(box, fontPx * 0.2, fontPx * 0.2);
  p.setFont(sansFont(fontPx));
  p.setPen(segmentsOn(back));
  p.drawText(box, Qt::AlignCenter, label);
  p.restore();
  return box;
}

QString ChannelLcdPanel::setFlagText(const QString &error, const QString &code)
{
  return error.isEmpty() ? kSet : code.isEmpty() ? kErr : code;
}

void ChannelLcdPanel::drawSet(QPainter &p, const QRectF &r, double fontPx, const QString &error, bool lit,
                              const QString &code) const
{
  const QString last = setFlagText(error, code);
  const double w = QFontMetricsF(sansFont(fontPx)).horizontalAdvance(last);
  drawAnnunciator(p, QRectF(r.right() - w - 2, r.top(), w + 2, r.height()), last, !error.isEmpty() || lit, fontPx);
}
