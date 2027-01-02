// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/outputfront.h"

#include <QEvent>
#include <QCoreApplication>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPixmap>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/controlbar.h"
#include "ui/plaintext.h"
#include "ui/views/lcdpanel.h"

OutputFront::OutputFront(OutputDevice *device, int sendInterval, QWidget *parent)
  : QWidget(parent)
  , m_device(device)
  , m_send(new QTimer(this))
  , m_controls(new QWidget(this))
  , m_fold(new FoldButton(this))
{
  m_send->setSingleShot(true);
  m_send->setInterval(sendInterval);
  connect(m_send, &QTimer::timeout, this, &OutputFront::sendNow);
  if (device)
  {
    connect(device, &OutputDevice::stateChanged, this, &OutputFront::showState);
    connect(device, &OutputDevice::offPendingChanged, this, [this]
    {
      for (int ch = 0; m_device && ch < m_device->channelCount(); ++ch)
        showState(ch);
    });
    connect(device, &OutputDevice::settingsChanged, this, &OutputFront::rebuild);
  }
  connect(m_fold, &FoldButton::toggled, this, [this](bool folded)
  {
    // the handle wants them shown: also while folded for lack of room
    setFolded(folded);
    Q_EMIT foldToggled(folded);
  });
}

void OutputFront::setDisplay(LcdPanel *display)
{
  m_lcd = display;
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(4);
  // no minimum from the controls: too low a window folds them (fitControls())
  layout->setSizeConstraint(QLayout::SetNoConstraint);
  // the LCD takes the room up to the height its width fills (resizeEvent());
  // more goes above and below: LCD and controls stay together
  // more goes above and below them: LCD and controls stay together, the
  // handle stays at the bottom edge
  layout->addStretch(1);
  layout->addWidget(m_lcd, 100);
  layout->addWidget(m_controls);
  layout->addStretch(1);
  layout->addWidget(m_fold, 0, Qt::AlignHCenter);

  m_gear = new PanelGear(m_lcd);
  m_gear->setInk(m_lcd->plateInk(false), m_lcd->plateInk(true));
  m_gear->hide();
  connect(m_gear, &PanelGear::clicked, this, &OutputFront::settingsRequested);
  m_lcd->installEventFilter(this);
}

void OutputFront::setCaption(const QString &caption)
{
  m_lcd->setCaption(caption);
  placeCorner();
}

void OutputFront::setFolded(bool folded)
{
  m_userFolded = folded;
  m_autoFolded = false;
  showControls();
  updateGeometry();   // the minimum width, also when they were folded already
}

void OutputFront::showControls()
{
  m_fold->setFolded(!controlsShown());
  m_controls->setVisible(controlsShown());
}

QSize OutputFront::minimumSizeHint() const
{
  if (!m_lcd)
    return QWidget::minimumSizeHint();
  const int spacing = layout() ? layout()->spacing() : 0;
  const QSize lcd = m_lcd->minimumSizeHint();
  // folded for want of height the controls still count: they come back with
  // it, and the window's width must not change with them
  const int controls = m_userFolded ? 0 : m_controls->minimumSizeHint().width();
  const int stay = foldsByItself() || m_userFolded ? 0 : m_controls->sizeHint().height() + spacing;
  return QSize(qMax(lcd.width(), controls), lcd.height() + stay + m_fold->sizeHint().height() + spacing);
}

