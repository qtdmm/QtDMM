// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/relaylcdwidget.h"

#include <QFontMetricsF>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include "ui/plaintext.h"

namespace
{
// the words of the LCD, as on the load's and the supply's: the same in
// every language
const QString kOn = QStringLiteral("ON");
const QString kOff = QStringLiteral("OFF");
const QString kUnknown = QStringLiteral("?");
const QString kErr = QStringLiteral("ERR");
const QString kArm = QStringLiteral("ARM");
const QString kExempt = QStringLiteral("\u2298");   // ⊘

// a tile's proportions (width / height) and the status row's part of the face
constexpr double kTileAspect = 1.35;
constexpr double kStatusRow = 0.13;
constexpr double kGap = 0.06;   ///< between tiles, of a tile's height
// from this many tiles a dot instead of the word, the name only where it fits
constexpr int kDotFrom = 9;
constexpr int kNameOptionalFrom = 13;
constexpr double kMinNamePx = 7;
}

RelayLcdWidget::RelayLcdWidget(QWidget *parent) : ChannelLcdPanel(kPendingBlink, parent)
{
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
}

QSize RelayLcdWidget::grid(int tiles)
{
  if (tiles <= 4)
    return QSize(qMax(1, tiles), 1);
  if (tiles <= 8)
    return QSize(4, 2);
  if (tiles <= 12)
    return QSize(4, 3);
  return QSize(5, 4);
}

void RelayLcdWidget::setTiles(const QList<Tile> &tiles)
{
  QList<Shown> next;
  for (const Tile &t : tiles)
  {
    Shown s;
    s.tile = t;
    // a relay shown before keeps what is known of it
    for (const Shown &old : std::as_const(m_tiles))
      if (old.tile.number == t.number)
      {
        s = old;
        s.tile = t;
      }
    next << s;
  }
  m_tiles = next;
  m_current = m_tiles.isEmpty() ? -1 : qBound(0, m_current, int(m_tiles.size()) - 1);
  m_hover = -1;
  updateGeometry();
  update();
}

void RelayLcdWidget::setState(int k, State state)
{
  if (!valid(k))
    return;
  m_tiles[k].state = state;
  update();
}

void RelayLcdWidget::setPending(int k, bool pending)
{
  if (!valid(k) || pending == (m_tiles[k].pendingUntil >= 0))
    return;
  m_tiles[k].pendingUntil = pending ? startSet() : -1;
  update();
}

void RelayLcdWidget::setError(int k, const QString &error)
{
  if (!valid(k))
    return;
  m_tiles[k].error = error;
  update();
}

void RelayLcdWidget::setExempt(int k, bool exempt)
{
  if (!valid(k))
    return;
  m_tiles[k].exempt = exempt;
  update();
}

void RelayLcdWidget::setArmed(bool armed)
{
  m_armed = armed;
  update();
}

void RelayLcdWidget::setCurrent(int k)
{
  if (!valid(k) || k == m_current)
    return;
  m_current = k;
  update();
}

bool RelayLcdWidget::setLit(int ch) const
{
  return valid(ch) && m_tiles[ch].pendingUntil >= 0 && before(m_tiles[ch].pendingUntil);
}

bool RelayLcdWidget::blinking(int k) const
{
  return setLit(k);
}

// ---------------------------------------------------------------- geometry

QRectF RelayLcdWidget::statusRow() const
{
  const QRectF face = frame().face;
  const double pad = face.height() * 0.03;
  return QRectF(face.left() + pad * 2, face.top() + pad, face.width() - pad * 4, face.height() * kStatusRow);
}

QRectF RelayLcdWidget::tilesArea() const
{
  const QRectF face = frame().face;
  const QRectF status = statusRow();
  const double pad = face.height() * 0.03;
  return QRectF(face.left() + pad * 2, status.bottom() + pad, face.width() - pad * 4,
                face.bottom() - status.bottom() - pad * 2);
}

QRectF RelayLcdWidget::tileRect(int k) const
{
  if (!valid(k))
    return QRectF();
  const QSize g = grid(channelCount());
  const QRectF area = tilesArea();
  const double cellW = area.width() / g.width();
  const double cellH = area.height() / g.height();
  const double gap = qMin(cellW, cellH) * kGap;
  // up to 4 in one row: centred, each as wide as with 4
  const int columns = g.width();
  const int col = k % columns;
  const int row = k / columns;
  return QRectF(area.left() + col * cellW + gap / 2, area.top() + row * cellH + gap / 2, cellW - gap, cellH - gap);
}

