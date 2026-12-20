// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/setpointnodedlg.h"

#include <cmath>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QVBoxLayout>

#include "core/calcexpr.h"

namespace
{
// a number as typed, also with an SI suffix ("1.5k"); none for anything
// else, and for nothing typed
std::optional<double> number(const QString &text)
{
  if (text.trimmed().isEmpty())
    return std::nullopt;
  const std::optional<CalcExpr> e = CalcExpr::parse(text);
  return e && e->variables().isEmpty() ? e->eval({}) : std::nullopt;
}

QString numberText(double v)
{
  return std::isfinite(v) ? QString::number(v) : QString();
}
}

SetpointNodeEditor::SetpointNodeEditor(QWidget *parent) :
  NodeEditor(parent)
{
  setObjectName("ui_setpointNodeEditor");
  auto *top = new QVBoxLayout(this);
  top->setContentsMargins(0, 0, 0, 0);
  auto *form = new QFormLayout;
  top->addLayout(form);

  m_name = new QLineEdit(this);
  m_name->setObjectName("ui_setpointName");
  form->addRow(tr("&Name:"), m_name);
  m_input = new SourceList(SourceList::Value, this);
  m_input->setObjectName("ui_setpointInput");
  m_input->setToolTip(tr("The value that becomes the setpoint, in the target's unit: a formula, a script node's output "
                         "or a meter's value"));
  form->addRow(tr("&Value:"), m_input);

  m_target = new QComboBox(this);
  m_target->setObjectName("ui_setpointTarget");
  m_target->setToolTip(tr("A power supply or function generator of My devices"));
  form->addRow(tr("&Device:"), m_target);
  m_channel = new QComboBox(this);
  m_channel->setObjectName("ui_setpointChannel");
  form->addRow(tr("C&hannel:"), m_channel);
  m_quantity = new QComboBox(this);
  m_quantity->setObjectName("ui_setpointQuantity");
  form->addRow(tr("&Sets:"), m_quantity);

  auto *limits = new QHBoxLayout;
  m_min = new QLineEdit(this);
  m_min->setObjectName("ui_setpointMin");
  m_max = new QLineEdit(this);
  m_max->setObjectName("ui_setpointMax");
  for (QLineEdit *e : { m_min, m_max })
  {
    e->setPlaceholderText(tr("the device's"));
    e->setMaximumWidth(120);
  }
  m_min->setToolTip(tr("Below it the node sets this value; empty: the device's minimum"));
  m_max->setToolTip(tr("Above it the node sets this value; empty: the device's maximum"));
  // the unit of what it sets, after each number
  auto unitLabel = [this]
  {
    auto *l = new QLabel(this);
    l->setObjectName("ui_setpointUnit");
    m_units << l;
    return l;
  };
  limits->addWidget(m_min);
  limits->addWidget(unitLabel());
  limits->addWidget(new QLabel(tr("to"), this));
  limits->addWidget(m_max);
  limits->addWidget(unitLabel());
  limits->addStretch(1);
  // a row of several fields: its label with the first of them as buddy
  auto *limitsLabel = new QLabel(tr("&Limits:"), this);
  limitsLabel->setBuddy(m_min);
  form->addRow(limitsLabel, limits);

  m_step = new QLineEdit(this);
  m_step->setObjectName("ui_setpointStep");
  m_step->setPlaceholderText(tr("any change"));
  m_step->setMaximumWidth(120);
  m_step->setToolTip(tr("A new setpoint goes to the device only when it differs by this much from the last one sent"));
  auto *stepRow = new QHBoxLayout;
  stepRow->addWidget(m_step);
  stepRow->addWidget(unitLabel());
  stepRow->addStretch(1);
  auto *stepLabel = new QLabel(tr("S&tep:"), this);
  stepLabel->setBuddy(m_step);
  form->addRow(stepLabel, stepRow);

  m_period = new QDoubleSpinBox(this);
  m_period->setObjectName("ui_setpointPeriod");
  m_period->setRange(0.1, 3600);
  m_period->setDecimals(1);
  m_period->setSuffix(" s");
  m_period->setMaximumWidth(120);
  m_period->setToolTip(tr("How often the node looks at its value and sets the device"));
  form->addRow(tr("&Every:"), m_period);
  m_maxAge = new QDoubleSpinBox(this);
  m_maxAge->setObjectName("ui_setpointMaxAge");
  m_maxAge->setRange(0.1, 3600);
  m_maxAge->setDecimals(1);
  m_maxAge->setSuffix(" s");
  m_maxAge->setMaximumWidth(120);
  m_maxAge->setToolTip(tr("A reading older than this counts as no input"));
  form->addRow(tr("&Gap after:"), m_maxAge);

  auto *gapRow = new QHBoxLayout;
  m_gap = new QComboBox(this);
  m_gap->setObjectName("ui_setpointGap");
  m_gap->addItem(tr("Hold the last value"));
  m_gap->addItem(tr("Set a fallback value"));
  m_gap->addItem(tr("Switch the output off"));
  m_fallback = new QLineEdit(this);
  m_fallback->setObjectName("ui_setpointFallback");
  m_fallback->setMaximumWidth(120);
  m_fallback->setPlaceholderText(tr("e.g. 0"));
  gapRow->addWidget(m_gap);
  gapRow->addWidget(m_fallback);
  gapRow->addWidget(unitLabel());
  gapRow->addStretch(1);
  auto *gapLabel = new QLabel(tr("Without &input:"), this);
  gapLabel->setBuddy(m_gap);
  form->addRow(gapLabel, gapRow);

  auto *ramp = new QLabel(tr("A ramp or a step to set: make a formula first (Add device, Calculate, Formula) "
                             "and choose its value here."),
                          this);
  ramp->setWordWrap(true);
  top->addWidget(ramp);
  auto *note = new QLabel(tr("While the node runs, the channel shows EXT and its knob is locked. "
                             "All outputs off stops the node until you press Continue on it; "
                             "it never switches an output on."),
                          this);
  note->setWordWrap(true);
  top->addWidget(note);
  m_status = new QLabel(this);
  m_status->setObjectName("ui_setpointStatus");
  m_status->setWordWrap(true);
  top->addWidget(m_status);
  top->addStretch(1);

  connect(m_input, &SourceList::valueChanged, this, &SetpointNodeEditor::validate);
  connect(m_name, &QLineEdit::textChanged, this, &SetpointNodeEditor::validate);
  connect(m_target, &QComboBox::currentIndexChanged, this, [this]
  {
    fillChannels();
    fillQuantities();
    validate();
  });
  connect(m_quantity, &QComboBox::currentIndexChanged, this, &SetpointNodeEditor::validate);
  connect(m_quantity, &QComboBox::activated, this, [this] { m_quantityChosen = true; });
  connect(m_quantity, &QComboBox::currentIndexChanged, this, [this]
  {
    const QString unit = SetpointNode::unitOf(m_quantity->currentData().toString());
    for (QLabel *l : std::as_const(m_units))
      l->setText(unit);
  });
  connect(m_gap, &QComboBox::currentIndexChanged, this, [this](int i)
  {
    m_fallback->setEnabled(i == int(SetpointNode::Gap::Fallback));
    validate();
  });
  for (QLineEdit *e : { m_min, m_max, m_step, m_fallback })
    connect(e, &QLineEdit::textChanged, this, &SetpointNodeEditor::validate);
}

