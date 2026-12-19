// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/scriptnodedlg.h"

#include <cmath>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include "ui/plaintext.h"

ScriptNodeEditor::ScriptNodeEditor(QWidget *parent) :
  NodeEditor(parent)
{
  setObjectName("ui_scriptNodeEditor");
  auto *top = new QVBoxLayout(this);
  top->setContentsMargins(0, 0, 0, 0);
  auto *form = new QFormLayout;
  top->addLayout(form);
  m_name = new QLineEdit(this);
  m_name->setObjectName("ui_scriptNodeName");
  m_name->setPlaceholderText(tr("e.g. Heater on"));
  form->addRow(tr("&Name:"), m_name);

  // the inputs, as a formula's
  auto *inputBox = new QGroupBox(tr("Inputs"), this);
  auto *inputLayout = new QVBoxLayout(inputBox);
  auto *inputHint = new QLabel(tr("The script gets all values of the ticked devices; the leading input "
                                  "decides when it computes."), inputBox);
  inputHint->setToolTip(tr("In Python: v.v1 is the first input's main value, v.v1_2 its second value ..."));
  inputHint->setWordWrap(true);
  inputLayout->addWidget(inputHint);
  m_sources = new SourceList(SourceList::Devices, inputBox);
  m_sources->setObjectName("ui_scriptNodeSources");
  inputLayout->addWidget(m_sources);
  top->addWidget(inputBox, 1);
  connect(m_sources, &SourceList::inputsChanged, this, &ScriptNodeEditor::validate);

  // the script: chosen, new from a template, opened in the editor
  auto *scriptBox = new QGroupBox(tr("Script"), this);
  auto *scriptForm = new QFormLayout(scriptBox);
  auto *scriptRow = new QHBoxLayout;
  m_script = new QComboBox(scriptBox);
  m_script->setObjectName("ui_scriptNodeScript");
  m_script->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_script->setMinimumContentsLength(20);
  scriptRow->addWidget(m_script, 1);
  m_new = new QPushButton(tr("Ne&w..."), scriptBox);
  m_new->setObjectName("ui_scriptNodeNew");
  m_new->setToolTip(tr("A new script of blocks or from a Python template, opened in the script editor"));
  scriptRow->addWidget(m_new);
  m_edit = new QPushButton(tr("&Edit"), scriptBox);
  m_edit->setObjectName("ui_scriptNodeEdit");
  m_edit->setToolTip(tr("Opens the script in the script editor"));
  scriptRow->addWidget(m_edit);
  auto *scriptLabel = new QLabel(tr("&Script:"), scriptBox);
  scriptLabel->setBuddy(m_script);
  scriptForm->addRow(scriptLabel, scriptRow);
  m_scriptHint = new QLabel(tr("Scripts of blocks are listed once they have the start block Logic node."), scriptBox);
  m_scriptHint->setObjectName("ui_scriptNodeScriptHint");
  m_scriptHint->setWordWrap(true);
  m_scriptHint->setEnabled(false);   // greyed: a hint
  scriptForm->addRow(QString(), m_scriptHint);
  m_outputsShown = new QLabel(scriptBox);
  m_outputsShown->setObjectName("ui_scriptNodeOutputs");
  m_outputsShown->setWordWrap(true);
  m_outputsShown->setToolTip(tr("The values the script names: in Python node.run(outputs=...), in blocks the outputs of Logic node"));
  scriptForm->addRow(tr("Values:"), m_outputsShown);
  m_trusted = new QCheckBox(tr("I know where this script comes from: &run it"), scriptBox);
  m_trusted->setObjectName("ui_scriptNodeTrusted");
  m_trusted->setToolTip(tr("It came with the project. It runs as a program with your rights."));
  scriptForm->addRow(m_trusted);
  m_outputs = new QCheckBox(tr("It may set power supplies and function generators and switch their o&utputs"), scriptBox);
  m_outputs->setObjectName("ui_scriptNodeMayUseOutputs");
  scriptForm->addRow(m_outputs);
  top->addWidget(scriptBox);
  connect(m_script, &QComboBox::currentIndexChanged, this, [this]
  {
    if (!m_updating)
    {
      updateTrust();
      validate();
    }
  });
  connect(m_new, &QPushButton::clicked, this, [this]
  {
    if (!m_host.create)
      return;
    // the node's name when given: not the preset of a new one (R3-3)
    const QString path = m_host.create(this, m_name->isModified() || m_existing ? name() : QString());
    if (path.isEmpty())
      return;
    refillScripts(path);
    editScript(path);
  });
  connect(m_edit, &QPushButton::clicked, this, [this] { editScript(m_script->currentData().toString()); });
  connect(m_trusted, &QCheckBox::toggled, this, [this](bool on)
  {
    const QString path = m_script->currentData().toString();
    if (on && !m_updating && m_host.trust && !path.isEmpty())
      m_host.trust(path);
    updateTrust();
    validate();
  });
  connect(m_outputs, &QCheckBox::toggled, this, [this](bool on)
  {
    const QString path = m_script->currentData().toString();
    if (!m_updating && m_host.setMayUseOutputs && !path.isEmpty())
      m_host.setMayUseOutputs(path, on);
  });

  // timing
  auto *timing = new QFormLayout;
  top->addLayout(timing);
  m_timeout = new QDoubleSpinBox(this);
  m_timeout->setObjectName("ui_scriptNodeTimeout");
  m_timeout->setRange(0.01, 60);
  m_timeout->setDecimals(2);
  m_timeout->setSuffix(" s");
  m_timeout->setValue(ScriptNode::kDefaultTimeoutMs / 1000.0);
  m_timeout->setToolTip(tr("No answer from the script within this time: a gap"));
  timing->addRow(tr("&Time limit of one computation:"), m_timeout);
  // when it computes: with the leading input, or on a clock (also without inputs)
  auto *when = new QVBoxLayout;
  m_eachReading = new QRadioButton(tr("at each &reading of the leading input"), this);
  m_eachReading->setObjectName("ui_scriptNodeEachReading");
  m_eachReading->setChecked(true);
  when->addWidget(m_eachReading);
  auto *clockRow = new QHBoxLayout;
  m_onClock = new QRadioButton(tr("e&very"), this);
  m_onClock->setObjectName("ui_scriptNodeOnClock");
  m_onClock->setToolTip(tr("A clock instead of the leading input: the script also computes without inputs, as a generator"));
  clockRow->addWidget(m_onClock);
  m_period = new QDoubleSpinBox(this);
  m_period->setObjectName("ui_scriptNodePeriod");
  m_period->setRange(0.1, 3600);
  m_period->setDecimals(1);
  m_period->setSuffix(" s");
  m_period->setValue(1);
  m_period->setEnabled(false);
  clockRow->addWidget(m_period);
  clockRow->addStretch(1);
  when->addLayout(clockRow);
  timing->addRow(tr("Computes:"), when);
  connect(m_onClock, &QRadioButton::toggled, this, [this](bool on)
  {
    m_period->setEnabled(on);
    validate();
  });
  m_maxAge = new QDoubleSpinBox(this);
  m_maxAge->setObjectName("ui_scriptNodeMaxAge");
  m_maxAge->setRange(0.1, 3600);
  m_maxAge->setDecimals(1);
  m_maxAge->setSuffix(" s");
  m_maxAge->setValue(3);
  m_maxAge->setToolTip(tr("An input whose last reading is older than this has no value: None in the script"));
  timing->addRow(tr("Maximum a&ge of an input:"), m_maxAge);

  m_status = new QLabel(this);
  m_status->setObjectName("ui_scriptNodeStatus");
  m_status->setWordWrap(true);
  top->addWidget(m_status);
  connect(m_name, &QLineEdit::textChanged, this, &ScriptNodeEditor::validate);
}