void OutputFront::ask(int ch, QMessageBox *question, const std::function<void(int)> &answered)
{
  static QPointer<QMessageBox> open;
  if (open)
    open->reject();
  open = question;
  question->setAttribute(Qt::WA_DeleteOnClose);
  question->setWindowModality(Qt::NonModal);
  // of the window, not of the panel: a client may close the device meanwhile
  connect(this, &QObject::destroyed, question, [question]
  {
    question->disconnect();   // no answer to a front that is going
    question->reject();
  });
  if (m_device)
  {
    connect(m_device, &OutputDevice::disarmed, question, &QDialog::reject);
    auto changed = [ch, question](int which)
    {
      if (which == ch)
        question->reject();
    };
    connect(m_device, &OutputDevice::settingRequested, question, changed);
    connect(m_device, &OutputDevice::setpointChanged, question, changed);
  }
  connect(question, &QMessageBox::finished, this, [this, question, answered](int button)
  {
    // the answer switches: that must not answer it once more
    if (m_device)
      disconnect(m_device, nullptr, question, nullptr);
    answered(button);
  });
  question->show();
  question->raise();
  question->activateWindow();
}

void OutputFront::fitControls()
{
  if (!m_lcd || m_userFolded || !foldsByItself())
    return;
  // the LCD at its smallest, the controls, the handle; a few pixels more
  // to come back, so a window at the edge does not flicker
  const int spacing = layout() ? layout()->spacing() : 0;
  const int need = m_lcd->minimumSizeHint().height() + m_controls->sizeHint().height() + m_fold->sizeHint().height()
                   + 2 * spacing;
  const bool fold = m_autoFolded ? height() < need + 8 : height() < need;
  if (fold == m_autoFolded)
    return;
  m_autoFolded = fold;
  showControls();
  Q_EMIT controlsShownChanged();
}

int OutputFront::foldHeight() const
{
  // those that stay are never counted as height to be had
  return m_userFolded || !foldsByItself() ? 0 : m_controls->sizeHint().height() + (layout() ? layout()->spacing() : 0);
}

int OutputFront::controlsHeight() const
{
  // the room the controls want unless the person folded them: folded by
  // itself for want of height, it would else never get it (L1, the
  // windows' row of "Displays on top" is as high as its fronts ask)
  const int spacing = layout() ? layout()->spacing() : 0;
  return (m_userFolded ? 0 : m_controls->sizeHint().height() + spacing) + m_fold->sizeHint().height() + spacing;
}

QIcon OutputFront::led(bool on, bool offWaiting)
{
  QPixmap pm(12, 12);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing, true);
  p.setPen(QPen(QColor(0x10, 0x10, 0x10), 1));
  p.setBrush(offWaiting ? QColor(0xf0, 0xa0, 0x20) : on ? QColor(0x30, 0xe0, 0x40) : QColor(0x3a, 0x40, 0x3a));
  p.drawEllipse(QRectF(1, 1, 10, 10));
  return QIcon(pm);
}

// ---------------------------------------------------------------- sending

void OutputFront::sendSoon()
{
  if (!m_send->isActive())
    sendNow();
}

void OutputFront::sendNow()
{
  if (sendPending())
  {
    m_send->start();
    return;
  }
  releaseKnobs();
  if (!m_device)
    return;
  const QList<int> shown = m_device->shownChannels();
  for (int ch : shown)
    showState(ch);
}

bool OutputFront::isSending() const
{
  return m_send->isActive();
}

void OutputFront::stopSending()
{
  m_send->stop();
}

// ---------------------------------------------------------------- keys

