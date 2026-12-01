// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/graphcommon.h"

#include <QLabel>
#include <QToolButton>

namespace
{
const QChar kPause(0x23f8);   // ⏸
const QChar kPlay(0x25b6);    // ▶
}   // namespace

GraphCommon::GraphCommon(QWidget *parent) : QWidget(parent)
{
  m_holdButton = new QToolButton(this);
  m_holdButton->setObjectName("ui_holdButton");
  m_holdButton->setCheckable(true);
  m_holdButton->setAutoRaise(true);
  m_holdButton->setFocusPolicy(Qt::NoFocus);
  m_holdButton->setText(QString(kPause));
  m_holdButton->setToolTip(tr("Hold picture"));
  connect(m_holdButton, &QToolButton::clicked, this, [this](bool on) { setHold(on); });
  m_holdHint = new QLabel(tr("paused"), this);
  m_holdHint->setObjectName("ui_holdHint");
  m_holdHint->setAttribute(Qt::WA_TransparentForMouseEvents);
  QFont small = m_holdHint->font();
  small.setItalic(true);
  small.setPointSizeF(small.pointSizeF() * 0.9);
  m_holdHint->setFont(small);
  m_holdHint->hide();
}

void GraphCommon::setThemeColors(const QBrush &background, const QColor &grid, const QColor &labels,
                                 const QColor &data)
{
  setTheme(PlotTheme{ background, grid, labels, data });
}

void GraphCommon::setTheme(const PlotTheme &theme)
{
  m_theme = theme;
  QPalette pal = m_holdHint->palette();
  pal.setColor(QPalette::WindowText, theme.resolved(palette()).labels);
  m_holdHint->setPalette(pal);
  m_holdButton->setPalette(pal);
}

void GraphCommon::setTitle(const QString &title)
{
  m_title = title;
}

void GraphCommon::setHold(bool hold)
{
  if (hold == m_hold)
    return;
  m_hold = hold;
  m_holdButton->setChecked(hold);
  m_holdButton->setText(QString(hold ? kPlay : kPause));
  m_holdButton->setToolTip(hold ? tr("Go on") : tr("Hold picture"));
  m_holdHint->setVisible(hold);
  placeHold();
  Q_EMIT holdToggled(hold);
}

QPixmap GraphCommon::picture()
{
  const bool button = m_holdButton->isVisible(), hint = m_holdHint->isVisible();
  m_holdButton->hide();
  m_holdHint->hide();
  const QPixmap shot = grab();
  m_holdButton->setVisible(button);
  m_holdHint->setVisible(hint);
  return shot;
}

void GraphCommon::setHoldButtonShown(bool shown)
{
  m_holdButtonShown = shown;
  m_holdButton->setVisible(shown);
  placeHold();
}

QPoint GraphCommon::holdCorner() const
{
  return rect().topRight();
}

void GraphCommon::placeHold()
{
  const QPoint corner = holdCorner();
  int right = corner.x() - 2;
  if (m_holdButtonShown)
  {
    const QSize size = m_holdButton->sizeHint();
    m_holdButton->setGeometry(right - size.width(), corner.y() + 2, size.width(), size.height());
    m_holdButton->raise();
    right -= size.width() + 2;
  }
  const QSize hint = m_holdHint->sizeHint();
  const int buttonHeight = m_holdButtonShown ? m_holdButton->sizeHint().height() : hint.height();
  m_holdHint->setGeometry(right - hint.width(), corner.y() + 2 + (buttonHeight - hint.height()) / 2, hint.width(), hint.height());
  m_holdHint->raise();
}

void GraphCommon::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  placeHold();
}