void ScriptNodeEditor::setHost(Host host)
{
  m_host = std::move(host);
  refillScripts(script());
}

void ScriptNodeEditor::setChoices(const QList<SourceList::Source> &choices)
{
  m_sources->setSources(choices);
}

void ScriptNodeEditor::setLoopCheck(std::function<bool(const QList<ValueRef> &)> makesLoop)
{
  m_makesLoop = std::move(makesLoop);
  m_sources->setBlocked([this](const QString &source)
  {
    return m_makesLoop && m_makesLoop({ ValueRef(0, source) })
             ? tr("It takes the values of this script node, directly or through others: a loop.")
             : QString();
  });
  validate();
}

void ScriptNodeEditor::refillScripts(const QString &select)
{
  m_updating = true;
  m_script->clear();
  const QList<Script> scripts = m_host.scripts ? m_host.scripts() : QList<Script>();
  m_script->addItem(scripts.isEmpty() ? tr("(no script yet: New...)") : tr("(choose a script)"), QString());
  bool found = select.isEmpty();
  for (const Script &s : scripts)
  {
    m_script->addItem(s.name, s.path);
    if (s.path == select)
      found = true;
  }
  // one stored that is not among them (moved, another project): kept, said so
  if (!found)
    m_script->addItem(QFileInfo(select).fileName(), select);
  m_script->setCurrentIndex(qMax(0, m_script->findData(select)));
  m_updating = false;
  updateTrust();
  validate();
}

QString ScriptNodeEditor::script() const
{
  return m_script->currentData().toString();
}

