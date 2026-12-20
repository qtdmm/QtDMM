// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SetpointNodeEditor: a supply offers voltage and current, a generator
// frequency to duty; a stored node there and back; what is missing or
// wrong keeps OK off; a simulated target is set without a question; the
// summary of Add device shows what it sets.

#include <QtWidgets>

#include "device/devicetype.h"
#include "ui/devicesummary.h"
#include "ui/dialogs/setpointnodedlg.h"
#include "ui/sourcelist.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);

  const QList<SourceList::Source> sources { { "device:f", "Ramp", { "Value" }, { "V" } } };
  const QList<SetpointNodeEditor::Target> targets {
    { "device:psu", "Bench supply", false, false, { "CH1", "CH2" } },
    { "device:gen", "Sim generator", true, true, {} },
    { "device:load", "Sim load", false, true, { "CH1" }, true },
  };

  SetpointNodeEditor editor;
  editor.setSources(sources);
  editor.load(QString(), SetpointNode());
  editor.setTargets(targets);
  auto *target = editor.findChild<QComboBox *>("ui_setpointTarget");
  auto *channel = editor.findChild<QComboBox *>("ui_setpointChannel");
  auto *quantity = editor.findChild<QComboBox *>("ui_setpointQuantity");
  auto *min = editor.findChild<QLineEdit *>("ui_setpointMin");
  auto *max = editor.findChild<QLineEdit *>("ui_setpointMax");
  auto *gap = editor.findChild<QComboBox *>("ui_setpointGap");
  auto *fallback = editor.findChild<QLineEdit *>("ui_setpointFallback");
  check(target && channel && quantity && min && max && gap && fallback, "its widgets");
  check(editor.name() == "Setpoint" && !editor.valid(), "a new one: named, not valid without a value");

  // the supply: two channels, voltage and current
  check(target->currentData().toString() == "device:psu" && channel->count() == 2 && quantity->count() == 2
            && quantity->currentData().toString() == "voltage",
        "a supply: CH1/CH2, voltage and current");
  // the generator: not open, CH1..CH4, four quantities
  target->setCurrentIndex(1);
  check(channel->count() == 4 && quantity->count() == 4 && quantity->currentData().toString() == "frequency",
        "a generator: frequency, amplitude, offset, duty");
  // the load: the setpoint of each mode
  target->setCurrentIndex(2);
  check(channel->count() == 1 && quantity->count() == 4 && quantity->currentData().toString() == "current"
            && quantity->itemData(2).toString() == "resistance",
        "a load: current, voltage, resistance, power");
  target->setCurrentIndex(0);
  {
    // a load in CR: its setpoint offered first, what was picked or stored stays (P1)
    QList<SetpointNodeEditor::Target> inCr = targets;
    inCr[2].quantity = "resistance";
    SetpointNodeEditor e;
    e.setSources(sources);
    e.load(QString(), SetpointNode());
    e.setTargets({ inCr[2], inCr[0] });
    auto *what = e.findChild<QComboBox *>("ui_setpointQuantity");
    auto *where = e.findChild<QComboBox *>("ui_setpointTarget");
    check(what->currentData().toString() == "resistance", "a load in CR: the resistance first");
    where->setCurrentIndex(1);
    where->setCurrentIndex(0);
    check(what->currentData().toString() == "resistance", "and again after another device");
    what->setCurrentIndex(3);
    Q_EMIT what->activated(3);
    e.setTargets({ inCr[2] });
    check(what->currentData().toString() == "power", "picked: stays");
    SetpointNode n;
    n.setTarget("device:load", 0, "voltage");
    e.load("CV", n);
    check(what->currentData().toString() == "voltage", "stored: stays");
  }

  // a stored node there and back
  SetpointNode stored;
  stored.setInputs({ ValueRef(0, "device:f") });
  stored.setTarget("device:psu", 1, "current");
  stored.setLimits(0.1, 2);
  stored.setStep(0.05);
  stored.setPeriodMs(1000);
  stored.setGap(SetpointNode::Gap::Fallback);
  stored.setFallback(0.2);
  SetpointNodeEditor again;
  again.setSources(sources);
  again.load("Charger", stored);
  again.setTargets(targets);
  std::unique_ptr<SetpointNode> back = again.node();
  check(again.valid() && back->target() == "device:psu" && back->channel() == 1 && back->quantity() == "current"
            && back->minimum() == 0.1 && back->maximum() == 2 && back->step() == 0.05 && back->periodMs() == 1000
            && back->gap() == SetpointNode::Gap::Fallback && back->fallback() == 0.2 && again.name() == "Charger",
        "a stored node there and back");
  check(again.summary().contains("Bench supply") && again.summary().contains("CH2"), "the summary: " + again.summary());
  check(again.sets().contains("Bench supply") && again.sets().contains("CH2") && !again.sets().contains("Charger"),
        "what it sets, without its own name: " + again.sets());
  check(again.sets().contains(QString("2") + QChar(0x00A0) + "A") && !again.sets().contains("2 A"),
        "number and unit kept together (N4): " + again.sets());
  {
    DeviceSummary summary;
    summary.showNode(again.name(), again.model(), again.sets());
    const QString info = summary.findChild<QLabel *>("ui_deviceInfo")->text();
    check(info.contains("<b>Sets</b>") && info.contains("CH2") && info.contains("QtDMM Setpoint"),
          "the summary of Add device: a row Sets");
    summary.showNode("Formula", "QtDMM Formula");
    check(!summary.findChild<QLabel *>("ui_deviceInfo")->text().contains("<b>Sets</b>"), "a formula: no row Sets");
  }
  check(DeviceType::ofNodeModel("QtDMM Power supply") == DeviceType::PowerSupply
            && DeviceType::ofNodeModel("QtDMM Function generator") == DeviceType::FunctionGenerator
            && DeviceType::ofNodeModel("QtDMM Setpoint") == DeviceType::Virtual,
        "a simulated supply or generator by its kind, other nodes virtual");
  if (const QString shots = qEnvironmentVariable("QTDMM_SHOT_DIR"); !shots.isEmpty())
  {
    again.resize(640, 520);
    again.show();
    QApplication::processEvents();
    again.grab().save(shots + "/setpoint_node.png");
  }

  // the units follow what it sets (U5)
  {
    const QList<QLabel *> units = again.findChildren<QLabel *>("ui_setpointUnit");
    check(units.size() == 4 && units.first()->text() == "A", "units after limits, step, fallback: A for the current");
    again.findChild<QComboBox *>("ui_setpointQuantity")->setCurrentIndex(0);
    check(units.first()->text() == "V", "voltage chosen: V");
  }
  // the value from the device it sets: a note, still valid (U3)
  {
    SetpointNodeEditor loop;
    const QList<SourceList::Source> withPsu { { "device:psu", "Bench supply", { "Voltage" }, { "V" } } };
    loop.setSources(withPsu);
    SetpointNode n;
    n.setInputs({ ValueRef(0, "device:psu") });
    n.setTarget("device:psu", 0, "voltage");
    loop.load("Loop", n);
    loop.setTargets(targets);
    check(loop.valid() && loop.findChild<QLabel *>("ui_setpointStatus")->text().contains("loop"),
          "its own device as the value: a note, valid");
  }

  // wrong: OK off
  auto *againMin = again.findChild<QLineEdit *>("ui_setpointMin");
  againMin->setText("5");
  check(!again.valid(), "the lower limit above the upper: not valid");
  againMin->setText("abc");
  check(!again.valid(), "a limit that is no number: not valid");
  againMin->clear();
  check(again.valid() && std::isnan(again.node()->minimum()), "no lower limit: the device's");

  // a simulated target: no question
  {
    SetpointNodeEditor sim;
    sim.setSources(sources);
    SetpointNode n;
    n.setInputs({ ValueRef(0, "device:f") });
    n.setTarget("device:gen", 0, "amplitude");
    sim.load("Sweep", n);
    sim.setTargets(targets);
    check(sim.valid() && sim.confirmAccept(nullptr), "a simulated generator: taken without a question");
  }

  // no supply or generator at all
  {
    SetpointNodeEditor none;
    none.setSources(sources);
    none.load(QString(), SetpointNode());
    none.setTargets({});
    check(!none.valid(), "no target in My devices: not valid");
  }
  return failed ? 1 : 0;
}
