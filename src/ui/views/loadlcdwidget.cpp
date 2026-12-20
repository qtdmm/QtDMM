// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/loadlcdwidget.h"

#include "ui/panelframe.h"

#include <QFontMetricsF>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace
{
// the annunciators after the channel's name; a load's front speaks these
// words in every language
const QString kOn = QStringLiteral("ON");
const QString kExt = QStringLiteral("EXT");
const QString kModes[] = { QStringLiteral("CC"), QStringLiteral("CV"), QStringLiteral("CR"), QStringLiteral("CP") };
const QStringList kTripCodes = { QStringLiteral("OVP"), QStringLiteral("OCP"), QStringLiteral("OPP"), QStringLiteral("OTP") };
constexpr int kCodeLength = 4;   ///< what tripped, at most

// the rows of a block, parts of its height
constexpr double kFlagsRow = 0.16, kURow = 0.32, kIRow = 0.30, kBottomRow = 0.22;
}

LoadLcdWidget::LoadLcdWidget(QWidget *parent) : ChannelLcdPanel(kDefaultSetpointHold, parent) {}

void LoadLcdWidget::setChannels(const QList<Channel> &channels)
{
  m_ch.clear();
  for (const Channel &c : channels.mid(0, kMaxChannels))
  {
    State s;
    s.spec = c;
    m_ch << s;
  }
  invalidateStatic();
  updateGeometry();
  update();
}

QSize LoadLcdWidget::grid(int channels)
{
  return channels <= 1 ? QSize(1, 1) : channels == 2 ? QSize(2, 1) : QSize(2, 2);
}

QString LoadLcdWidget::unitOf(std::optional<Mode> mode)
{
  static const QString units[] = { QStringLiteral("A"), QStringLiteral("V"), QStringLiteral("Ω"), QStringLiteral("W") };
  return mode ? units[int(*mode)] : QString();
}

// ---------------------------------------------------------------- state

void LoadLcdWidget::setValues(int ch, double u, double i, double p)
{
  if (!valid(ch))
    return;
  m_ch[ch].u = u;
  m_ch[ch].i = i;
  m_ch[ch].p = std::isnan(p) && std::isfinite(u) && std::isfinite(i) ? u * i : p;
  update();
}

void LoadLcdWidget::setInput(int ch, bool on)
{
  if (valid(ch))
    m_ch[ch].input = on;
  update();
}

void LoadLcdWidget::setMode(int ch, std::optional<Mode> mode)
{
  if (valid(ch))
    m_ch[ch].mode = mode;
  update();
}

void LoadLcdWidget::setOtherMode(int ch, const QString &mode)
{
  if (valid(ch))
    m_ch[ch].other = mode;
  update();
}

void LoadLcdWidget::setExternal(int ch, bool on)
{
  if (valid(ch))
    m_ch[ch].ext = on;
  update();
}

void LoadLcdWidget::setSetpoint(int ch, double value)
{
  if (valid(ch))
    m_ch[ch].setpoint = value;
  update();
}

void LoadLcdWidget::showSetpoint(int ch, double value)
{
  if (!valid(ch))
    return;
  m_ch[ch].turned = value;
  m_ch[ch].setUntil = startSet();   // SET lit at once on every turn, blinking from there
  update();
}

bool LoadLcdWidget::showsSetpoint(int ch) const
{
  return valid(ch) && !std::isnan(m_ch[ch].turned) && before(m_ch[ch].setUntil);
}

void LoadLcdWidget::setChannelAlert(int ch, const QColor &color)
{
  if (valid(ch))
    m_ch[ch].alert = color;
  update();
}

void LoadLcdWidget::setChannelStale(int ch, bool stale)
{
  if (valid(ch))
    m_ch[ch].stale = stale;
  update();
}

void LoadLcdWidget::setChannelError(int ch, const QString &error, const QString &code)
{
  if (valid(ch))
  {
    m_ch[ch].error = error;
    m_ch[ch].code = code.left(kCodeLength);   // shown only with an error
  }
  update();
}

QString LoadLcdWidget::lastFlag(int ch) const
{
  if (!valid(ch))
    return QString();
  return ChannelLcdPanel::setFlagText(m_ch[ch].error, m_ch[ch].code);
}

QString LoadLcdWidget::modeFlag(int ch) const
{
  if (!valid(ch))
    return QString();
  const State &s = m_ch[ch];
  return s.mode ? kModes[int(*s.mode)] : s.other;
}

void LoadLcdWidget::setChannelVerdict(int ch, bool on, LimitTest::Verdict verdict, double deviation)
{
  if (!valid(ch))
    return;
  m_ch[ch].limitOn = on;
  m_ch[ch].verdict = on ? verdict : LimitTest::NoVerdict;
  m_ch[ch].deviation = deviation;
  update();
}

