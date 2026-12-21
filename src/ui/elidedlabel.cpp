// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/elidedlabel.h"

#include <QHelpEvent>
#include <QToolTip>

#include "ui/plaintext.h"

ElidedLabel::ElidedLabel(QWidget *parent) : QLabel(parent)
{
  setTextFormat(Qt::PlainText);
}

void ElidedLabel::setFullText(const QString &text)
{
  if (text == m_full)
    return;
  m_full = text;
  fit();
  updateGeometry();
}

int ElidedLabel::frame() const
{
  // the frame, the margins, a style sheet's padding
  return QLabel::minimumSizeHint().width() - fontMetrics().horizontalAdvance(text());
}

QSize ElidedLabel::sizeHint() const
{
  return { fontMetrics().horizontalAdvance(m_full) + qMax(0, frame()) + 1, QLabel::sizeHint().height() };
}

QSize ElidedLabel::minimumSizeHint() const
{
  return { qMin(m_least, sizeHint().width()), QLabel::minimumSizeHint().height() };
}

void ElidedLabel::fit()
{
  const int room = width() - qMax(0, frame());
  setText(fontMetrics().horizontalAdvance(m_full) <= room ? m_full
                                                          : fontMetrics().elidedText(m_full, Qt::ElideRight, qMax(0, room)));
}

void ElidedLabel::resizeEvent(QResizeEvent *event)
{
  QLabel::resizeEvent(event);
  fit();
}

bool ElidedLabel::event(QEvent *event)
{
  if (event->type() == QEvent::ToolTip && elided())
  {
    QString tip = plainText(m_full);
    if (!toolTip().isEmpty())
      tip += QStringLiteral("<br><br>") + (Qt::mightBeRichText(toolTip()) ? toolTip() : plainText(toolTip()));
    QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), tip, this);
    return true;
  }
  if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
    fit();
  return QLabel::event(event);
}