void ScriptNodeEditor::updateTrust()
{
  const QString path = script();
  const bool known = scriptThere(path);
  const bool trusted = !known || !m_host.isTrusted || m_host.isTrusted(path);
  m_updating = true;
  m_needsTrust = known && !trusted;
  m_changedOutside = m_needsTrust && m_host.wasTrusted && m_host.wasTrusted(path);
  m_trusted->setVisible(m_needsTrust);
  m_trusted->setChecked(false);
  m_outputs->setEnabled(known && trusted);
  m_outputs->setChecked(known && m_host.mayUseOutputs && m_host.mayUseOutputs(path));
  m_updating = false;
  m_edit->setEnabled(known);
}

bool ScriptNodeEditor::scriptThere(const QString &path)
{
  // blocks whose x.py is not written yet: written before the node starts
  return !path.isEmpty()
         && (QFileInfo::exists(path) || (path.endsWith(QLatin1String(".py"))
                                         && QFileInfo::exists(path.chopped(3) + QStringLiteral(".blocks.json"))));
}

void ScriptNodeEditor::editScript(const QString &path)
{
  if (!m_host.edit || path.isEmpty() || m_host.edit(path))
    return;
  m_scriptHint->setText(tr("The script editor opens when you close this dialog."));
  m_scriptHint->setEnabled(true);
}

void ScriptNodeEditor::load(const QString &name, const ScriptNode &node)
{
  m_name->setText(name);
  m_existing = !node.scriptPath().isEmpty();
  m_on = node.isOn();
  m_announced = node.outputs();
  QStringList in;
  for (const ValueRef &ref : node.inputs())
    in << ref.source;
  m_sources->setInputs(in, node.leadingInput());
  m_timeout->setValue(node.timeoutMs() / 1000.0);
  if (node.periodMs() > 0)
    m_period->setValue(node.periodMs() / 1000.0);
  (node.periodMs() > 0 ? m_onClock : m_eachReading)->setChecked(true);
  m_maxAge->setValue(node.maxAgeMs() / 1000.0);
  refillScripts(node.scriptPath());
  QStringList outs;
  for (int i = 0; i < m_announced.size(); ++i)
    outs << (m_announced[i].unit.isEmpty() ? m_announced[i].name : QString("%1 [%2]").arg(m_announced[i].name, m_announced[i].unit));
  m_outputsShown->setText(outs.isEmpty() ? tr("appear once the script ran")
                                         : outs.join(", "));
  if (name.isEmpty())
    m_name->setFocus();
  validate();
}

QString ScriptNodeEditor::name() const
{
  return m_name->text().simplified();
}

QList<ValueRef> ScriptNodeEditor::inputs() const
{
  QList<ValueRef> out;
  for (const QString &source : m_sources->inputs())
    out << ValueRef(0, source);
  return out;
}

std::unique_ptr<ScriptNode> ScriptNodeEditor::node() const
{
  auto node = std::make_unique<ScriptNode>();
  node->setInputs(inputs());
  node->setLeadingInput(m_sources->leading());
  node->setScript(ScriptNode::storedPath(script()));
  node->setTimeoutMs(int(std::lround(m_timeout->value() * 1000)));
  node->setPeriodMs(m_onClock->isChecked() ? int(std::lround(m_period->value() * 1000)) : 0);
  node->setMaxAgeMs(int(std::lround(m_maxAge->value() * 1000)));
  node->setOutputs(m_announced);
  node->setOn(m_on);
  return node;
}

std::unique_ptr<LogicNode> ScriptNodeEditor::logicNode() const
{
  return node();
}

void ScriptNodeEditor::validate()
{
  QString why;
  const QString path = script();
  if (name().isEmpty())
    why = tr("Give it a name.");
  else if (path.isEmpty())
    why = tr("Choose a script, or make a new one.");
  else if (!scriptThere(path))
    why = tr("The script %1 is not there.").arg(QDir::toNativeSeparators(path));
  else if (m_needsTrust)
    why = m_changedOutside ? tr("The script was changed outside QtDMM: run it only if you know who changed it.")
                           : tr("The script came with the project: run it only if you know where it comes from.");
  else if (m_sources->inputs().isEmpty() && !m_onClock->isChecked())
    why = tr("Tick an input, or let it compute on a clock.");
  else if (m_makesLoop && m_makesLoop(inputs()))
    why = tr("These inputs take this script node's values: a loop.");
  m_status->setText(plainText(why));
  m_status->setVisible(!why.isEmpty());
  setValid(why.isEmpty());
}

ScriptNodeDlg::ScriptNodeDlg(QWidget *parent) :
  NodeDlg(new ScriptNodeEditor, tr("Logic node"), parent)
{
  setObjectName("ui_scriptNodeDlg");
  resize(640, 620);
}

ScriptNodeEditor *ScriptNodeDlg::scriptEditor() const
{
  return static_cast<ScriptNodeEditor *>(editor());
}