void SetpointNodeEditor::setSources(const QList<SourceList::Source> &sources)
{
  m_input->setSources(sources);
}

void SetpointNodeEditor::setTargets(const QList<Target> &targets)
{
  m_targets = targets;
  const QSignalBlocker block(m_target);
  m_target->clear();
  for (const Target &t : targets)
    m_target->addItem(t.name, t.source);
  const int at = m_target->findData(m_storedTarget);
  m_target->setCurrentIndex(at >= 0 ? at : (targets.isEmpty() ? -1 : 0));
  fillChannels();
  fillQuantities();
  validate();
}

void SetpointNodeEditor::setLoopCheck(std::function<bool(const QList<ValueRef> &)> makesLoop)
{
  m_makesLoop = std::move(makesLoop);
  m_input->setBlocked([this](const QString &source)
  {
    return m_makesLoop && m_makesLoop({ ValueRef(0, source) })
             ? tr("It takes the values of this node, directly or through others: a loop.")
             : QString();
  });
  validate();
}

std::optional<SetpointNodeEditor::Target> SetpointNodeEditor::target() const
{
  const QString source = m_target->currentData().toString();
  for (const Target &t : m_targets)
    if (t.source == source)
      return t;
  return std::nullopt;
}

void SetpointNodeEditor::fillChannels()
{
  const int keep = m_channel->count() ? m_channel->currentIndex() : m_storedChannel;
  const QSignalBlocker block(m_channel);
  m_channel->clear();
  const std::optional<Target> t = target();
  QStringList names = t ? t->channels : QStringList();
  if (names.isEmpty())
    names = { "CH1", "CH2", "CH3", "CH4" };
  m_channel->addItems(names);
  m_channel->setCurrentIndex(qBound(0, keep, int(names.size()) - 1));
}

