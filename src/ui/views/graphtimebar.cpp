// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/graphtimebar.h"

#include "ui/views/graphcommon.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>

namespace
{
/// A red dot in a ring starts a recording, a red square stops it.
QIcon recordIcon(bool stop)
{
  QIcon icon;
  for (int side : { 16, 24, 32, 48 })
    for (QIcon::Mode mode : { QIcon::Normal, QIcon::Disabled })
    {
      QPixmap pix(side, side);
      pix.fill(Qt::transparent);
      QPainter p(&pix);
      p.setRenderHint(QPainter::Antialiasing);
      QColor red(0xd3, 0x2f, 0x2f);
      if (mode == QIcon::Disabled)
        red = QColor(0x8c, 0x8c, 0x8c, 110);
      const qreal s = side;
      p.setBrush(red);
      p.setPen(Qt::NoPen);
      if (stop)
        p.drawRoundedRect(QRectF(s * 0.2, s * 0.2, s * 0.6, s * 0.6), s * 0.08, s * 0.08);
      else
      {
        p.drawEllipse(QRectF(s * 0.28, s * 0.28, s * 0.44, s * 0.44));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(red, s * 0.08));
        p.drawEllipse(QRectF(s * 0.12, s * 0.12, s * 0.76, s * 0.76));
      }
      p.end();
      icon.addPixmap(pix, mode);
    }
  return icon;
}
}

GraphTimeBar::GraphTimeBar(QWidget *parent) : QWidget(parent)
{
  // the window's colours, not the graph's: a frame of controls around the picture
  setAutoFillBackground(true);
  setBackgroundRole(QPalette::Window);
  auto *bar = new QHBoxLayout(this);
  bar->setContentsMargins(6, 2, 6, 2);
  bar->setSpacing(2);
  // signs and words of the context GraphWidget (graphwords.h)
  auto button = [&](const char *name, ushort sign, const char *tip, bool checkable)
  {
    auto *b = new QToolButton(this);
    b->setObjectName(name);
    b->setText(QString(QChar(sign)));
    b->setCheckable(checkable);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setToolTip(QCoreApplication::translate("GraphWidget", tip));
    bar->addWidget(b);
    return b;
  };
  // left: the side area's pages and a note
  m_stats = button("ui_graphStatsButton", 0x03a3, "Statistics: the values at the cursors, from A to B and over the time shown", true);
  connect(m_stats, &QToolButton::clicked, this, &GraphTimeBar::statsToggled);
  m_display = button("ui_graphDisplayButton", 0x2699, "Display: overview, band, axes, reference line, outliers", true);
  connect(m_display, &QToolButton::clicked, this, &GraphTimeBar::displayToggled);
  m_note = button("ui_graphNoteButton", 0x270e, "Note now... (N)", false);   // the pencil
  connect(m_note, &QToolButton::clicked, this, &GraphTimeBar::noteClicked);
  bar->addStretch(1);
  // right: what it shows, the time buttons, hold
  m_record = new QToolButton(this);
  m_record->setObjectName("ui_graphRecordButton");
  m_record->setAutoRaise(true);
  m_record->setFocusPolicy(Qt::NoFocus);
  m_record->setIcon(recordIcon(false));
  m_record->setEnabled(false);
  connect(m_record, &QToolButton::clicked, this, &GraphTimeBar::recordClicked);
  bar->addWidget(m_record);
  m_state = new QLabel(this);
  m_state->setTextFormat(Qt::PlainText);   // a file's name may be in it
  bar->addWidget(m_state);
  m_live = new QToolButton(this);
  m_live->setObjectName("ui_graphLiveButton");
  m_live->setIcon(QIcon::fromTheme("media-playback-start"));
  m_live->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  m_live->setText(QCoreApplication::translate("GraphWidget", "Live"));
  m_live->setToolTip(tr("Back to Live: the graph runs with the readings again"));
  m_live->setAutoRaise(true);
  m_live->setFocusPolicy(Qt::NoFocus);
  m_live->hide();
  connect(m_live, &QToolButton::clicked, this, &GraphTimeBar::liveClicked);
  bar->addWidget(m_live);
  bar->addSpacing(8);
  const QList<QPair<QString, int>> steps = { { tr("All"), 0 }, { tr("1 min"), 60 }, { tr("5 min"), 300 },
                                             { tr("30 min"), 1800 } };
  for (const auto &step : steps)
  {
    auto *b = new QToolButton(this);
    b->setText(step.first);
    b->setCheckable(true);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setProperty("seconds", step.second);
    b->setToolTip(step.second == 0 ? tr("Show the whole recording, growing with it")
                                   : tr("Show the last %1").arg(step.first));
    connect(b, &QToolButton::clicked, this, [this, seconds = step.second]
    {
      Q_EMIT windowChosen(seconds);
      setWindow(m_seconds, m_all);   // also when nothing changes: undo the click's own toggle
    });
    bar->addWidget(b);
    m_buttons.append(b);
  }
  bar->addSpacing(6);
  m_hold = new QToolButton(this);
  m_hold->setObjectName("ui_graphHoldButton");
  m_hold->setCheckable(true);
  m_hold->setAutoRaise(true);
  m_hold->setFocusPolicy(Qt::NoFocus);
  connect(m_hold, &QToolButton::clicked, this, &GraphTimeBar::holdToggled);
  bar->addWidget(m_hold);
  setHoldChecked(false);
}