namespace
{
/// A toggle switch for ARM: the lever down (off) or up (on), the cap red when on.
QIcon toggleSwitch(bool on, qreal dpr)
{
  const QSize size(16, 22);
  QPixmap pm(size * dpr);
  pm.setDevicePixelRatio(dpr);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  // the plate with the bushing
  p.setPen(QPen(QColor(0x30, 0x30, 0x30), 1));
  p.setBrush(QColor(0x9a, 0x9d, 0xa2));
  p.drawRoundedRect(QRectF(1.5, 6.5, 13, 9), 2, 2);
  p.setBrush(QColor(0x50, 0x52, 0x56));
  p.drawEllipse(QPointF(8, 11), 2.5, 2.5);
  // the lever, from the bushing up or down, its tip a cap
  const QPointF tip(8, on ? 2.5 : 19.5);
  p.setPen(QPen(QColor(0xd8, 0xd8, 0xd8), 2.2, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(8, 11), tip);
  p.setPen(QPen(QColor(0x30, 0x30, 0x30), 1));
  p.setBrush(on ? QColor(0xd8, 0x26, 0x26) : QColor(0x60, 0x62, 0x66));
  p.drawEllipse(tip, 2.6, 2.6);
  return QIcon(pm);
}
}

QToolButton *OutputFront::makeArmKey(QWidget *parent, const QString &tip)
{
  auto *arm = new QToolButton(parent);
  arm->setText(QStringLiteral("ARM"));
  arm->setCheckable(true);
  arm->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  arm->setIconSize(QSize(16, 22));
  arm->setStyleSheet(QStringLiteral("QToolButton { border: none; background: transparent; font-weight: bold; }"));
  arm->setToolTip(tip);
  connect(arm, &QToolButton::toggled, this, [this](bool on)
  {
    if (m_device)
      m_device->setArmed(on);
  });
  return arm;
}

void OutputFront::showArmKey(QToolButton *arm, bool armed) const
{
  if (!arm)
    return;
  const QSignalBlocker block(arm);
  arm->setChecked(armed);
  arm->setIcon(toggleSwitch(armed, devicePixelRatioF()));
}

QString OutputFront::outKeyStyle(bool armed)
{
  return armed ? keyStyle() + QStringLiteral(" QToolButton { border: 2px solid #d82626; }") : keyStyle();
}

QToolButton *OutputFront::makeEmergencyStopKey(QWidget *parent)
{
  auto *stop = new QToolButton(parent);
  stop->setText(QCoreApplication::translate("PsuFrontPanel", "E-Stop"));
  stop->setToolTip(QCoreApplication::translate("PsuFrontPanel", "Switch the output off at once, without confirmation"));
  stop->setStyleSheet(ControlBar::keyColour(QColor(0xc8, 0x20, 0x20), Qt::white));
  return stop;
}

void OutputFront::lockedTip(QWidget *w, bool external, const QString &owner)
{
  if (!w->property("qtdmm_tip").isValid())
    w->setProperty("qtdmm_tip", w->toolTip());
  const QString own = w->property("qtdmm_tip").toString();
  w->setToolTip(!external ? own
                          : owner.isEmpty() ? QCoreApplication::translate("PsuFrontPanel", "Set from outside (EXT)")
                                            : QCoreApplication::translate("PsuFrontPanel", "Set by %1 (EXT)").arg(owner));
}

QString OutputFront::keyStyle()
{
  return ControlBar::keyColour(QColor(0x4a, 0x4d, 0x52), QColor(0xee, 0xee, 0xee));
}

QLabel *OutputFront::nameTag(const QString &name, const QColor &color, QWidget *parent)
{
  auto *tag = new QLabel(name, parent);
  tag->setTextFormat(Qt::PlainText);
  tag->setStyleSheet(QString("QLabel { background: %1; color: %2; border-radius: 3px; padding: 1px 5px;"
                             " font-weight: bold; }")
                       .arg(color.name(), LcdPanel::segmentsOn(color).name()));
  return tag;
}

void OutputFront::showOutputKey(QToolButton *key, int ch, bool on)
{
  if (!key)
    return;
  // the tooltip it was made with, kept once
  if (!key->property("baseTip").isValid())
    key->setProperty("baseTip", key->toolTip());
  const QString base = key->property("baseTip").toString();
  // an off asked while the device is away goes when it is back: said here,
  // the output is still on until then (R33 C1)
  const bool waiting = m_device && !m_device->isConnected(ch) && m_device->offPendingChannels().contains(ch);
  key->setIcon(led(on, waiting));
  QString tip = base;
  if (waiting)
    tip += '\n' + plainText(tr("Off asked: it goes as soon as the device is back"));
  if (const QString by = m_device ? m_device->heldOffBy(ch) : QString(); !by.isEmpty())
    tip += '\n' + plainText(tr("Switched off by \"%1\": scripts and SCPI clients may not switch it on until you do").arg(by));
  // what it would put out: read first, it may have been switched off and on
  if (m_device && m_device->isConnected(ch) && !on && m_device->reading(ch) == OutputDevice::Reading::Waiting)
    tip += '\n' + plainText(tr("Reading the setpoints first"));
  if (m_device && m_device->isConnected(ch) && m_device->reading(ch) == OutputDevice::Reading::Silent)
    tip += '\n' + plainText(tr("The device does not tell its setpoints: scripts, SCPI clients and alarms may not switch it on"));
  key->setToolTip(tip);
}

bool OutputFront::onKnown(int ch) const
{
  return m_device && m_device->reading(ch) != OutputDevice::Reading::Waiting;
}

QToolButton *OutputFront::makeOutKey(const QString &name, QWidget *parent)
{
  auto *key = new QToolButton(parent);
  key->setText(QStringLiteral("OUT"));
  key->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  key->setStyleSheet(keyStyle());
  key->setToolTip(plainText(tr("%1: output on or off").arg(name)));
  return key;
}

QToolButton *OutputFront::makeAllOffKey()
{
  removeAllOffKey();
  m_allOff = new QToolButton(m_controls);
  // not red: that is the emergency off of all devices in the status bar
  m_allOff->setText(tr("All OUT off"));
  m_allOff->setToolTip(tr("Every output of this device shown off"));
  m_allOff->setStyleSheet(keyStyle());
  connect(m_allOff, &QToolButton::clicked, this, [this]
  {
    if (m_device)
      m_device->allOff();
  });
  return m_allOff;
}

void OutputFront::setTerminal(bool available)
{
  if (available == m_hasTerminal)
    return;
  m_hasTerminal = available;
  rebuild();
}

void OutputFront::setTerminalEnabled(bool enabled)
{
  m_terminalEnabled = enabled;
  if (m_terminal)
    m_terminal->setEnabled(enabled);
}

QToolButton *OutputFront::makeTerminalKey(QWidget *parent)
{
  m_terminal = new QToolButton(parent);
  m_terminal->setObjectName("ui_scpiTerminalKey");
  m_terminal->setAccessibleName(QStringLiteral("SCPI"));
  m_terminal->setToolButtonStyle(Qt::ToolButtonIconOnly);
  m_terminal->setIcon(ControlBar::terminalIcon(QColor(0xee, 0xee, 0xee)));
  m_terminal->setToolTip(ControlBar::terminalTip());
  m_terminal->setStyleSheet(keyStyle());
  m_terminal->setEnabled(m_terminalEnabled);
  connect(m_terminal, &QToolButton::clicked, this, &OutputFront::terminalRequested);
  return m_terminal;
}

void OutputFront::removeAllOffKey()
{
  delete m_allOff;
  m_allOff = nullptr;
}

bool OutputFront::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == m_lcd && event->type() == QEvent::Resize)
    placeCorner();
  return QWidget::eventFilter(watched, event);
}

void OutputFront::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  // taller than the width fills at its narrowest shape, the LCD only
  // painted empty room above and below itself
  if (m_lcd)
    m_lcd->setMaximumHeight(qMax(m_lcd->minimumHeight(), int(width() / m_lcd->minimumAspect()) + 2));
  fitControls();
}

void OutputFront::placeCorner()
{
  // at the right end of the name plate, as high as its letters (FrontPanel)
  const QRectF band = m_lcd ? m_lcd->plateBand() : QRectF();
  if (band.isEmpty())
  {
    m_gear->hide();
    return;
  }
  const int size = qBound(10, int(band.height() * 0.8), 18);
  m_gear->setFixedSize(size, size);
  m_gear->move(int(band.right() - size), int(band.center().y() - size / 2.0));
  m_gear->show();
  m_lcd->setPlateReserve(size + 6);
}