int RelayLcdWidget::tileAt(const QPointF &pos) const
{
  for (int k = 0; k < channelCount(); ++k)
    if (tileRect(k).contains(pos))
      return k;
  return -1;
}

double RelayLcdWidget::tileFont(const QRectF &r) const
{
  return qMax(4.0, qMin(r.height() * 0.24, r.width() * 0.16));
}

bool RelayLcdWidget::nameFits(const QRectF &r) const
{
  if (channelCount() < kNameOptionalFrom)
    return true;
  // from 13 tiles: only where a name of eight letters is readable
  const double px = tileFont(r) * 0.8;
  return px >= kMinNamePx && QFontMetricsF(sansFont(px, false)).horizontalAdvance(QStringLiteral("Heizung1")) < r.width() * 0.9;
}

bool RelayLcdWidget::namesShown() const
{
  return channelCount() > 0 && nameFits(tileRect(0));
}

double RelayLcdWidget::minAspect() const
{
  const QSize g = grid(channelCount());
  // the status row on top of the tiles' rows
  return g.width() * kTileAspect * 0.85 / (g.height() * (1 + kStatusRow * 1.4));
}

double RelayLcdWidget::maxAspect() const
{
  const QSize g = grid(channelCount());
  return g.width() * kTileAspect * 1.4 / (g.height() * (1 + kStatusRow * 1.4));
}

QSize RelayLcdWidget::sizeHint() const
{
  const QSize g = grid(channelCount());
  const double tileH = channelCount() > 12 ? 56 : channelCount() > 4 ? 72 : 96;
  return QSize(int(g.width() * tileH * kTileAspect * 1.1), int(g.height() * tileH * 1.1 + tileH * 0.9));
}

QSize RelayLcdWidget::minimumSizeHint() const
{
  // the smallest: tiles with number and dot (the 20 ones)
  const QSize g = grid(channelCount());
  return QSize(g.width() * 44, g.height() * 32 + 36);
}

// ---------------------------------------------------------------- texts for the tests

QString RelayLcdWidget::stateText(int k) const
{
  if (!valid(k))
    return QString();
  const Shown &s = m_tiles[k];
  const QString state = !s.error.isEmpty()           ? kErr
                        : s.state == State::On      ? kOn
                        : s.state == State::Off     ? kOff
                                                    : kUnknown;
  return s.exempt ? kExempt + ' ' + state : state;
}

QString RelayLcdWidget::statusText() const
{
  int errors = 0;
  int exempt = 0;
  for (const Shown &s : m_tiles)
  {
    errors += s.error.isEmpty() ? 0 : 1;
    exempt += s.exempt ? 1 : 0;
  }
  QStringList parts;
  if (m_armed)
    parts << kArm;
  if (errors > 0)
    parts << QStringLiteral("%1 %2").arg(kErr).arg(errors);
  if (exempt > 0)
    parts << QStringLiteral("%1 %2").arg(kExempt).arg(exempt);
  return parts.join(' ');
}

// ---------------------------------------------------------------- painting

void RelayLcdWidget::paintContent(QPainter &p)
{
  p.setRenderHint(QPainter::Antialiasing, true);
  drawStatus(p);
  for (int k = 0; k < channelCount(); ++k)
    drawTile(p, k);
}

void RelayLcdWidget::drawStatus(QPainter &p) const
{
  const QRectF r = statusRow();
  // as large as a tile's number, not more: with 20 tiles the face is large
  const double px = qMin(r.height() * 0.7, channelCount() > 0 ? qMax(9.0, tileFont(tileRect(0)) * 0.9) : r.height() * 0.7);
  const QFontMetricsF fm(sansFont(px));
  const double gap = px * 0.8;
  int errors = 0;
  int exempt = 0;
  for (const Shown &s : m_tiles)
  {
    errors += s.error.isEmpty() ? 0 : 1;
    exempt += s.exempt ? 1 : 0;
  }
  double x = r.left();
  auto flag = [&](const QString &t, bool on)
  {
    const double w = fm.horizontalAdvance(t) + 2;
    drawAnnunciator(p, QRectF(x, r.top(), w, r.height()), t, on, px);
    x += w + gap;
  };
  flag(kArm, m_armed);
  flag(errors > 0 ? QStringLiteral("%1 %2").arg(kErr).arg(errors) : kErr, errors > 0);
  flag(exempt > 0 ? QStringLiteral("%1 %2").arg(kExempt).arg(exempt) : kExempt, exempt > 0);
}

