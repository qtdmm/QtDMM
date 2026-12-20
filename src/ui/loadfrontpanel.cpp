// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/loadfrontpanel.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

#include "ui/plaintext.h"
#include "ui/rotaryknob.h"
#include "ui/views/loadlcdwidget.h"

using Mode = ElectronicLoad::Mode;
using Value = ElectronicLoad::Value;

namespace
{
LoadLcdWidget::Mode lcdMode(Mode mode)
{
  return LoadLcdWidget::Mode(int(mode));
}

/// The knob's steps per mode: coarse and with Shift.
struct Steps { double coarse, fine; };
Steps stepsOf(Mode mode)
{
  switch (mode)
  {
    case Mode::CV: return { 0.1, 0.01 };
    case Mode::CR: return { 1, 0.1 };
    case Mode::CP: return { 1, 0.1 };
    case Mode::CC: break;
  }
  return { 0.1, 0.01 };
}

int decimalsOf(const ElectronicLoad::ChannelInfo &info, Mode mode)
{
  switch (mode)
  {
    case Mode::CV: return info.uDecimals;
    case Mode::CR: return info.rDecimals;
    case Mode::CP: return info.pDecimals;
    case Mode::CC: break;
  }
  return info.iDecimals;
}
}

LoadFrontPanel::LoadFrontPanel(ElectronicLoad *load, QWidget *parent)
  : OutputFront(load, kSendInterval, parent)
  , m_load(load)
  , m_display(new LoadLcdWidget(this))
  , m_grid(new QGridLayout(controls()))
{
  setDisplay(m_display);
  m_grid->setContentsMargins(4, 0, 4, 0);
  m_grid->setHorizontalSpacing(8);
  m_grid->setVerticalSpacing(4);
  if (m_load)
    connect(m_load, &ElectronicLoad::armedChanged, this, &LoadFrontPanel::showArmed);
  rebuild();
}

const LoadFrontPanel::Strip *LoadFrontPanel::strip(int ch) const
{
  const int k = indexOf(m_strips, ch);
  return k < 0 ? nullptr : &m_strips[k];
}

RotaryKnob *LoadFrontPanel::knob(int ch) const
{
  const Strip *s = strip(ch);
  return s ? s->knob : nullptr;
}

QToolButton *LoadFrontPanel::modeKey(int ch, Mode mode) const
{
  const Strip *s = strip(ch);
  return s ? s->modes.value(int(mode)) : nullptr;
}

QToolButton *LoadFrontPanel::inputKey(int ch) const
{
  const Strip *s = strip(ch);
  return s ? s->in : nullptr;
}

// ---------------------------------------------------------------- building

