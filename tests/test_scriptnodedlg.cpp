// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The settings of a script node (ScriptNodeEditor): what keeps OK off and
// why, the scripts offered, a new one from the template, a project's script
// to trust first, the output permission, the node as set and loaded back.

#include <QtWidgets>

#include "logic/scriptnode.h"
#include "service/scriptrunner.h"
#include "ui/dialogs/scriptnodedlg.h"
#include "ui/scriptconsole.h"
#include "ui/sourcelist.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
  QApplication app(argc, argv);
  QTemporaryDir dir;
  const auto write = [&](const QString &name)
  {
    QFile f(QDir(dir.path()).filePath(name));
    if (f.open(QIODevice::WriteOnly))
      f.write(ScriptNode::templateScript().toUtf8());
    return f.fileName();
  };
  const QString mine = write("mine.py");
  const QString theirs = write("theirs.py");
  QStringList trusted { mine };
  QMap<QString, bool> outputs;
  QStringList edited;
  QString created;

  ScriptNodeEditor::Host host;
  host.scripts = [&] { return QList<ScriptNodeEditor::Script> { { "mine", mine }, { "theirs (project)", theirs } }; };
  QString suggested = QStringLiteral("-");
  host.create = [&](QWidget *, const QString &nodeName) { suggested = nodeName; created = write("new.py"); trusted << created; return created; };
  bool editNow = true;   // false: as under a modal dialog, the editor opens later
  host.edit = [&](const QString &path) { edited << path; return editNow; };
  host.isTrusted = [&](const QString &path) { return trusted.contains(path); };
  host.trust = [&](const QString &path) { trusted << path; };
  host.mayUseOutputs = [&](const QString &path) { return outputs.value(path); };
  host.setMayUseOutputs = [&](const QString &path, bool on) { outputs[path] = on; };

  ScriptNodeEditor editor;
  editor.setChoices({ SourceList::Source { "device:t", "Thermometer", { "Temperature" }, { "C" } } });
  editor.setHost(host);
  editor.load("Heater", ScriptNode());
  auto *status = editor.findChild<QLabel *>("ui_scriptNodeStatus");
  auto *combo = editor.findChild<QComboBox *>("ui_scriptNodeScript");
  auto *trust = editor.findChild<QCheckBox *>("ui_scriptNodeTrusted");
  auto *mayOutputs = editor.findChild<QCheckBox *>("ui_scriptNodeMayUseOutputs");
  auto *sources = editor.findChild<SourceList *>("ui_scriptNodeSources");
  check(combo && trust && mayOutputs && sources && status, "its widgets");
  if (!combo || !trust || !mayOutputs || !sources || !status)
    return 1;
  check(!editor.valid() && status->text().contains("script"), "no script: OK off, says so: " + status->text());
  check(combo->count() == 3, "the scripts offered, after (choose a script)");

  combo->setCurrentIndex(combo->findData(mine));
  check(!editor.valid() && status->text().contains("input"), "a script, no input: OK off: " + status->text());
  sources->setTicked("device:t", true);
  check(editor.valid(), "a script and an input: OK on: " + status->text());
  auto *period = editor.findChild<QDoubleSpinBox *>("ui_scriptNodePeriod");
  auto *onClock = editor.findChild<QRadioButton *>("ui_scriptNodeOnClock");
  auto *eachReading = editor.findChild<QRadioButton *>("ui_scriptNodeEachReading");
  if (!period || !onClock || !eachReading)
    return 1;
  check(!period->isEnabled(), "at each reading: no period to set");
  onClock->setChecked(true);
  period->setValue(2);
  sources->setTicked("device:t", false);
  check(editor.valid() && period->isEnabled() && editor.node()->periodMs() == 2000, "no input but a clock: OK on");
  sources->setTicked("device:t", true);
  eachReading->setChecked(true);
  check(editor.node()->periodMs() == 0, "at each reading again: no clock");

  // a project's script: trusted first, then its outputs may be allowed
  combo->setCurrentIndex(combo->findData(theirs));
  check(!editor.valid() && !trust->isHidden() && !mayOutputs->isEnabled(), "a project's script: to trust first");
  trust->setChecked(true);
  check(trusted.contains(theirs) && editor.valid() && trust->isHidden() && mayOutputs->isEnabled(),
        "trusted: OK on, the output permission may be given");
  mayOutputs->setChecked(true);
  check(outputs.value(theirs), "the output permission set for the script");

  // edit, new from the template
  editor.findChild<QPushButton *>("ui_scriptNodeEdit")->click();
  check(edited.first() == theirs, "Edit opens the script");
  auto *hint = editor.findChild<QLabel *>("ui_scriptNodeScriptHint");
  editNow = false;
  editor.findChild<QPushButton *>("ui_scriptNodeEdit")->click();
  check(hint && hint->text().contains("close"), "under a modal dialog: says the editor opens when it is closed");
  editNow = true;
  editor.findChild<QPushButton *>("ui_scriptNodeNew")->click();
  check(!created.isEmpty() && editor.script() == created && edited.last() == created, "New: made, chosen, opened");
  check(suggested.isEmpty(), "New: the preset name of a new node not taken for the file (R3-3): " + suggested);

  // the node as set, loaded back
  editor.findChild<QDoubleSpinBox *>("ui_scriptNodeTimeout")->setValue(0.5);
  std::unique_ptr<ScriptNode> node = editor.node();
  check(node->script() == created && node->timeoutMs() == 500 && node->inputs().size() == 1
          && node->inputs()[0].source == "device:t" && node->periodMs() == 0,
        "the node as set: " + node->script());
  node->setOutputs({ { "on", "" } });
  ScriptNodeEditor again;
  again.setHost(host);
  again.load("Heater", *node);
  check(again.script() == created && again.findChild<QLabel *>("ui_scriptNodeOutputs")->text() == "on",
        "loaded back: the script and the values the script named");

  // the template is a working node script (compiles; the protocol is tested in test_node.py)
  check(ScriptNode::templateScript().contains("@node.step") && ScriptNode::templateScript().contains("node.run("),
        "the template: a step and run");

  // a user's copy of a template: no copyright header, a docstring
  check(!ScriptNode::templateScript().contains("SPDX") && ScriptNode::templateScript().startsWith("\"\"\""),
        "the template: no copyright header");
  check(ScriptNode::blocksTemplate().contains("\"qtdmm_node\""), "the blocks template: the start block");

  // a script of blocks whose x.py is not written yet: there, it can be chosen
  {
    const QString blocksPy = QDir(dir.path()).filePath("b.py");
    QFile b(QDir(dir.path()).filePath("b.blocks.json"));
    check(b.open(QIODevice::WriteOnly), "the blocks file can be written");
    b.write(ScriptNode::blocksTemplate().toUtf8());
    b.close();
    host.scripts = [&] { return QList<ScriptNodeEditor::Script> { { "b (blocks)", blocksPy } }; };
    trusted << blocksPy;
    ScriptNodeEditor blocksEditor;
    blocksEditor.setChoices({ SourceList::Source { "device:t", "Thermometer", { "Temperature" }, { "C" } } });
    blocksEditor.setHost(host);
    blocksEditor.load("Count", ScriptNode());
    blocksEditor.findChild<QComboBox *>("ui_scriptNodeScript")->setCurrentIndex(1);
    blocksEditor.findChild<SourceList *>("ui_scriptNodeSources")->setTicked("device:t", true);
    check(blocksEditor.valid(), "blocks without x.py yet: OK on");
    host.scripts = [] { return QList<ScriptNodeEditor::Script>(); };
    blocksEditor.setHost(host);
    check(blocksEditor.findChild<QComboBox *>("ui_scriptNodeScript")->itemText(0).contains("New"),
          "no scripts: says to make a new one");
  }

  // the templates offered: each one a file in examples/nodes (they are
  // tested in test_node_templates.py), the thermostat first
  const QList<ScriptNode::Template> templates = ScriptNode::templates();
  check(templates.size() == 5 && templates.first().file == "thermostat.py", "five templates, the thermostat first");
  if (argc > 1)
  {
    const QDir nodes(QString::fromLocal8Bit(argv[1]));
    QStringList names;
    for (const ScriptNode::Template &t : templates)
    {
      check(nodes.exists(t.file) && !t.title.isEmpty(), "a template's file: " + t.file);
      names << t.name;
    }
    check(QSet<QString>(names.begin(), names.end()).size() == names.size(), "the templates' names differ");
    check(nodes.entryList({ "*.py" }).size() == templates.size(), "each file in examples/nodes offered");
  }

  // the console: a node's restart replaces its tab; a script from the menu
  // gets one of its own
  {
    ScriptConsole console;
    auto *r1 = new ScriptRunner(&console);
    auto *r2 = new ScriptRunner(&console);
    auto *r3 = new ScriptRunner(&console);
    console.addRun(r1, "heater", false);
    console.addRun(r2, "heater", false);
    check(console.runCount() == 1 && !console.isVisible(), "a node restarted: still one tab, the console not shown");
    console.addRun(r3, "heater");
    check(console.runCount() == 2, "the same name from the menu: a tab of its own");
  }
  return failed ? 1 : 0;
}