void RelayLcdWidget::drawTile(QPainter &p, int k) const
{
  const Shown &s = m_tiles[k];
  const QRectF r = tileRect(k);
  const double px = tileFont(r);
  const double line = qMax(1.0, r.height() * 0.03);
  const bool dot = channelCount() >= kDotFrom;

  // the frame: dashed while not known, a button's under the mouse, thicker
  // with the keyboard's focus
  QPen frame(s.state == State::Unknown && s.error.isEmpty() ? ink() : ghost(), line);
  if (s.state == State::Unknown && s.error.isEmpty())
    frame.setStyle(Qt::DashLine);
  if (k == m_hover)
    frame.setColor(ink());
  if (k == m_current && hasFocus())
  {
    frame.setColor(ink());
    frame.setWidthF(line * 2);
  }
  p.setPen(frame);
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(r, r.height() * 0.08, r.height() * 0.08);

  // number and name above
  const QRectF head(r.left() + px * 0.4, r.top() + px * 0.25, r.width() - px * 0.8, px * 1.1);
  p.setPen(ink());
  p.setFont(sansFont(px * 0.8));
  const QString number = QString::number(s.tile.number);
  p.drawText(head, Qt::AlignLeft | Qt::AlignVCenter, number);
  if (nameFits(r))
  {
    const double numberW = QFontMetricsF(sansFont(px * 0.8)).horizontalAdvance(number) + px * 0.4;
    const QRectF nameRect(head.left() + numberW, head.top(), head.width() - numberW, head.height());
    p.setFont(sansFont(px * 0.8, false));
    p.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
               QFontMetricsF(p.font()).elidedText(s.tile.name, Qt::ElideRight, nameRect.width()));
  }

  // the state below: the word (or a dot), ⊘ before it
  const QRectF body(r.left() + px * 0.4, head.bottom(), r.width() - px * 0.8, r.bottom() - head.bottom() - px * 0.2);
  const bool shown = !setLit(k) || blinkOn();   // blinking while sent
  double statePx = qMin(body.height() * 0.6, px * (dot ? 1.0 : 1.5));
  if (!dot)
  {
    // ⊘, the lamp and the wider word within the tile
    auto needed = [&](double spx)
    {
      const QFontMetricsF m(sansFont(spx));
      const double exempt = s.exempt ? m.horizontalAdvance(kExempt) + 2 + spx * 0.3 : 0;
      return exempt + spx * 1.1 * 1.4 + spx * 0.4 + qMax(m.horizontalAdvance(kOff), m.horizontalAdvance(QStringLiteral("? --"))) + 2;
    };
    for (int n = 0; n < 10 && needed(statePx) > body.width() && statePx > 4; ++n)
      statePx = qMax(4.0, statePx * body.width() / needed(statePx) * 0.97);
  }
  const QFontMetricsF fm(sansFont(statePx));
  double x = body.left();
  if (s.exempt)
  {
    const double w = fm.horizontalAdvance(kExempt) + 2;
    drawAnnunciator(p, QRectF(x, body.center().y() - statePx * 0.7, w, statePx * 1.4), kExempt, true, statePx);
    x += w + statePx * 0.3;
  }
  const QRectF stateRect(x, body.center().y() - statePx * 0.7, body.right() - x, statePx * 1.4);
  if (!s.error.isEmpty())
  {
    drawAnnunciator(p, QRectF(stateRect.left(), stateRect.top(), fm.horizontalAdvance(kErr) + 2, stateRect.height()), kErr,
                    shown, statePx);
    return;
  }
  if (s.state == State::Unknown)
  {
    // "? --": not known, never mistaken for off
    drawAnnunciator(p, QRectF(stateRect.left(), stateRect.top(), stateRect.width(), stateRect.height()),
                    dot ? kUnknown : QStringLiteral("? --"), shown, statePx);
    return;
  }
  const bool on = s.state == State::On && shown;
  if (dot)
  {
    const double d = statePx * 0.9;
    const QRectF circle(stateRect.left(), stateRect.center().y() - d / 2, d, d);
    p.setPen(QPen(s.state == State::On ? ink() : ghost(), line * 1.5));
    p.setBrush(on ? QBrush(ink()) : Qt::NoBrush);
    p.drawEllipse(circle);
    return;
  }
  // a lit block and ON, or both as ghosts and OFF lit
  const double block = statePx * 1.1;
  const QRectF lamp(stateRect.left(), stateRect.center().y() - block / 2, block * 1.4, block);
  p.setPen(Qt::NoPen);
  p.setBrush(on ? ink() : ghost());
  p.drawRect(lamp);
  const QRectF word(lamp.right() + statePx * 0.4, stateRect.top(), stateRect.right() - lamp.right(), stateRect.height());
  const QString text = s.state == State::On ? kOn : kOff;
  drawAnnunciator(p, QRectF(word.left(), word.top(), fm.horizontalAdvance(text) + 2, word.height()), text, shown,
                  statePx);
}