void GraphTimeBar::setHoldChecked(bool on)
{
  m_hold->setChecked(on);
  m_hold->setIcon(GraphCommon::holdIcon(on));
  m_hold->setToolTip(on ? QCoreApplication::translate("GraphCommon", "Go on")
                        : QCoreApplication::translate("GraphCommon", "Hold picture"));
}

void GraphTimeBar::setDisplayChecked(bool on)
{
  m_display->setChecked(on);
}

void GraphTimeBar::setStatsChecked(bool on)
{
  m_stats->setChecked(on);
}

void GraphTimeBar::setNoteEnabled(bool on)
{
  m_note->setEnabled(on);
}

void GraphTimeBar::setWindow(int seconds, bool all)
{
  m_seconds = seconds;
  m_all = all;
  for (QToolButton *b : std::as_const(m_buttons))
  {
    const int own = b->property("seconds").toInt();
    b->setChecked(own == 0 ? all : !all && own == seconds);
  }
}

void GraphTimeBar::setStateText(const QString &text)
{
  m_state->setText(text);
}

void GraphTimeBar::setRecorder(bool recording, bool stands)
{
  m_live->setVisible(stands && !recording);
  if (recording == m_recording)
    return;
  m_recording = recording;
  m_record->setIcon(recordIcon(recording));
  QFont f = m_state->font();
  f.setBold(recording);
  m_state->setFont(f);
}

void GraphTimeBar::setRecordEnabled(bool on, const QString &tip)
{
  m_record->setEnabled(on);
  m_record->setToolTip(tip);
}

int GraphTimeBar::fixedWidth() const
{
  int w = m_state->sizeHint().width() + 8 + 6 + 2 * 6 + m_record->sizeHint().width() + 2;
  if (!m_live->isHidden())
    w += m_live->sizeHint().width() + 2;
  for (const QToolButton *b : std::as_const(m_buttons))
    w += b->sizeHint().width() + 2;
  return w + m_note->sizeHint().width() + m_display->sizeHint().width()
         + m_stats->sizeHint().width() + m_hold->sizeHint().width() + 14;
}

QString GraphTimeBar::stateText() const
{
  return m_state->text();
}

QToolButton *GraphTimeBar::button(int seconds) const
{
  for (QToolButton *b : m_buttons)
    if (b->property("seconds").toInt() == seconds)
      return b;
  return nullptr;
}