void LoadFrontPanel::rebuild()
{
  for (const Strip &s : std::as_const(m_strips))
    delete s.box;
  m_strips.clear();
  removeAllOffKey();
  delete m_bottom;   // E-Stop and ARM with it
  m_bottom = nullptr;
  m_emergencyStop = nullptr;
  m_arm = nullptr;
  if (!m_load)
    return;

  const QList<int> shown = m_load->shownChannels();
  QList<LoadLcdWidget::Channel> lcd;
  for (int ch : shown)
  {
    const ElectronicLoad::ChannelInfo info = m_load->channel(ch);
    LoadLcdWidget::Channel c;
    c.label = info.name;
    c.color = m_load->color(ch);
    c.uMax = info.uMax;
    c.iMax = info.iMax;
    c.pMax = info.pMax;
    c.rMax = info.rMax;
    c.uDecimals = info.uDecimals;
    c.iDecimals = info.iDecimals;
    c.pDecimals = info.pDecimals;
    c.rDecimals = info.rDecimals;
    lcd << c;
  }
  m_display->setChannels(lcd);

  const int columns = shown.size() <= 2 ? qMax(1, int(shown.size())) : 2;
  for (int k = 0; k < int(shown.size()); ++k)
  {
    const int ch = shown[k];
    const ElectronicLoad::ChannelInfo info = m_load->channel(ch);
    Strip s;
    s.ch = ch;
    s.box = new QWidget(controls());
    auto *row = new QHBoxLayout(s.box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    const QColor color = m_load->color(ch);
    row->addStretch(1);
    // one channel: its name is on the LCD already (L4)
    QLabel *name = nameTag(info.name, color, s.box);
    name->setVisible(shown.size() > 1);
    row->addWidget(name, 0, Qt::AlignVCenter);
    // the modes it has, one pressed
    auto *modes = new QHBoxLayout;
    modes->setSpacing(0);
    for (Mode m : ElectronicLoad::kAllModes)
    {
      auto *key = new QToolButton(s.box);
      key->setText(ElectronicLoad::name(m));
      key->setCheckable(true);
      // the mode in use in the channel's colour, as the generator's shape
      key->setStyleSheet(keyStyle() + QString(" QToolButton:checked { background: %1; color: %2; }")
                                        .arg(color.name(), LoadLcdWidget::segmentsOn(color).name()));
      key->setVisible(info.has(m));
      static const char *tips[] = { QT_TR_NOOP("%1: constant current, the knob in A"),
                                    QT_TR_NOOP("%1: constant voltage, the knob in V"),
                                    QT_TR_NOOP("%1: constant resistance, the knob in Ω"),
                                    QT_TR_NOOP("%1: constant power, the knob in W") };
      key->setToolTip(plainText(tr(tips[int(m)]).arg(info.name)));
      modes->addWidget(key);
      connect(key, &QToolButton::clicked, this, [this, ch, m] { changeMode(ch, m); });
      s.modes << key;
    }
    row->addLayout(modes);
    s.knob = new RotaryKnob(s.box);
    s.knob->setColor(color);
    row->addWidget(s.knob, 0, Qt::AlignVCenter);
    s.in = makeOutKey(info.name, s.box);
    s.in->setText(QStringLiteral("IN"));
    s.in->setToolTip(plainText(tr("%1: input on or off: the load draws or not").arg(info.name)));
    row->addWidget(s.in, 0, Qt::AlignVCenter);
    row->addStretch(1);
    m_grid->addWidget(s.box, k / columns, k % columns);
    connect(s.knob, &RotaryKnob::turned, this, [this, ch](double v) { turned(ch, v); });
    connect(s.in, &QToolButton::clicked, this, [this, ch]
    {
      if (!m_load)
        return;
      if (m_load->state(ch).output)
        m_load->requestOutput(ch, false);
      else
        turnOn(ch);
    });
    m_strips << s;
    setUpKnob(m_strips.last(), m_load->state(ch).mode());
    showState(ch);
  }
  if (shown.isEmpty())
    return;
  m_bottom = new QWidget(controls());
  auto *bottom = new QHBoxLayout(m_bottom);
  bottom->setContentsMargins(0, 0, 0, 0);
  bottom->setSpacing(8);
  m_grid->addWidget(m_bottom, (int(shown.size()) + columns - 1) / columns, 0, 1, columns);
  if (hasTerminal())
    bottom->addWidget(makeTerminalKey(m_bottom));
  if (m_load->confirmOutputOn())
  {
    m_arm = makeArmKey(m_bottom, tr("ARM: IN switches the input on without asking. Not kept: off again after "
                                    "disconnecting, the emergency off or another bench."));
    bottom->addWidget(m_arm);
  }
  bottom->addStretch(1);
  if (shown.size() > 1)
  {
    QToolButton *allOff = makeAllOffKey();
    allOff->setText(tr("All IN off"));
    allOff->setToolTip(tr("Every input of this load shown off"));
    bottom->addWidget(allOff);
  }
  else
  {
    m_emergencyStop = makeEmergencyStopKey(m_bottom);
    m_emergencyStop->setToolTip(tr("Switch the input off at once, without confirmation"));
    bottom->addWidget(m_emergencyStop);
    connect(m_emergencyStop, &QToolButton::clicked, this, [this]
    {
      if (!m_load)
        return;
      for (Strip &strip : m_strips)
        strip.hasPending = false;
      stopSending();
      m_load->allOff();
    });
  }
  showArmed(m_load->armed());
  for (int c = 0; c < 2; ++c)
    m_grid->setColumnStretch(c, c < columns ? 1 : 0);
}

void LoadFrontPanel::changeMode(int ch, Mode mode)
{
  if (!m_load)
    return;
  const ElectronicLoad::ChannelState st = m_load->state(ch);
  // a real load drawing: another mode draws at once by its own setpoint,
  // asked first unless ARMed (L2); the simulation and an input off switch
  if (!st.output || !m_load->confirmOutputOn() || m_load->armed() || (st.modeKnown() && st.mode() == mode))
  {
    m_load->requestMode(ch, mode);
    showState(ch);
    return;
  }
  showState(ch);   // the key back as it was until answered
  const Value v = ElectronicLoad::valueOf(mode);
  const double set = st.at(v).value;
  const QString what = std::isnan(set) ? ElectronicLoad::name(mode)
                                       : QStringLiteral("%1 %2 %3").arg(ElectronicLoad::name(mode))
                                           .arg(QString::number(set, 'f', decimalsOf(m_load->channel(ch), mode)))
                                           .arg(ElectronicLoad::unitOf(v));
  auto *question = new QMessageBox(QMessageBox::Question, tr("Mode"),
                                   plainText(tr("The input is on. Switch to %1? The load draws by it at once.").arg(what)),
                                   QMessageBox::Yes | QMessageBox::No, window());
  question->setAttribute(Qt::WA_DeleteOnClose);
  question->setDefaultButton(QMessageBox::No);
  connect(this, &QObject::destroyed, question, &QMessageBox::close);
  connect(question, &QMessageBox::finished, this, [this, ch, mode](int answer)
  {
    if (answer == QMessageBox::Yes && m_load)
      m_load->requestMode(ch, mode);
    showState(ch);
  });
  question->open();
}

void LoadFrontPanel::setUpKnob(Strip &s, Mode mode)
{
  const ElectronicLoad::ChannelInfo info = m_load->channel(s.ch);
  const Value v = ElectronicLoad::valueOf(mode);
  const Steps steps = stepsOf(mode);
  s.knobMode = mode;
  s.knob->setRange(m_load->minimum(s.ch, v), m_load->maximum(s.ch, v));
  s.knob->setSteps(steps.coarse, steps.fine);
  s.knob->setDecimals(decimalsOf(info, mode));
  // a resistance spans decades: a step is a share of the value
  s.knob->setDecades(mode == Mode::CR);
  s.knob->setUnit(ElectronicLoad::unitOf(v));
  s.knob->setToolTip(plainText(tr("%1: the setpoint of %2 in %3. Wheel or drag: a step, with Shift a finer one; "
                                  "double click: type it.")
                                 .arg(info.name, ElectronicLoad::name(mode), ElectronicLoad::unitOf(v))));
  s.knob->setProperty("qtdmm_tip", QVariant());   // lockedTip() takes the new one
  s.knob->setValue(m_load->state(s.ch).at(v).value);
  s.turning = false;
  s.hasPending = false;
}

void LoadFrontPanel::showArmed(bool armed)
{
  showArmKey(m_arm, armed);
  for (const Strip &s : std::as_const(m_strips))
    s.in->setStyleSheet(outKeyStyle(armed));
}

// ---------------------------------------------------------------- state

void LoadFrontPanel::showState(int ch)
{
  const int k = indexOf(m_strips, ch);
  if (k < 0 || !m_load)
    return;
  Strip &s = m_strips[k];
  const ElectronicLoad::ChannelState st = m_load->state(ch);
  const Mode mode = st.mode();
  // another mode read back: the knob for it
  if (mode != s.knobMode)
    setUpKnob(s, mode);
  const ElectronicLoad::Setting &setting = st.at(ElectronicLoad::valueOf(mode));
  const bool settable = st.connected && !st.external;

  m_display->setValues(k, st.u, st.i, st.p);
  m_display->setInput(k, st.output);
  m_display->setMode(k, st.modeKnown() ? std::optional(lcdMode(mode)) : std::nullopt);
  m_display->setOtherMode(k, st.otherMode);
  m_display->setExternal(k, st.external);
  m_display->setChannelStale(k, !st.connected);
  m_display->setSetpoint(k, std::isfinite(setting.value) ? setting.value : setting.requested);
  if (setting.state == ElectronicLoad::SetState::Pending && !std::isnan(setting.requested))
    m_display->showSetpoint(k, setting.requested);
  QString error = st.fault;
  for (Value v : ElectronicLoad::kAllValues)
    if (error.isEmpty() && st.at(v).state == ElectronicLoad::SetState::Failed)
      error = st.at(v).error;
  // what tripped by its name in place of ERR (OCP)
  m_display->setChannelError(k, error, st.fault);
  showProblems();

  for (int m = 0; m < int(s.modes.size()); ++m)
  {
    QToolButton *key = s.modes[m];
    const QSignalBlocker block(key);
    key->setChecked(st.modeKnown() && m == int(mode));
    key->setEnabled(settable);
    lockedTip(key, st.external, m_load->externalName(ch));
  }
  // a mode chosen on the device that is only read, or not known: no knob for
  // it, and why
  const bool known = st.modeKnown();
  const bool turnable = known && m_load->canSet(ch, ElectronicLoad::valueOf(mode));
  s.knob->setEnabled(settable && turnable);
  lockedTip(s.knob, st.external, m_load->externalName(ch));
  if (!turnable)
  {
    s.hasPending = false;
    s.turning = false;
    QString why = tr("The load is in a mode QtDMM does not know. The mode keys take it back to one it sets.");
    if (known)
      why = tr("%1 was chosen on the load: QtDMM only shows it, its limits are not known.").arg(ElectronicLoad::name(mode));
    else if (!st.otherMode.isEmpty())
      why = tr("%1 runs, chosen on the load. The mode keys take it back to one QtDMM sets.").arg(st.otherMode);
    if (!st.external)
      s.knob->setToolTip(plainText(why));
  }
  s.in->setEnabled(st.connected);
  s.in->setIcon(led(st.output));
  // the knob follows what the load has, unless it is being turned
  if (setting.state == ElectronicLoad::SetState::Confirmed && !s.hasPending && !s.knob->isEditing())
  {
    if (!isSending())
      s.turning = false;
    if (!s.turning)
      s.knob->setValue(setting.value);
  }
  else if (setting.state == ElectronicLoad::SetState::Idle && !s.turning)
    s.knob->setValue(setting.value);
}

QStringList LoadFrontPanel::problems(int ch) const
{
  const ElectronicLoad::ChannelState st = m_load->state(ch);
  const QString name = m_load->channel(ch).name;
  QStringList lines;
  if (!st.fault.isEmpty())
    lines << tr("%1: the load switched the input off: %2. IN switches it on again.").arg(name, st.fault);
  if (!st.otherMode.isEmpty())
    lines << tr("%1: %2 runs, chosen on the load. The mode keys take it back to one QtDMM sets.").arg(name, st.otherMode);
  for (Value v : ElectronicLoad::kAllValues)
  {
    const ElectronicLoad::Setting &setting = st.at(v);
    if (setting.state != ElectronicLoad::SetState::Failed)
      continue;
    lines << (v == Value::Mode ? tr("%1: the mode was not set: %2").arg(name, setting.error)
                               : tr("%1: the setpoint in %2 was not set: %3").arg(name, ElectronicLoad::unitOf(v),
                                                                                  setting.error));
  }
  return lines;
}

void LoadFrontPanel::showProblems()
{
  QStringList lines;
  for (const Strip &s : std::as_const(m_strips))
    lines << problems(s.ch);
  m_display->setToolTip(plainText(lines.join('\n')));
}

void LoadFrontPanel::turned(int ch, double value)
{
  const int k = indexOf(m_strips, ch);
  if (k < 0)
    return;
  m_display->showSetpoint(k, value);
  Strip &s = m_strips[k];
  s.turning = true;
  s.pending = value;
  s.hasPending = true;
  sendSoon();
}

bool LoadFrontPanel::sendPending()
{
  // as the supply's front: the last value turned goes once the load answered the one before
  bool waiting = false;
  for (Strip &s : m_strips)
  {
    if (!m_load)
      break;
    const Value v = ElectronicLoad::valueOf(s.knobMode);
    if (s.hasPending && m_load->state(s.ch).at(v).state == ElectronicLoad::SetState::Pending)
      waiting = true;
    else if (s.hasPending)
    {
      s.hasPending = false;
      m_load->requestValue(s.ch, v, s.pending);
      waiting = true;
    }
  }
  return waiting;
}

void LoadFrontPanel::releaseKnobs()
{
  for (Strip &s : m_strips)
    s.turning = false;
}

void LoadFrontPanel::turnOn(int ch)
{
  if (!m_load)
    return;
  if (!m_load->confirmOutputOn() || m_load->armed())
  {
    m_load->requestOutput(ch, true);
    return;
  }
  // what it will draw: the mode and its setpoint as the load has them
  const ElectronicLoad::ChannelState st = m_load->state(ch);
  const Mode mode = st.mode();
  const Value v = ElectronicLoad::valueOf(mode);
  const double set = st.at(v).value;
  QString what = st.otherMode.isEmpty() ? tr("mode not known") : st.otherMode;
  if (st.modeKnown())
    what = std::isnan(set) ? ElectronicLoad::name(mode)
                           : QStringLiteral("%1 %2 %3").arg(ElectronicLoad::name(mode))
                               .arg(QString::number(set, 'f', decimalsOf(m_load->channel(ch), mode)))
                               .arg(ElectronicLoad::unitOf(v));
  // after a trip: why it is off, before it draws again
  const QString text = st.fault.isEmpty()
                         ? tr("Switch the input on (%1)? The load draws from what is connected.").arg(what)
                         : tr("The load switched the input off: %1. Switch it on again (%2)? The load draws from what is connected.")
                             .arg(st.fault, what);
  auto *question = new QMessageBox(QMessageBox::Question, tr("Input on"), plainText(text),
                                   QMessageBox::Yes | QMessageBox::No, window());
  question->setAttribute(Qt::WA_DeleteOnClose);
  question->setDefaultButton(QMessageBox::No);
  connect(this, &QObject::destroyed, question, &QMessageBox::close);
  connect(question, &QMessageBox::finished, this, [this, ch](int answer)
  {
    if (answer == QMessageBox::Yes && m_load)
      m_load->requestOutput(ch, true);
  });
  question->open();
}
