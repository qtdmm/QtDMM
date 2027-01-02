// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/genfrontpanel.h"

#include <QCoreApplication>

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

#include "ui/rotaryknob.h"
#include "ui/plaintext.h"
#include "ui/views/genlcdwidget.h"

namespace
{
using Shape = FunctionGenerator::Shape;
using Value = FunctionGenerator::Value;
constexpr std::array<Shape, FunctionGenerator::kBasicShapes> kBasic { Shape::Sine, Shape::Square, Shape::Ramp, Shape::Pulse };
constexpr std::array<Value, FunctionGenerator::kValues> kAll { Value::Frequency, Value::Amplitude, Value::Offset, Value::Duty,
                                                               Value::Symmetry };

// a shape key's symbol, light on the dark key
QIcon shapeIcon(Shape shape)
{
  QPixmap pm(28, 16);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing, true);
  p.setPen(QPen(QColor(0xee, 0xee, 0xee), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPath(GenLcdWidget::shapePath(shape, QRectF(3, 3, 22, 10)));
  return QIcon(pm);
}

QString shapeTip(Shape shape)
{
  switch (shape)
  {
    case Shape::Sine: return GenFrontPanel::tr("Sine");
    case Shape::Square: return GenFrontPanel::tr("Square");
    case Shape::Ramp: return GenFrontPanel::tr("Ramp (triangle; its symmetry on the last knob)");
    case Shape::Pulse: return GenFrontPanel::tr("Pulse (its duty cycle on the last knob)");
    case Shape::Arbitrary: return GenFrontPanel::tr("The generator's other shapes");
  }
  return QString();
}

size_t at(Value v)
{
  return size_t(v);
}
}

GenFrontPanel::GenFrontPanel(FunctionGenerator *generator, QWidget *parent)
  : OutputFront(generator, kSendInterval, parent)
  , m_generator(generator)
  , m_display(new GenLcdWidget(this))
  , m_row(new QHBoxLayout)
{
  setDisplay(m_display);
  auto *controlsLayout = new QVBoxLayout(controls());
  controlsLayout->setContentsMargins(4, 0, 4, 0);
  controlsLayout->setSpacing(4);
  m_row->setSpacing(12);
  controlsLayout->addLayout(m_row);

  rebuild();
}

const GenFrontPanel::Strip *GenFrontPanel::strip(int ch) const
{
  const int k = indexOf(m_strips, ch);
  return k < 0 ? nullptr : &m_strips[k];
}

RotaryKnob *GenFrontPanel::knob(int ch, Value v) const
{
  const Strip *s = strip(ch);
  return s ? s->knob[at(v)] : nullptr;
}

QToolButton *GenFrontPanel::shapeKey(int ch, Shape shape) const
{
  const Strip *s = strip(ch);
  return s ? s->shape[size_t(shape)] : nullptr;
}

QToolButton *GenFrontPanel::outputKey(int ch) const
{
  const Strip *s = strip(ch);
  return s ? s->out : nullptr;
}

// ---------------------------------------------------------------- building

void GenFrontPanel::rebuild()
{
  for (const Strip &s : std::as_const(m_strips))
    delete s.box;
  m_strips.clear();
  removeAllOffKey();
  delete m_bottom;
  m_bottom = nullptr;
  if (!m_generator)
    return;

  const QList<int> shown = m_generator->shownChannels();
  QList<GenLcdWidget::Channel> lcd;
  for (int ch : shown)
  {
    const FunctionGenerator::ChannelInfo info = m_generator->channel(ch);
    GenLcdWidget::Channel c;
    c.label = info.name;
    c.color = m_generator->color(ch);
    c.ampMax = info.ampMax;
    c.offsetMax = info.offsetMax;
    c.ampDecimals = info.ampDecimals;
    c.offsetDecimals = info.offsetDecimals;
    c.percentDecimals = info.percentDecimals;
    lcd << c;
  }
  m_display->setChannels(lcd);

  for (int k = 0; k < int(shown.size()); ++k)
  {
    Strip s;
    s.ch = shown[k];
    buildStrip(s, k);
    m_strips << s;
  }
  for (const Strip &s : std::as_const(m_strips))
    showState(s.ch);
  if (shown.size() <= 1 && !hasTerminal())
    return;
  m_bottom = new QWidget(controls());
  auto *bottom = new QHBoxLayout(m_bottom);
  bottom->setContentsMargins(0, 0, 0, 0);
  if (hasTerminal())
    bottom->addWidget(makeTerminalKey(m_bottom));
  bottom->addStretch(1);
  if (shown.size() > 1)
    bottom->addWidget(makeAllOffKey());
  controls()->layout()->addWidget(m_bottom);
}

void GenFrontPanel::buildStrip(Strip &s, int column)
{
  const int ch = s.ch;
  const FunctionGenerator::ChannelInfo info = m_generator->channel(ch);
  const FunctionGenerator::ChannelSettings set = m_generator->settings(ch);
  const QColor color = m_generator->color(ch);
  // the shape on: the key in the channel's colour
  const QString shapeKeyStyle =
    keyStyle() + QString(" QToolButton:checked { background: %1; color: %2; }").arg(color.name(), GenLcdWidget::segmentsOn(color).name());

  s.box = new QWidget(controls());
  auto *box = new QVBoxLayout(s.box);
  box->setContentsMargins(0, 0, 0, 0);
  box->setSpacing(4);

  // the name, the shapes, OUT
  auto *keys = new QHBoxLayout;
  keys->setSpacing(4);
  keys->addWidget(nameTag(info.name, color, s.box), 0, Qt::AlignVCenter);
  for (Shape shape : kBasic)
  {
    if (!info.shapes.contains(shape))
      continue;
    auto *b = new QToolButton(s.box);
    b->setIcon(shapeIcon(shape));
    b->setIconSize(QSize(28, 16));
    b->setCheckable(true);
    b->setStyleSheet(shapeKeyStyle);
    b->setToolTip(plainText(QString("%1: %2").arg(info.name, shapeTip(shape))));
    connect(b, &QToolButton::clicked, this, [this, ch, shape]
    {
      if (m_generator)
        m_generator->requestShape(ch, shape);
      showState(ch);   // the key stays as the device has it until it answers
    });
    s.shape[size_t(shape)] = b;
    keys->addWidget(b);
  }
  if (!info.arbitrary.isEmpty())
  {
    auto *more = new QToolButton(s.box);
    more->setIcon(shapeIcon(Shape::Arbitrary));
    more->setIconSize(QSize(28, 16));
    more->setCheckable(true);
    more->setStyleSheet(shapeKeyStyle);
    more->setToolTip(plainText(QString("%1: %2").arg(info.name, shapeTip(Shape::Arbitrary))));
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    for (const QString &arb : info.arbitrary)
      menu->addAction(arb, this, [this, ch, arb]
      {
        if (m_generator)
          m_generator->requestShape(ch, Shape::Arbitrary, arb);
      });
    more->setMenu(menu);
    s.shape[size_t(Shape::Arbitrary)] = more;
    keys->addWidget(more);
  }
  keys->addStretch(1);
  s.out = makeOutKey(info.name, s.box);
  connect(s.out, &QToolButton::clicked, this, [this, ch]
  {
    if (!m_generator)
      return;
    const bool on = !m_generator->state(ch).output;
    if (!on || m_generator->reading(ch) != OutputDevice::Reading::Silent)
    {
      m_generator->requestOutput(ch, on, true);
      return;
    }
    // it does not tell what it is set to: nobody sees here what would go out
    auto *question = new QMessageBox(QMessageBox::Question, tr("Output on"),
                                     plainText(tr("Switch the output on? The device does not tell its settings, look at it first: "
                                                  "the signal reaches what is connected.")),
                                     QMessageBox::Yes | QMessageBox::No, window());
    question->setDefaultButton(QMessageBox::No);
    ask(ch, question, [this, ch](int answer)
    {
      if (answer == QMessageBox::Yes && m_generator)
        m_generator->requestOutput(ch, true, true);
    });
  });
  keys->addWidget(s.out, 0, Qt::AlignVCenter);
  box->addLayout(keys);

  // the knobs, each with its caption below
  auto *knobs = new QHBoxLayout;
  knobs->setSpacing(6);
  knobs->addStretch(1);
  struct Spec
  {
    Value v;
    QString caption, tip, unit;
    double coarse, fine;
    int decimals;
  };
  const QList<Spec> specs = {
    { Value::Frequency, tr("Frequency"), tr("1-2-5 a step, with Shift by 1 in the third digit; double click: type it (\"1kHz\")"),
      QStringLiteral("Hz"), 0, 0, 3 },
    { Value::Amplitude, tr("Amplitude"), tr("Peak to peak. Wheel or drag: %1 V a step, with Shift %2 V").arg(set.ampStepCoarse).arg(set.ampStepFine),
      QStringLiteral("Vpp"), set.ampStepCoarse, set.ampStepFine, info.ampDecimals },
    { Value::Offset, tr("Offset"), tr("Wheel or drag: %1 V a step, with Shift %2 V").arg(set.offsetStepCoarse).arg(set.offsetStepFine),
      QStringLiteral("V"), set.offsetStepCoarse, set.offsetStepFine, info.offsetDecimals },
    { Value::Duty, tr("Duty cycle"), tr("Of the pulse: 1 % a step, with Shift 0.1 %"), QStringLiteral("%"), 1, 0.1,
      info.percentDecimals },
    { Value::Symmetry, tr("Symmetry"), tr("Of the ramp, rising part: 1 % a step, with Shift 0.1 %"), QStringLiteral("%"), 1, 0.1,
      info.percentDecimals },
  };
  for (const Spec &spec : specs)
  {
    auto *holder = new QWidget(s.box);
    auto *col = new QVBoxLayout(holder);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(1);
    auto *k = new RotaryKnob(holder);
    k->setColor(color);
    k->setUnit(spec.unit);
    if (spec.v == Value::Frequency)
      k->setDecades(true);
    else
    {
      k->setSteps(spec.coarse, spec.fine);
      k->setDecimals(spec.decimals);
    }
    k->setToolTip(plainText(QString("%1, %2: %3").arg(info.name, spec.caption, spec.tip)));
    auto *caption = new QLabel(spec.caption, holder);
    caption->setAlignment(Qt::AlignHCenter);
    QFont f = caption->font();
    f.setPointSizeF(f.pointSizeF() * 0.85);
    caption->setFont(f);
    col->addWidget(k, 0, Qt::AlignHCenter);
    col->addWidget(caption, 0, Qt::AlignHCenter);
    knobs->addWidget(holder);
    s.knob[at(spec.v)] = k;
    s.knobBox[at(spec.v)] = holder;
    connect(k, &RotaryKnob::turned, this, [this, ch, v = spec.v](double value) { turned(ch, v, value); });
  }
  knobs->addStretch(1);
  box->addLayout(knobs);

  m_row->insertWidget(column, s.box, 1);
}

// ---------------------------------------------------------------- state

void GenFrontPanel::showState(int ch)
{
  const int k = indexOf(m_strips, ch);
  if (k < 0 || !m_generator)
    return;
  Strip &s = m_strips[k];
  const FunctionGenerator::ChannelState st = m_generator->state(ch);
  const bool settable = st.connected && !st.external;
  const bool failed = st.setState == FunctionGenerator::SetState::Failed;

  // what is shown: the knob while it is the user's, else what was read
  // back, else what was sent
  std::array<double, FunctionGenerator::kValues> shownValue {};
  for (Value v : kAll)
  {
    const double read = st.get(v);
    shownValue[at(v)] = s.turning[at(v)] ? s.knob[at(v)]->value() : !std::isnan(read) ? read : st.requested[at(v)];
  }
  m_display->setShape(k, st.shape, st.arbitrary);
  m_display->setValues(k, shownValue[at(Value::Frequency)], shownValue[at(Value::Amplitude)], shownValue[at(Value::Offset)],
                       shownValue[at(Value::Duty)], shownValue[at(Value::Symmetry)]);
  m_display->setOutput(k, st.output);
  m_display->setExternal(k, st.external);
  m_display->setStale(!st.connected);
  m_display->setChannelError(k, failed ? st.error : QString());
  showProblems();
  if (st.setState == FunctionGenerator::SetState::Pending)
    m_display->markSet(k);

  for (size_t i = 0; i < s.shape.size(); ++i)
    if (s.shape[i])
    {
      s.shape[i]->setEnabled(settable);
      s.shape[i]->setChecked(st.shape == Shape(i));
    }
  s.out->setEnabled((settable && onKnown(ch)) || st.output);   // off always (R33-02)
  showOutputKey(s.out, ch, st.output);

  for (Value v : kAll)
  {
    RotaryKnob *knob = s.knob[at(v)];
    s.knobBox[at(v)]->setVisible(m_generator->takes(ch, v));
    knob->setEnabled(settable);
    lockedTip(knob, st.external, m_generator->externalName(ch));
    // the limits move with the other values (offset and amplitude) and the shape
    knob->setRange(m_generator->minimum(ch, v), m_generator->maximum(ch, v));
    // the knob follows the device once what was sent came back and nobody turns it
    if (s.hasPending[at(v)] || knob->isEditing())
      continue;
    if (st.setState != FunctionGenerator::SetState::Pending && !isSending())
      s.turning[at(v)] = false;
    if (!s.turning[at(v)] && !std::isnan(st.get(v)))
      knob->setValue(st.get(v));
  }
}

void GenFrontPanel::showProblems()
{
  QStringList lines;
  for (const Strip &s : std::as_const(m_strips))
  {
    const FunctionGenerator::ChannelState st = m_generator->state(s.ch);
    if (st.setState == FunctionGenerator::SetState::Failed)
      lines << tr("%1: not set: %2").arg(m_generator->channel(s.ch).name, st.error);
  }
  m_display->setToolTip(plainText(lines.join('\n')));
}

void GenFrontPanel::turned(int ch, Value v, double value)
{
  const int k = indexOf(m_strips, ch);
  if (k < 0)
    return;
  Strip &s = m_strips[k];
  s.turning[at(v)] = true;
  s.pending[at(v)] = value;
  s.hasPending[at(v)] = true;
  m_display->markSet(k);
  showState(ch);
  sendSoon();
}

bool GenFrontPanel::sendPending()
{
  bool sent = false;
  for (Strip &s : m_strips)
    for (Value v : kAll)
      if (s.hasPending[at(v)] && m_generator)
      {
        s.hasPending[at(v)] = false;
        m_generator->requestValue(s.ch, v, s.pending[at(v)]);
        sent = true;
      }
  return sent;
}

void GenFrontPanel::releaseKnobs()
{
  for (Strip &s : m_strips)
    s.turning = {};
}
