// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/graphcommon.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QIcon>
#include <QPainter>
#include <QPrinter>
#include <QToolButton>

GraphCommon::GraphCommon(QWidget *parent) : QWidget(parent)
{
  m_holdButton = new QToolButton(this);
  m_holdButton->setObjectName("ui_holdButton");
  m_holdButton->setCheckable(true);
  m_holdButton->setAutoRaise(true);
  m_holdButton->setFocusPolicy(Qt::NoFocus);
  m_holdButton->setIcon(holdIcon(false));
  m_holdButton->setToolTip(tr("Hold picture"));
  connect(m_holdButton, &QToolButton::clicked, this, [this](bool on) { setHold(on); });
}

QIcon GraphCommon::holdIcon(bool held)
{
  // the readings table's pause button: pause while running, play while held
  return QIcon::fromTheme(held ? "media-playback-start" : "media-playback-pause");
}

void GraphCommon::setThemeColors(const QBrush &background, const QColor &grid, const QColor &labels,
                                 const QColor &data)
{
  setTheme(PlotTheme{ background, grid, labels, data });
}

void GraphCommon::setTheme(const PlotTheme &theme)
{
  m_theme = theme;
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
  m_holdButton->setIcon(holdIcon(hold));
  m_holdButton->setToolTip(hold ? tr("Go on") : tr("Hold picture"));
  Q_EMIT holdToggled(hold);
}

QPixmap GraphCommon::picture()
{
  const bool shown = m_holdButton->isVisible();
  m_holdButton->hide();
  const QPixmap shot = grab();
  m_holdButton->setVisible(shown);
  return shot;
}

bool GraphCommon::exportImageFile(const QString &fileName)
{
  return picture().save(fileName);
}

void GraphCommon::copyImage()
{
  QGuiApplication::clipboard()->setImage(picture().toImage());
}

void GraphCommon::print(QPrinter *printer, const QString &title, const QString &comment)
{
  printer->setDocName(!title.isEmpty() ? title : tr("QtDMM: %1").arg(QDateTime::currentDateTime().toString()));
  printer->setCreator("QtDMM");
  const QPixmap shot = picture();
  QPainter p;
  if (!p.begin(printer))
    return;
  const int w = printer->width();
  const int h = printer->height();
  int top = 0;
  // a text over the page's width, the next one below it
  auto text = [&](const QString &words, int size, Qt::Alignment align)
  {
    if (words.isEmpty())
      return;
    p.setFont(QFont("Helvetica", size));
    const int flags = int(align | Qt::AlignTop) | Qt::TextWordWrap;
    const int high = p.boundingRect(0, 0, w, h, flags, words).height();
    p.drawText(0, top, w, high, flags, words);
    top += high + p.fontMetrics().height() / 2;
  };
  text(title, 16, Qt::AlignHCenter);
  text(comment, 10, Qt::AlignLeft);
  const QSize size = shot.size().scaled(w, qMax(1, h - top), Qt::KeepAspectRatio);
  p.setRenderHint(QPainter::SmoothPixmapTransform);
  p.drawPixmap(QRect(QPoint(0, top), size), shot);
  p.end();
}

void GraphCommon::setHoldButtonShown(bool shown)
{
  m_holdButton->setVisible(shown);
}

void GraphCommon::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  const QSize size = m_holdButton->sizeHint();
  m_holdButton->setGeometry(width() - size.width() - 2, 2, size.width(), size.height());
  m_holdButton->raise();
}
