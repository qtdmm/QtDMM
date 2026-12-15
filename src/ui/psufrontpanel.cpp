// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/psufrontpanel.h"

#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "core/powersupply.h"
#include "ui/controlbar.h"
#include "ui/rotaryknob.h"
#include "ui/plaintext.h"
#include "ui/views/psulcdwidget.h"

namespace
{
PsuLcdWidget::Mode lcdMode(PowerSupply::Mode mode)
{
  return mode == PowerSupply::Mode::CV ? PsuLcdWidget::Mode::CV
         : mode == PowerSupply::Mode::CC ? PsuLcdWidget::Mode::CC
                                         : PsuLcdWidget::Mode::None;
}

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

PsuFrontPanel::PsuFrontPanel(PowerSupply *supply, QWidget *parent)
  : OutputFront(parent)
  , m_supply(supply)
  , m_display(new PsuLcdWidget(this))
  , m_grid(new QGridLayout(controls()))
  , m_send(new QTimer(this))
{
  setDisplay(m_display);
  m_grid->setContentsMargins(4, 0, 4, 0);
  m_grid->setHorizontalSpacing(8);
  m_grid->setVerticalSpacing(4);

  // the first turn goes at once, the next at most every kSendInterval
  m_send->setSingleShot(true);
  m_send->setInterval(kSendInterval);
  connect(m_send, &QTimer::timeout, this, &PsuFrontPanel::sendPending);

  if (m_supply)
  {
    connect(m_supply, &PowerSupply::stateChanged, this, &PsuFrontPanel::showState);
    connect(m_supply, &PowerSupply::settingsChanged, this, &PsuFrontPanel::rebuild);
    connect(m_supply, &PowerSupply::armedChanged, this, &PsuFrontPanel::showArmed);
  }
  rebuild();
}

QDoubleSpinBox *PsuFrontPanel::ovpBox(int ch) const
{
  for (const Strip &s : m_strips)
    if (s.ch == ch)
      return s.ovp;
  return nullptr;
}

QDoubleSpinBox *PsuFrontPanel::ocpBox(int ch) const
{
  for (const Strip &s : m_strips)
    if (s.ch == ch)
      return s.ocp;
  return nullptr;
}

RotaryKnob *PsuFrontPanel::knob(int ch) const
{
  for (const Strip &s : m_strips)
    if (s.ch == ch)
      return s.knob;
  return nullptr;
}

QToolButton *PsuFrontPanel::outputKey(int ch) const
{
  for (const Strip &s : m_strips)
    if (s.ch == ch)
      return s.out;
  return nullptr;
}

// ---------------------------------------------------------------- building

void PsuFrontPanel::rebuild()
{
  for (const Strip &s : std::as_const(m_strips))
    delete s.box;
  m_strips.clear();
  delete m_allOff;
  m_allOff = nullptr;
  delete m_emergencyStop;
  m_emergencyStop = nullptr;
  delete m_bottomLeft;   // ARM and the protection key with it
  m_bottomLeft = nullptr;
  m_arm = nullptr;
  m_protection = nullptr;
  if (!m_supply)
    return;

  const QList<int> shown = m_supply->shownChannels();
  QList<PsuLcdWidget::Channel> lcd;
  for (int ch : shown)
  {
    const PowerSupply::ChannelInfo info = m_supply->channel(ch);
    PsuLcdWidget::Channel c;
    c.label = info.name;
    c.color = m_supply->color(ch);
    c.current = info.caps & PowerSupply::MeasureCurrent;
    c.uMax = info.uMax;
    c.iMax = info.iMax;
    c.uDecimals = info.uDecimals;
    c.iDecimals = info.iDecimals;
    lcd << c;
  }
  m_display->setChannels(lcd);

  // the controls as the blocks: one row for one or two, else 2×2
  const QString key = ControlBar::keyColour(QColor(0x4a, 0x4d, 0x52), QColor(0xee, 0xee, 0xee));
  const int columns = shown.size() <= 2 ? qMax(1, int(shown.size())) : 2;
  for (int k = 0; k < int(shown.size()); ++k)
  {
    const int ch = shown[k];
    const PowerSupply::ChannelInfo info = m_supply->channel(ch);
    const PowerSupply::ChannelSettings set = m_supply->settings(ch);
    Strip s;
    s.ch = ch;
    s.box = new QWidget(controls());
    auto *column = new QVBoxLayout(s.box);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(2);
    auto *row = new QHBoxLayout;
    row->setSpacing(6);
    column->addLayout(row);
    // the channel's name on its colour, as on the LCD, for knob and key
    auto *name = new QLabel(info.name, s.box);
    name->setTextFormat(Qt::PlainText);
    const QColor color = m_supply->color(ch);
    name->setStyleSheet(QString("QLabel { background: %1; color: %2; border-radius: 3px; padding: 1px 5px;"
                                " font-weight: bold; }")
                          .arg(color.name(), PsuLcdWidget::segmentsOn(color).name()));
    s.knob = new RotaryKnob(s.box);
    s.knob->setRange(m_supply->minimum(ch, PowerSupply::Value::Voltage), m_supply->maximum(ch, PowerSupply::Value::Voltage));
    s.knob->setSteps(set.stepCoarse, set.stepFine);
    s.knob->setDecimals(info.uDecimals);
    s.knob->setColor(color);
    s.knob->setUnit(QStringLiteral("V"));
    s.knob->setToolTip(tr("%1: the voltage. Wheel or drag: %2 V a step, with Shift %3 V; double click: type it.")
                         .arg(info.name).arg(set.stepCoarse).arg(set.stepFine));
    if (info.caps & PowerSupply::SetCurrent)
    {
      s.current = new RotaryKnob(s.box);
      s.current->setRange(0, info.iMax);
      s.current->setSteps(0.1, 0.01);
      s.current->setDecimals(info.iDecimals);
      s.current->setUnit(QStringLiteral("A"));
      s.current->setColor(color);
      s.current->setToolTip(plainText(tr("%1: current limit").arg(info.name)));
    }
    s.out = new QToolButton(s.box);
    s.out->setText(QStringLiteral("OUT"));
    s.out->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    s.out->setStyleSheet(key);
    s.out->setToolTip(plainText(tr("%1: output on or off").arg(info.name)));
    row->addStretch(1);
    row->addWidget(name, 0, Qt::AlignVCenter);
    row->addWidget(s.knob, 0, Qt::AlignVCenter);
    if (s.current) row->addWidget(s.current, 0, Qt::AlignVCenter);
    row->addWidget(s.out, 0, Qt::AlignVCenter);
    row->addStretch(1);
    if (info.caps & PowerSupply::Protection)
    {
      // OVP and OCP below the knobs: set seldom, so shown on request
      s.protection = new QWidget(s.box);
      auto *limits = new QHBoxLayout(s.protection);
      limits->setContentsMargins(0, 0, 0, 0);
      limits->addStretch(1);
      auto field = [&](const QString &label, const QString &unit, int decimals, double max, const QString &tip)
      {
        auto *l = new QLabel(label, s.protection);
        auto *box = new QDoubleSpinBox(s.protection);
        box->setDecimals(decimals);
        box->setRange(0, max);
        box->setSuffix(' ' + unit);
        box->setKeyboardTracking(false);
        box->setToolTip(tip);
        limits->addWidget(l);
        limits->addWidget(box);
        return box;
      };
      s.ovp = field(QStringLiteral("OVP"), QStringLiteral("V"), info.uDecimals, info.uMax * 1.1,
                    tr("%1: over-voltage protection, the output goes off above it").arg(info.name));
      s.ocp = field(QStringLiteral("OCP"), QStringLiteral("A"), info.iDecimals, info.iMax * 1.1,
                    tr("%1: over-current protection, the output goes off above it").arg(info.name));
      limits->addStretch(1);
      s.protection->hide();
      column->addWidget(s.protection);
      connect(s.ovp, &QDoubleSpinBox::valueChanged, this, [this, ch](double v)
      { if (m_supply) m_supply->requestValue(ch, PowerSupply::Value::Ovp, v); });
      connect(s.ocp, &QDoubleSpinBox::valueChanged, this, [this, ch](double v)
      { if (m_supply) m_supply->requestValue(ch, PowerSupply::Value::Ocp, v); });
    }
    m_grid->addWidget(s.box, k / columns, k % columns);
    connect(s.knob, &RotaryKnob::turned, this, [this, ch](double v) { turned(ch, v); });
    if (s.current)
      connect(s.current, &RotaryKnob::turned, this, [this, ch](double value) { turnedCurrent(ch, value); });
    connect(s.out, &QToolButton::clicked, this, [this, ch]
    {
      if (!m_supply)
        return;
      if (m_supply->state(ch).output)
        m_supply->requestOutput(ch, false);
      else
        turnOn(ch);
    });
    m_strips << s;
    showState(ch);
  }
  if (shown.size() > 1)
  {
    m_allOff = new QToolButton(controls());
    // not red: that is the emergency off of all devices in the status bar
    m_allOff->setText(tr("All OUT off"));
    m_allOff->setToolTip(tr("Every output of this device shown off"));
    m_allOff->setStyleSheet(ControlBar::keyColour(QColor(0x4a, 0x4d, 0x52), QColor(0xee, 0xee, 0xee)));
    // below the channels, at the right: the controls stay under their blocks
    m_grid->addWidget(m_allOff, (int(shown.size()) + columns - 1) / columns, 0, 1, columns, Qt::AlignRight);
    connect(m_allOff, &QToolButton::clicked, this, [this]
    {
      if (m_supply)
        m_supply->allOff();
    });
  }
  else if (shown.size() == 1)
  {
    // one channel: no All OUT off, an emergency stop instead
    m_emergencyStop = new QToolButton(controls());
    m_emergencyStop->setText(tr("EMERGENCY STOP"));
    m_emergencyStop->setToolTip(tr("Switch the output off at once, without confirmation"));
    m_emergencyStop->setStyleSheet(ControlBar::keyColour(QColor(0xc8, 0x20, 0x20), Qt::white));
    m_grid->addWidget(m_emergencyStop, (int(shown.size()) + columns - 1) / columns, 0, 1, columns, Qt::AlignRight);
    connect(m_emergencyStop, &QToolButton::clicked, this, [this]
    {
      if (!m_supply)
        return;
      for (Strip &strip : m_strips)
        strip.hasPending = false;
      m_send->stop();
      m_supply->allOff();
    });
  }
  const bool protection = std::any_of(m_strips.cbegin(), m_strips.cend(), [](const Strip &s) { return s.protection; });
  if ((m_supply->confirmOutputOn() || protection) && !shown.isEmpty())
  {
    m_bottomLeft = new QWidget(controls());
    auto *left = new QHBoxLayout(m_bottomLeft);
    left->setContentsMargins(0, 0, 0, 0);
    left->setSpacing(8);
    m_grid->addWidget(m_bottomLeft, (int(shown.size()) + columns - 1) / columns, 0, 1, columns, Qt::AlignLeft);
  }
  if (protection && m_bottomLeft)
  {
    m_protection = new QToolButton(m_bottomLeft);
    m_protection->setText(tr("OVP/OCP"));
    m_protection->setCheckable(true);
    m_protection->setStyleSheet(ControlBar::keyColour(QColor(0x4a, 0x4d, 0x52), QColor(0xee, 0xee, 0xee)));
    m_protection->setToolTip(tr("Shows the protection thresholds: above them the device switches the output off"));
    m_bottomLeft->layout()->addWidget(m_protection);
    connect(m_protection, &QToolButton::toggled, this, [this](bool on)
    {
      for (const Strip &s : std::as_const(m_strips))
        if (s.protection)
          s.protection->setVisible(on);
    });
  }
  if (m_supply->confirmOutputOn() && m_bottomLeft)
  {
    m_arm = new QToolButton(m_bottomLeft);
    m_arm->setText(QStringLiteral("ARM"));
    m_arm->setCheckable(true);
    m_arm->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_arm->setIconSize(QSize(16, 22));
    m_arm->setStyleSheet(QStringLiteral("QToolButton { border: none; background: transparent; font-weight: bold; }"));
    m_arm->setToolTip(tr("ARM: OUT switches the output on without asking. Not kept: off again after "
                         "disconnecting, the emergency off or another bench."));
    m_bottomLeft->layout()->addWidget(m_arm);
    connect(m_arm, &QToolButton::toggled, this, [this](bool on)
    {
      if (m_supply)
        m_supply->setArmed(on);
    });
  }
  showArmed(m_supply->armed());
  for (int c = 0; c < 2; ++c)
    m_grid->setColumnStretch(c, c < columns ? 1 : 0);
}

void PsuFrontPanel::showArmed(bool armed)
{
  if (m_arm)
  {
    const QSignalBlocker block(m_arm);
    m_arm->setChecked(armed);
    m_arm->setIcon(toggleSwitch(armed, devicePixelRatioF()));
  }
  // armed: the OUT keys framed red, a click switches at once
  const QString key = ControlBar::keyColour(QColor(0x4a, 0x4d, 0x52), QColor(0xee, 0xee, 0xee));
  for (const Strip &s : std::as_const(m_strips))
    s.out->setStyleSheet(armed ? key + QStringLiteral(" QToolButton { border: 2px solid #d82626; }") : key);
}

// ---------------------------------------------------------------- state

void PsuFrontPanel::showState(int ch)
{
  int k = 0;
  while (k < int(m_strips.size()) && m_strips[k].ch != ch)
    ++k;
  if (k == int(m_strips.size()) || !m_supply)
    return;
  Strip &s = m_strips[k];
  const PowerSupply::ChannelState st = m_supply->state(ch);
  const PowerSupply::Setting &voltage = st.at(PowerSupply::Value::Voltage);
  const PowerSupply::Setting &current = st.at(PowerSupply::Value::Current);
  const bool settable = st.connected && !st.external && (m_supply->channel(ch).caps & PowerSupply::SetVoltage);

  m_display->setValues(k, st.u, st.i, st.p);
  m_display->setSetpoints(k, voltage.value,
                           (m_supply->channel(ch).caps & PowerSupply::SetCurrent) ? current.value : PsuLcdWidget::kNone);
  m_display->setOutput(k, st.output);
  m_display->setMode(k, lcdMode(st.mode));
  m_display->setExternal(k, st.external);
  m_display->setChannelStale(k, !st.connected);
  // what tripped (OVP ...) first: it says why the output went off
  m_display->setChannelError(k, !st.fault.isEmpty() ? st.fault
                                : voltage.state == PowerSupply::SetState::Failed ? voltage.error : QString());
  // the device's setpoint once after connecting: what turning starts from
  if (!st.connected)
    s.startShown = false;
  else if (!s.startShown && !std::isnan(voltage.value) && !s.turning)
  {
    s.startShown = true;
    m_display->showSetpoint(k, voltage.value);
  }
  // settling on a value sent: SET shows it until the device answers
  if (voltage.state == PowerSupply::SetState::Pending && !std::isnan(voltage.requested))
    m_display->showSetpoint(k, voltage.requested);
  m_display->setToolTip(!st.fault.isEmpty()
                          ? tr("%1: the device switched the output off: %2. OUT switches it on again.")
                              .arg(m_supply->channel(ch).name, st.fault)
                          : voltage.state == PowerSupply::SetState::Failed
                          ? tr("%1: the voltage was not set: %2").arg(m_supply->channel(ch).name, voltage.error)
                          : QString());

  s.knob->setEnabled(settable);
  s.out->setEnabled(st.connected);
  s.out->setIcon(led(st.output));
  // the knob follows the device once what was sent came back and nobody turns it
  if (voltage.state == PowerSupply::SetState::Confirmed && !s.hasPending && !s.knob->isEditing())
  {
    if (!m_send->isActive())
      s.turning = false;
    if (!s.turning)
      s.knob->setValue(voltage.value);
  }
  else if (voltage.state == PowerSupply::SetState::Idle && !s.turning)
    s.knob->setValue(voltage.value);
  if (s.current && current.state == PowerSupply::SetState::Confirmed && !s.current->isEditing())
    s.current->setValue(current.value);
  // the thresholds as the device has them, unless one is being typed
  auto follow = [&](QDoubleSpinBox *box, double value)
  {
    if (!box)
      return;
    box->setEnabled(settable);
    if (!box->hasFocus() && !std::isnan(value))
    {
      const QSignalBlocker block(box);
      box->setValue(value);
    }
  };
  follow(s.ovp, st.at(PowerSupply::Value::Ovp).value);
  follow(s.ocp, st.at(PowerSupply::Value::Ocp).value);
}

void PsuFrontPanel::turned(int ch, double value)
{
  for (int k = 0; k < int(m_strips.size()); ++k)
  {
    Strip &s = m_strips[k];
    if (s.ch != ch)
      continue;
    m_display->showSetpoint(k, value);
    s.turning = true;
    s.pending = value;
    s.hasPending = true;
  }
  if (!m_send->isActive())
    sendPending();
}

void PsuFrontPanel::turnedCurrent(int ch, double value)
{
  for (Strip &s : m_strips)
    if (s.ch == ch)
    {
      s.pendingCurrent = value;
      s.hasPendingCurrent = true;
    }
  if (!m_send->isActive())
    sendPending();
}

void PsuFrontPanel::sendPending()
{
  // what was turned goes once the device answered what went before: a
  // supply settling on a new value does not answer, steps sent meanwhile
  // would be lost; the last value is what counts
  bool waiting = false;
  for (Strip &s : m_strips)
  {
    if (!m_supply)
      break;
    const PowerSupply::ChannelState st = m_supply->state(s.ch);
    const PowerSupply::Setting &voltage = st.at(PowerSupply::Value::Voltage);
    const PowerSupply::Setting &current = st.at(PowerSupply::Value::Current);
    if (s.hasPending && voltage.state == PowerSupply::SetState::Pending)
      waiting = true;
    else if (s.hasPending)
    {
      s.hasPending = false;
      m_supply->requestValue(s.ch, PowerSupply::Value::Voltage, s.pending);
      waiting = true;
    }
    if (s.hasPendingCurrent && current.state == PowerSupply::SetState::Pending)
      waiting = true;
    else if (s.hasPendingCurrent)
    {
      s.hasPendingCurrent = false;
      m_supply->requestValue(s.ch, PowerSupply::Value::Current, s.pendingCurrent);
      waiting = true;
    }
  }
  if (waiting)
  {
    m_send->start();
    return;
  }
  // nothing more turned: the knobs follow the device again
  for (int k = 0; k < int(m_strips.size()); ++k)
    m_strips[k].turning = false;
  for (const Strip &st : std::as_const(m_strips))
    showState(st.ch);
}

void PsuFrontPanel::turnOn(int ch)
{
  if (!m_supply)
    return;
  if (!m_supply->confirmOutputOn() || m_supply->armed())
  {
    m_supply->requestOutput(ch, true);
    return;
  }
  // what goes on: the setpoint and the current limit as the device has them
  const PowerSupply::ChannelState st = m_supply->state(ch);
  const PowerSupply::Setting &voltage = st.at(PowerSupply::Value::Voltage);
  const PowerSupply::Setting &current = st.at(PowerSupply::Value::Current);
  const PowerSupply::ChannelInfo info = m_supply->channel(ch);
  QString values;
  if (!std::isnan(voltage.value))
    values = QString::number(voltage.value, 'f', info.uDecimals) + " V";
  if (!std::isnan(current.value))
    values = tr("%1, limit %2 A").arg(values, QString::number(current.value, 'f', info.iDecimals));
  const QString text = values.isEmpty() ? tr("Switch the output on? The voltage reaches what is connected.")
                                        : tr("Switch the output on (%1)? The voltage reaches what is connected.").arg(values);
  // of the window, not of the panel: a client may close the device meanwhile
  auto *question = new QMessageBox(QMessageBox::Question, tr("Output on"), plainText(text),
                                   QMessageBox::Yes | QMessageBox::No, window());
  question->setAttribute(Qt::WA_DeleteOnClose);
  question->setDefaultButton(QMessageBox::No);
  connect(this, &QObject::destroyed, question, &QMessageBox::close);
  connect(question, &QMessageBox::finished, this, [this, ch](int answer)
  {
    if (answer == QMessageBox::Yes && m_supply)
      m_supply->requestOutput(ch, true);
  });
  question->open();
}