void SetpointNodeEditor::fillQuantities()
{
  QString keep = m_quantity->count() ? m_quantity->currentData().toString() : m_storedQuantity;
  const QSignalBlocker block(m_quantity);
  m_quantity->clear();
  const std::optional<Target> t = target();
  if (t && !t->quantity.isEmpty() && !m_quantityChosen)
    keep = t->quantity;
  if (t && t->load)
  {
    // the setpoint of each mode; it leaves the load's mode as it is
    m_quantity->addItem(tr("Current, CC (A)"), "current");
    m_quantity->addItem(tr("Voltage, CV (V)"), "voltage");
    m_quantity->addItem(tr("Resistance, CR (Ω)"), "resistance");
    m_quantity->addItem(tr("Power, CP (W)"), "power");
  }
  else if (t && t->generator)
  {
    m_quantity->addItem(tr("Frequency (Hz)"), "frequency");
    m_quantity->addItem(tr("Amplitude (Vpp)"), "amplitude");
    m_quantity->addItem(tr("Offset (V)"), "offset");
    m_quantity->addItem(tr("Duty cycle (%)"), "duty");
  }
  else
  {
    m_quantity->addItem(tr("Voltage (V)"), "voltage");
    m_quantity->addItem(tr("Current limit (A)"), "current");
  }
  const int at = m_quantity->findData(keep);
  m_quantity->setCurrentIndex(at >= 0 ? at : 0);
  const QString unit = SetpointNode::unitOf(m_quantity->currentData().toString());
  for (QLabel *l : std::as_const(m_units))
    l->setText(unit);
}

void SetpointNodeEditor::load(const QString &name, const SetpointNode &node)
{
  m_on = node.isOn();
  m_name->setText(name.isEmpty() ? tr("Setpoint") : name);
  if (!node.inputs().isEmpty())
  {
    const QSignalBlocker block(m_input);
    m_input->setValue(node.inputs().first());
  }
  m_storedTarget = node.target();
  m_storedChannel = node.channel();
  m_storedQuantity = node.quantity();
  m_quantityChosen = !m_storedTarget.isEmpty();
  {
    const QSignalBlocker block(m_target);
    const int at = m_target->findData(m_storedTarget);
    if (at >= 0)
      m_target->setCurrentIndex(at);
  }
  m_channel->clear();
  m_quantity->clear();
  fillChannels();
  fillQuantities();
  m_min->setText(numberText(node.minimum()));
  m_max->setText(numberText(node.maximum()));
  m_step->setText(node.step() > 0 ? QString::number(node.step()) : QString());
  m_period->setValue(node.periodMs() / 1000.0);
  m_maxAge->setValue(node.maxAgeMs() / 1000.0);
  m_gap->setCurrentIndex(int(node.gap()));
  m_fallback->setText(QString::number(node.fallback()));
  m_fallback->setEnabled(node.gap() == SetpointNode::Gap::Fallback);
  validate();
}