// ---------------------------------------------------------------- input

bool RelayLcdWidget::event(QEvent *e)
{
  if (e->type() == QEvent::ToolTip)
  {
    const auto *help = static_cast<QHelpEvent *>(e);
    const int k = tileAt(help->pos());
    if (k < 0)
      return ChannelLcdPanel::event(e);
    const Shown &s = m_tiles[k];
    QStringList lines { tr("Relay %1: %2").arg(s.tile.number).arg(s.tile.name) };
    lines << (!s.error.isEmpty()           ? tr("Not switched: %1").arg(s.error)
              : s.state == State::On      ? tr("On")
              : s.state == State::Off     ? tr("Off")
                                          : tr("Not known yet"));
    if (s.exempt)
      lines << tr("Stays as it is with ALL OFF; the emergency off switches it off.");
    lines << tr("Click or Space: switch. Right click: rename, exempt, hide.");
    QToolTip::showText(help->globalPos(), plainText(lines.join('\n')), this, tileRect(k).toRect());
    return true;
  }
  return ChannelLcdPanel::event(e);
}

void RelayLcdWidget::mouseMoveEvent(QMouseEvent *e)
{
  const int k = tileAt(e->position());
  if (k != m_hover)
  {
    m_hover = k;
    setCursor(k >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
  }
  ChannelLcdPanel::mouseMoveEvent(e);
}

void RelayLcdWidget::leaveEvent(QEvent *e)
{
  m_hover = -1;
  unsetCursor();
  update();
  ChannelLcdPanel::leaveEvent(e);
}

void RelayLcdWidget::mouseReleaseEvent(QMouseEvent *e)
{
  const int k = tileAt(e->position());
  if (e->button() == Qt::LeftButton && k >= 0)
  {
    setCurrent(k);
    Q_EMIT tileActivated(k);
    return;
  }
  ChannelLcdPanel::mouseReleaseEvent(e);
}

void RelayLcdWidget::keyPressEvent(QKeyEvent *e)
{
  const int n = channelCount();
  if (n == 0)
  {
    ChannelLcdPanel::keyPressEvent(e);
    return;
  }
  const int columns = grid(n).width();
  int k = qMax(0, m_current);
  switch (e->key())
  {
    case Qt::Key_Left:  k = qMax(0, k - 1); break;
    case Qt::Key_Right: k = qMin(n - 1, k + 1); break;
    case Qt::Key_Up:    k = k - columns >= 0 ? k - columns : k; break;
    case Qt::Key_Down:  k = k + columns < n ? k + columns : k; break;
    case Qt::Key_Home:  k = 0; break;
    case Qt::Key_End:   k = n - 1; break;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
      Q_EMIT tileActivated(k);
      return;
    case Qt::Key_F2:
      Q_EMIT tileRenameRequested(k);
      return;
    default:
      ChannelLcdPanel::keyPressEvent(e);
      return;
  }
  setCurrent(k);
}

void RelayLcdWidget::focusInEvent(QFocusEvent *e)
{
  if (m_current < 0 && channelCount() > 0)
    m_current = 0;
  update();
  ChannelLcdPanel::focusInEvent(e);
}

void RelayLcdWidget::focusOutEvent(QFocusEvent *e)
{
  update();
  ChannelLcdPanel::focusOutEvent(e);
}
