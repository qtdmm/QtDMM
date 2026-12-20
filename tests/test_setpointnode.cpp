// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SetpointNode against the simulated supply and generator: the value set,
// EXT held and let go, the knob (an ordinary request) refused meanwhile,
// clamping, the step, what a gap does, all off stops it until it is
// switched off and on, a second node on the same channel, stored and read.

#include <QApplication>

#include <cmath>

#include "core/functiongenerator.h"
#include "core/powersupply.h"
#include "logic/setpointnode.h"
#include "core/electronicload.h"
#include "logic/simgennode.h"
#include "logic/simloadnode.h"
#include "logic/simpsunode.h"
#include "testutil.h"

namespace
{
/// The node computed with @p input (none: no reading); its output.
double run(SetpointNode &node, std::optional<double> input)
{
  LogicNode::Context ctx;
  if (input)
  {
    Reading r;
    r.value = *input;
    ctx.inputs << r;
  }
  else
    ctx.inputs << std::nullopt;
  const LogicNode::Values v = node.isOn() ? node.evaluate(ctx) : node.bypass(ctx);
  return v.isEmpty() || !v.first() ? std::nan("") : *v.first();
}

double voltage(PowerSupply *psu)
{
  return psu->state(0).at(PowerSupply::Value::Voltage).value;
}
}

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);

  SimPsuNode sim;
  PowerSupply *psu = sim.powerSupply();
  auto finder = [psu](const QString &source) -> OutputDevice * { return source == "device:psu" ? psu : nullptr; };

  // made by its type, on its clock
  {
    std::unique_ptr<LogicNode> made = LogicNode::create(SetpointNode::kType);
    check(made && made->periodMs() == SetpointNode::kDefaultPeriodMs, "made by its type, with its clock");
  }

  // sets the voltage, holds EXT; the knob is refused meanwhile
  {
    SetpointNode node;
    node.setOwnerName("Ramp");
    node.setFinder(finder);
    node.setTarget("device:psu", 0, "voltage");
    const double out = run(node, 5.0);
    check(voltage(psu) == 5.0 && out == 5.0, "sets 5 V and gives it back: " + QString::number(out));
    check(psu->state(0).external && psu->externalOwner(0) == &node && psu->externalName(0) == "Ramp",
          "EXT held by the node, by its name (U8)");
    {
      // its name set after the claim (N2: DeviceSession names it after making it)
      int changes = 0;
      const QMetaObject::Connection counting
        = QObject::connect(psu, &OutputDevice::stateChanged, psu, [&changes] { ++changes; });
      node.setOwnerName("Ramp 2");
      check(psu->externalName(0) == "Ramp 2" && changes == 1, "renamed while held: the channel says the new name (N2)");
      node.setOwnerName("Ramp");
      QObject::disconnect(counting);
    }
    check(node.outputs().value(0).decimals == psu->channel(0).uDecimals, "its digits: the channel's resolution (U9)");
    check(!psu->requestValue(0, PowerSupply::Value::Voltage, 7.0) && voltage(psu) == 5.0,
          "the knob (a request without the owner) is refused");
    // clamped to the node's limits
    node.setLimits(0, 6);
    run(node, 9.0);
    check(voltage(psu) == 6.0 && node.problem().isEmpty() && !node.note().isEmpty(),
          "9 V clamped to 6 V: a note, no problem (U1): " + node.note());
    run(node, 9.5);
    run(node, 9.7);
    check(voltage(psu) == 6.0, "still above: the limit stays (B1): " + QString::number(voltage(psu)));
    // the step: a smaller change is not sent
    node.setStep(0.5);
    run(node, 5.8);
    check(voltage(psu) == 6.0, "a change below the step is not sent");
    run(node, 5.0);
    check(voltage(psu) == 5.0, "a change of the step is sent");
    // a gap holds by default
    run(node, std::nullopt);
    check(voltage(psu) == 5.0 && node.problem().isEmpty() && !node.note().isEmpty(), "a gap holds the last value, a note");
    // fallback
    node.setGap(SetpointNode::Gap::Fallback);
    node.setFallback(1.0);
    run(node, std::nullopt);
    check(voltage(psu) == 1.0, "a gap sets the fallback");
    // output off, once; the node never switches it on
    psu->requestOutput(0, true);
    node.setGap(SetpointNode::Gap::Off);
    run(node, std::nullopt);
    QCoreApplication::processEvents();
    check(!psu->state(0).output, "a gap switches the output off");
    run(node, 3.0);
    check(voltage(psu) == 3.0 && !psu->state(0).output, "back: the value again, the output stays off");

    // a second node on the same channel is refused
    {
      SetpointNode other;
      other.setFinder(finder);
      other.setTarget("device:psu", 0, "voltage");
      run(other, 8.0);
      check(voltage(psu) == 3.0 && other.problemBrief() == "Channel taken", "a second node: channel taken");
    }

    // all off: stopped, EXT free, until switched off and on
    check(!node.enabled("continue") && node.enabled("other"), "running: Continue greyed (N1)");
    psu->allOff();
    run(node, 4.0);
    check(voltage(psu) == 3.0 && node.locked() && !psu->state(0).external, "all off stops it and frees EXT");
    check(node.problemBrief().contains("Continue"), "stopped: says Continue (U7): " + node.problemBrief());
    check(node.enabled("continue"), "stopped: Continue can be pressed (N1)");
    node.press("continue");
    run(node, 4.0);
    check(voltage(psu) == 4.0 && psu->state(0).external && !node.enabled("continue"), "Continue: it sets again, Continue greyed");
    psu->allOff();
    run(node, 4.5);
    node.setOn(false);
    run(node, 4.5);   // bypass
    node.setOn(true);
    run(node, 4.5);
    check(voltage(psu) == 4.5 && psu->state(0).external, "switched off and on: it sets again too");

    // off: EXT let go, the value stays
    node.setOn(false);
    run(node, 2.0);
    check(!psu->state(0).external && voltage(psu) == 4.5, "off: EXT free, the value stays");
    check(psu->requestValue(0, PowerSupply::Value::Voltage, 2.5) && voltage(psu) == 2.5, "off: the knob works again");
  }

  // deleted while holding: EXT free
  {
    auto node = std::make_unique<SetpointNode>();
    node->setFinder(finder);
    node->setTarget("device:psu", 0, "voltage");
    run(*node, 1.5);
    node.reset();
    check(!psu->state(0).external, "deleted: EXT free");
  }

  // the target not open
  {
    SetpointNode node;
    node.setFinder(finder);
    node.setTarget("device:gone", 0, "voltage");
    run(node, 1.0);
    check(node.problemBrief() == "Target not open", "target not open: " + node.problemBrief());
  }

  // a generator's frequency
  {
    SimGenNode simGen;
    FunctionGenerator *gen = simGen.functionGenerator();
    SetpointNode node;
    node.setFinder([gen](const QString &) -> OutputDevice * { return gen; });
    node.setTarget("device:gen", 0, "frequency");
    run(node, 1234.0);
    check(gen->state(0).get(FunctionGenerator::Value::Frequency) == 1234.0, "generator: 1234 Hz set");
    check(!gen->requestValue(0, FunctionGenerator::Value::Frequency, 50.0), "generator: the knob refused while EXT");
  }

  // stored and read back
  {
    SetpointNode node;
    node.setTarget("device:psu", 1, "current");
    node.setLimits(0.1, 2);
    node.setStep(0.01);
    node.setGap(SetpointNode::Gap::Fallback);
    node.setFallback(0.5);
    std::unique_ptr<LogicNode> back = LogicNode::fromJsonText(node.toJsonText());
    auto *b = dynamic_cast<SetpointNode *>(back.get());
    check(b && b->target() == "device:psu" && b->channel() == 1 && b->quantity() == "current" && b->minimum() == 0.1
              && b->maximum() == 2 && b->step() == 0.01 && b->gap() == SetpointNode::Gap::Fallback && b->fallback() == 0.5
              && b->outputs().value(0).unit == "A",
          "stored and read back");
  }
  // a load: the setpoint of a mode, the mode left as it is
  {
    SimLoadNode simLoad;
    ElectronicLoad *load = simLoad.electronicLoad();
    SetpointNode node;
    node.setOwnerName("Discharge");
    node.setFinder([load](const QString &source) -> OutputDevice * { return source == "device:load" ? load : nullptr; });
    node.setTarget("device:load", 0, "current");
    check(SetpointNode::loadQuantities().size() == 4 && SetpointNode::unitOf("resistance") == "Ω"
            && SetpointNode::unitOf("power") == "W",
          "a load's quantities and units");
    const double out = run(node, 2.5);
    check(simLoad.setpoint(ElectronicLoad::Mode::CC) == 2.5 && out == 2.5 && load->state(0).external
            && load->externalName(0) == "Discharge" && node.note().isEmpty(),
          "CC 2.5 A set, EXT by the node, in its mode: no note");
    check(node.outputs().value(0).decimals == load->channel(0).iDecimals, "its digits: the load's for the current");
    check(!load->requestValue(0, ElectronicLoad::Value::Current, 1), "the knob refused while the node holds it");
    run(node, 99);
    check(simLoad.setpoint(ElectronicLoad::Mode::CC) == SimLoadNode::kMaxCurrent && !node.note().isEmpty(),
          "beyond its rating: the limit, a note");
    // another mode: set, the mode stays, a note says it does not draw by it
    node.setRunning(false);   // lets the channel go
    check(!load->state(0).external, "the first node stopped: the channel free");
    SetpointNode r;
    r.setFinder([load](const QString &source) -> OutputDevice * { return source == "device:load" ? load : nullptr; });
    r.setTarget("device:load", 0, "resistance");
    run(r, 47);
    check(simLoad.setpoint(ElectronicLoad::Mode::CR) == 47 && simLoad.mode() == ElectronicLoad::Mode::CC
            && r.note().contains("CC"),
          "CR 47 set in CC: the mode stays, a note: " + r.note());
  }
  return failed ? 1 : 0;
}