int LoadLcdWidget::setDigits(const Channel &c)
{
  return std::max({ digits(c.iMax, c.iDecimals), digits(c.uMax, c.uDecimals), digits(c.rMax, c.rDecimals),
                    digits(c.pMax, c.pDecimals) });
}

int LoadLcdWidget::setDecimals(const State &s)
{
  switch (s.mode.value_or(Mode::CC))
  {
    case Mode::CV: return s.spec.uDecimals;
    case Mode::CR: return s.spec.rDecimals;
    case Mode::CP: return s.spec.pDecimals;
    case Mode::CC: break;
  }
  return s.spec.iDecimals;
}

QString LoadLcdWidget::text(int ch, int row) const
{
  if (!valid(ch))
    return QString();
  const State &s = m_ch[ch];
  switch (row)
  {
    case 0: return format(s.u, s.spec.uDecimals);
    case 1: return format(s.i, s.spec.iDecimals);
    case 2: return format(s.p, s.spec.pDecimals);
    case 3: return !s.mode ? QString() : format(showsSetpoint(ch) ? s.turned : s.setpoint, setDecimals(s));
    default: return QString();
  }
}

// ---------------------------------------------------------------- layout

double LoadLcdWidget::flagsWidth(double fontPx) const
{
  const QFontMetricsF fm(sansFont(fontPx));
  const double gap = fontPx * 0.8;
  double label = 0;
  for (const State &s : m_ch)
    label = qMax(label, labelWidth(s.spec.label, fontPx));
  double w = label + gap;
  for (const QString &t : { kOn, kModes[0], kModes[1], kModes[2], kModes[3], kExt })
    w += fm.horizontalAdvance(t) + 2 + gap;
  return w + setWidth(fontPx, kTripCodes);
}

QList<LoadLcdWidget::Block> LoadLcdWidget::layout() const
{
  QList<Block> blocks;
  const Frame f = frame();
  const QSize g = grid(channelCount());
  const double fw = f.face.width(), fh = f.face.height();
  const double gap = qMin(fw / g.width(), fh / g.height()) * 0.04;
  const QRectF inner = f.face.adjusted(fw * 0.02, fh * 0.03, -fw * 0.02, -fh * 0.03);
  const double cellW = (inner.width() - gap * (g.width() - 1)) / g.width();
  const double cellH = (inner.height() - gap * (g.height() - 1)) / g.height();

  // a digit height that fills the row and lets number and unit fit its width
  auto fit = [this](const QRectF &row, double share, int digits, const QString &unit)
  {
    double h = row.height() * share;
    for (int n = 0; n < 20 && valueRect(row, h, digits, unit).width() > row.width() && h > 3; ++n)
      h = qMax(3.0, h * row.width() / valueRect(row, h, digits, unit).width() * 0.98);
    return h;
  };
  for (int k = 0; k < channelCount(); ++k)
  {
    const State &s = m_ch[k];
    Block b;
    b.cell = QRectF(inner.left() + (k % g.width()) * (cellW + gap), inner.top() + (k / g.width()) * (cellH + gap),
                    cellW, cellH);
    const double pad = cellH * 0.05;
    const QRectF c = b.cell.adjusted(pad * 1.5, pad, -pad * 1.5, -pad);
    const double flagsH = c.height() * kFlagsRow;
    b.flags = QRectF(c.left(), c.top(), c.width(), flagsH);
    double valuesW = c.width();
    if (s.limitOn)
    {
      const double vw = c.width() * 0.26;
      b.verdict = QRectF(c.right() - vw, c.top() + flagsH, vw, c.height() * (kURow + kIRow));
      valuesW -= vw + c.width() * 0.03;
    }
    b.u = QRectF(c.left(), b.flags.bottom(), valuesW, c.height() * kURow);
    b.i = QRectF(c.left(), b.u.bottom(), valuesW, c.height() * kIRow);
    b.bottom = QRectF(c.left(), b.i.bottom(), c.width(), c.height() * kBottomRow);

    const int uDigits = digits(s.spec.uMax, s.spec.uDecimals);
    const int iDigits = digits(s.spec.iMax, s.spec.iDecimals);
    const int pDigits = digits(s.spec.pMax, s.spec.pDecimals);
    const int sDigits = setDigits(s.spec);
    b.uH = fit(b.u, 0.8, uDigits, "V");
    b.iH = qMin(fit(b.i, 0.8, iDigits, "A"), b.uH);
    // P and the setpoint share the bottom row, half each
    const QRectF left(b.bottom.left(), b.bottom.top(), b.bottom.width() * 0.48, b.bottom.height());
    const QRectF right(b.bottom.left() + b.bottom.width() * 0.52, b.bottom.top(), b.bottom.width() * 0.48,
                       b.bottom.height());
    b.smallH = std::min({ fit(left, 0.78, pDigits, "W"), fit(right, 0.78, sDigits, "W"), b.iH * 0.7 });
    b.uText = valueRect(b.u, b.uH, uDigits, "V");
    b.iText = valueRect(b.i, b.iH, iDigits, "A");
    b.pText = valueRect(left, b.smallH, pDigits, "W", Qt::AlignLeft);
    b.setText = valueRect(right, b.smallH, sDigits, unitOf(s.mode));

    double fpx = flagsH * 0.62;
    for (int n = 0; n < 20 && flagsWidth(fpx) > b.flags.width() && fpx > 4; ++n)
      fpx = qMax(4.0, fpx * b.flags.width() / flagsWidth(fpx) * 0.97);
    b.flagsPx = fpx;
    blocks << b;
  }
  return blocks;
}