QString SetpointNodeEditor::name() const
{
  return m_name->text().simplified();
}

std::unique_ptr<SetpointNode> SetpointNodeEditor::node() const
{
  auto node = std::make_unique<SetpointNode>();
  node->setInputs({ m_input->value() });
  node->setOn(m_on);
  node->setTarget(m_target->currentData().toString(), m_channel->currentIndex(), m_quantity->currentData().toString());
  node->setLimits(number(m_min->text()).value_or(SetpointNode::kNoLimit),
                  number(m_max->text()).value_or(SetpointNode::kNoLimit));
  node->setStep(number(m_step->text()).value_or(0));
  node->setPeriodMs(int(std::lround(m_period->value() * 1000)));
  node->setMaxAgeMs(int(std::lround(m_maxAge->value() * 1000)));
  node->setGap(SetpointNode::Gap(m_gap->currentIndex()));
  node->setFallback(number(m_fallback->text()).value_or(0));
  return node;
}

std::unique_ptr<LogicNode> SetpointNodeEditor::logicNode() const
{
  return node();
}

std::pair<QString, QString> SetpointNodeEditor::limitTexts() const
{
  // "8 V" kept on one line (N4); empty: the device's own
  const QString unit = SetpointNode::unitOf(m_quantity->currentData().toString());
  auto text = [&unit](const QLineEdit *e, const QString &none)
  { return e->text().trimmed().isEmpty() ? none : e->text().trimmed() + QChar(0x00A0) + unit; };
  return { text(m_min, tr("the device's minimum")), text(m_max, tr("the device's maximum")) };
}

QString SetpointNodeEditor::sets() const
{
  if (!target())
    return QString();
  const auto [min, max] = limitTexts();
  return tr("%1 %2 of %3, from %4 to %5")
    .arg(m_channel->currentText(), m_quantity->currentText(), m_target->currentText(), min, max);
}

QString SetpointNodeEditor::summary() const
{
  const auto [min, max] = limitTexts();
  return tr("%1 sets %2 %3 of %4, from %5 to %6.")
    .arg(name(), m_channel->currentText(), m_quantity->currentText(), m_target->currentText(), min, max);
}

void SetpointNodeEditor::validate()
{
  QStringList problems;
  if (name().isEmpty())
    problems << tr("The name is missing.");
  if (m_input->value().source.isEmpty())
    problems << tr("Choose the value that sets.");
  if (m_targets.isEmpty())
    problems << tr("There is no power supply, function generator or electronic load in My devices.");
  else if (!target())
    problems << tr("Choose the device it sets.");
  if (m_makesLoop && !m_input->value().source.isEmpty() && m_makesLoop({ m_input->value() }))
    problems << tr("The value takes the values of this node, directly or through others: a loop.");
  for (QLineEdit *e : { m_min, m_max, m_step })
    if (!e->text().trimmed().isEmpty() && !number(e->text()))
      problems << tr("%1 is no number.").arg(e->text().trimmed());
  const std::optional<double> lo = number(m_min->text()), hi = number(m_max->text());
  if (lo && hi && *lo > *hi)
    problems << tr("The lower limit is above the upper one.");
  if (m_gap->currentIndex() == int(SetpointNode::Gap::Fallback) && !number(m_fallback->text()))
    problems << tr("The fallback value is no number.");
  QStringList shown = problems;
  // a note only: measured on the channel it sets, a control loop through the device
  if (!m_input->value().source.isEmpty() && m_input->value().source == m_target->currentData().toString())
    shown << tr("Note: the value comes from the device it sets - a control loop through the device.");
  m_status->setText(shown.join("<br>"));
  setValid(problems.isEmpty());
}

bool SetpointNodeEditor::confirmAccept(QWidget *parent)
{
  const std::optional<Target> t = target();
  if (!t || t->simulated)
    return true;
  return QMessageBox::question(parent, tr("Setpoint node"),
                               summary() + "\n\n" + tr("It sets a real device while it runs. Go on?"),
                               QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel)
         == QMessageBox::Yes;
}