double LoadLcdWidget::minAspect() const
{
  const QSize g = grid(channelCount());
  return g.width() * kBlockMinAspect / g.height();
}

double LoadLcdWidget::maxAspect() const
{
  const QSize g = grid(channelCount());
  return g.width() * kBlockMaxAspect / g.height();
}

QSize LoadLcdWidget::sizeHint() const
{
  const QSize g = grid(channelCount());
  const double blockH = 200;
  const double blockW = blockH * (kBlockMinAspect + kBlockMaxAspect) / 2;
  return QSize(int(g.width() * blockW * 1.08), int(g.height() * blockH * 1.12));
}

QSize LoadLcdWidget::minimumSizeHint() const
{
  return sizeHint() / 2;
}

// --------------------------------------------------------------- drawing

void LoadLcdWidget::paintContent(QPainter &p)
{
  const QList<Block> blocks = layout();
  for (int k = 0; k < int(blocks.size()); ++k)
    drawBlock(p, blocks[k], m_ch[k]);
}

void LoadLcdWidget::drawBlock(QPainter &p, const Block &b, const State &s) const
{
  const int ch = int(&s - m_ch.constData());
  p.save();
  if (s.stale)
    p.setOpacity(p.opacity() * PanelFrame::kStaleOpacity);
  const double radius = b.cell.height() * 0.04;
  if (s.alert.isValid())
  {
    p.setPen(Qt::NoPen);
    p.setBrush(s.alert);
    p.drawRoundedRect(b.cell, radius, radius);
    setInk(s.alert, segmentsOn(s.alert));
  }
  else if (channelCount() > 1)
  {
    p.setPen(QPen(ghost(), qMax(1.0, b.cell.height() * 0.008)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(b.cell, radius, radius);
  }
  drawFlags(p, b, s);
  auto value = [&](const QRectF &area, double h, const QString &text, int digits, const QString &unit)
  {
    const double w = drawNumber(p, area.topLeft(), h, text, digits, !text.isEmpty(), false);
    drawUnit(p, QPointF(area.left() + w + h * 0.3, area.top()), h, unit);
  };
  value(b.uText, b.uH, text(ch, 0), digits(s.spec.uMax, s.spec.uDecimals), "V");
  value(b.iText, b.iH, text(ch, 1), digits(s.spec.iMax, s.spec.iDecimals), "A");
  value(b.pText, b.smallH, text(ch, 2), digits(s.spec.pMax, s.spec.pDecimals), "W");
  value(b.setText, b.smallH, text(ch, 3), setDigits(s.spec), unitOf(s.mode));
  if (s.limitOn)
    drawVerdict(p, b.verdict, s.verdict, s.deviation);
  resetInk();
  p.restore();
}

void LoadLcdWidget::drawFlags(QPainter &p, const Block &b, const State &s) const
{
  const int ch = int(&s - m_ch.constData());
  const double fontPx = b.flagsPx;
  const QFontMetricsF fm(sansFont(fontPx));
  const double gap = fontPx * 0.8;
  const QRectF &r = b.flags;
  const QRectF box = drawLabel(p, r, fontPx, s.spec.label, s.spec.color);
  double x = box.right() + gap;
  auto flag = [&](const QString &t, bool on)
  {
    const double w = fm.horizontalAdvance(t);
    drawAnnunciator(p, QRectF(x, r.top(), w + 2, r.height()), t, on, fontPx);
    x += w + 2 + gap;
  };
  flag(kOn, s.input);
  if (!s.mode && !s.other.isEmpty())
  {
    // the load's own mode, lit where CC CV CR CP are
    double modes = 0;
    for (const QString &t : kModes)
      modes += fm.horizontalAdvance(t) + 2 + gap;
    const double w = qMin(fm.horizontalAdvance(s.other) + 2, modes - gap);
    drawAnnunciator(p, QRectF(x, r.top(), w, r.height()), s.other, true, fontPx);
    x += modes;
  }
  else
    for (int m = 0; m < 4; ++m)
      flag(kModes[m], s.mode == Mode(m));
  flag(kExt, s.ext);
  drawSet(p, r, fontPx, s.error, showsSetpoint(ch) && blinkOn(), s.code);
}
