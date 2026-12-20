// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ElectronicLoad and the simulated load (SimLoadNode): the ranges and
// rounding of each mode's setpoint, a mode the channel lacks refused, the
// request confirmed only by its read-back or failing without an answer,
// ARM and the input with allOff(); the simulated load in every mode on its
// source of 12 V behind 0.5 Ω, its protection, what it stores.

#include <QCoreApplication>
#include <QJsonDocument>

#include <cmath>

#include "core/electronicload.h"
#include "core/outputregistry.h"
#include "device/devicetype.h"
#include "logic/simloadnode.h"
#include "testutil.h"

namespace
{
using Mode = ElectronicLoad::Mode;
using Value = ElectronicLoad::Value;

/// A load that answers when told (answer) or never (silent).
class TestLoad : public ElectronicLoad
{
public:
  TestLoad() { channelsChanged(); }
  int channelCount() const override { return 1; }
  ChannelInfo channel(int) const override
  {
    ChannelInfo info;
    info.iMax = 30;
    info.pMax = 200;
    info.modes = 1 << int(Mode::CC) | 1 << int(Mode::CV) | 1 << int(Mode::CR);   // no CP
    return info;
  }
  bool confirmOutputOn() const override { return true; }
  bool silent = false;
  double sent = kNone;
  void connected(bool on) { setConnected(on); }
  void measure(double u, double i) { setMeasured(0, u, i); }

protected:
  void sendValue(int ch, Value v, double value) override
  {
    sent = value;
    if (!silent)
      confirmValue(ch, v, value);
  }
  void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
};

double u(const SimLoadNode &n) { return n.operatingPoint().first; }
double i(const SimLoadNode &n) { return n.operatingPoint().second; }
bool near(double a, double b) { return std::abs(a - b) < 1e-6; }
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  // the device type and its symbol's id
  check(DeviceType::id(DeviceType::ElectronicLoad) == "electronic_load"
          && DeviceType::fromId("electronic_load") == DeviceType::ElectronicLoad
          && DeviceType::ofNodeModel("QtDMM Electronic load") == DeviceType::ElectronicLoad,
        "device type electronic_load");

  // ranges, rounding, the modes of the channel
  {
    TestLoad load;
    check(load.minimum(0, Value::Resistance) == 0.05 && load.maximum(0, Value::Current) == 30
            && load.maximum(0, Value::Power) == 200,
          "ranges from the ratings");
    check(load.limited(0, Value::Current, 1.23456) == 1.235 && load.limited(0, Value::Current, 99) == 30
            && load.limited(0, Value::Resistance, 0) == 0.05,
          "clamped and rounded to the channel's digits");
    check(load.canSet(0, Value::Current) && !load.canSet(0, Value::Power), "CP is not one of its modes");
    check(!load.requestValue(0, Value::Power, 10) && !load.requestMode(0, Mode::CP), "CP refused, its setpoint too");
    check(load.requestMode(0, Mode::CR) && load.state(0).mode() == Mode::CR, "the mode, read back");
    check(ElectronicLoad::valueOf(Mode::CR) == Value::Resistance && ElectronicLoad::unitOf(Value::Resistance) == "Ω"
            && ElectronicLoad::name(Mode::CP) == "CP",
          "a mode's value, unit and name");
    int changed = 0;
    QObject::connect(&load, &OutputDevice::setpointChanged, &load, [&changed] { ++changed; });
    load.requestValue(0, Value::Current, 2);
    check(changed == 0, "the setpoint of another mode: what it draws stays");
    load.requestValue(0, Value::Resistance, 47);
    check(changed == 1 && load.state(0).at(Value::Resistance).value == 47, "the mode's setpoint: setpointChanged");
    load.measure(12, 0.25);
    check(near(load.state(0).p, 3) && near(load.state(0).r(), 48), "P and R from U and I");
    // no answer: fails after the timeout
    load.silent = true;
    load.setConfirmTimeout(50);
    load.requestValue(0, Value::Current, 3);
    check(load.state(0).at(Value::Current).state == OutputDevice::SetState::Pending, "pending until read back");
    check(waitFor([&load] { return load.state(0).at(Value::Current).state == OutputDevice::SetState::Failed; }, 1000)
            && !load.state(0).at(Value::Current).error.isEmpty(),
          "no answer: failed, says why");
    // the input: ARM and the emergency off, as a supply's output
    load.silent = false;
    load.setArmed(true);
    check(load.requestOutput(0, true) && load.state(0).output, "input on");
    load.allOff();
    check(!load.state(0).output && !load.armed(), "allOff(): input off, ARM off");
    load.setArmed(true);
    load.connected(false);
    check(!load.armed(), "disconnected: ARM off");
  }

  // the simulated load: 12 V behind 0.5 Ω
  {
    SimLoadNode node;
    ElectronicLoad *load = node.electronicLoad();
    check(load && load->channelCount() == 1 && !load->confirmOutputOn(), "one channel, no question before on");
    check(!node.input() && near(u(node), 12) && i(node) == 0, "input off: the open-circuit voltage, no current");
    load->requestOutput(0, true);
    load->requestMode(0, Mode::CC);
    load->requestValue(0, Value::Current, 2);
    check(node.input() && near(i(node), 2) && near(u(node), 11), "CC 2 A: 11 V");
    load->requestValue(0, Value::Current, 30);
    check(near(i(node), 24) && near(u(node), 0), "CC above the short-circuit current: what the source gives");
    load->requestMode(0, Mode::CV);
    load->requestValue(0, Value::Voltage, 10);
    check(near(u(node), 10) && near(i(node), 4), "CV 10 V: 4 A");
    load->requestValue(0, Value::Voltage, 13);
    check(near(u(node), 12) && i(node) == 0, "CV above the source: nothing drawn");
    load->requestMode(0, Mode::CR);
    load->requestValue(0, Value::Resistance, 5.5);
    check(near(i(node), 2) && near(u(node), 11), "CR 5.5 Ω: 2 A");
    load->requestMode(0, Mode::CP);
    load->requestValue(0, Value::Power, 22);
    check(near(u(node) * i(node), 22) && near(i(node), 2), "CP 22 W: 2 A at 11 V");
    load->requestValue(0, Value::Power, 100);
    check(near(i(node), 12) && near(u(node), 6), "CP above the source's maximum: its maximum, 72 W");
    // values: U, I, P
    LogicNode::Context ctx;
    load->requestValue(0, Value::Power, 22);
    const LogicNode::Values values = node.evaluate(ctx);
    check(node.outputs().size() == 3 && node.outputs()[2].unit == "W" && values.size() == 3 && values[2]
            && near(*values[2], 22),
          "its values U, I, P");
    check(near(load->state(0).u, 11) && near(load->state(0).i, 2), "the front sees what it measures");
    // above its power rating: the input off, OPP
    node.setSource({ 100, 0.01 });
    load->requestMode(0, Mode::CC);
    load->requestValue(0, Value::Current, 10);
    node.evaluate(ctx);
    check(!node.input() && !load->state(0).output && load->state(0).fault == "OPP", "1 kW: OPP, the input off");
    load->requestOutput(0, true);
    check(load->state(0).fault.isEmpty(), "on again: the fault cleared");
    // stored: source, mode, setpoints; the input starts off
    node.setSource({ 24, 0.2 });
    load->requestMode(0, Mode::CR);
    load->requestValue(0, Value::Resistance, 12);
    const QJsonObject p = node.parameters();
    SimLoadNode again;
    again.setParameters(p);
    check(again.source() == SimLoadNode::Source{ 24, 0.2 } && again.mode() == Mode::CR
            && again.setpoint(Mode::CR) == 12 && !again.input()
            && again.electronicLoad()->state(0).at(Value::Resistance).value == 12,
          "stored and back, the input off: " + QString::fromUtf8(QJsonDocument(p).toJson(QJsonDocument::Compact)));
    std::unique_ptr<LogicNode> made = LogicNode::create(SimLoadNode::kType);
    check(made && made->electronicLoad(), "made by its type");
  }

  if (failed == 0)
    qInfo() << "All electronic load tests passed.";
  else
    qWarning() << failed << "electronic load test(s) failed.";
  return failed == 0 ? 0 : 1;
}
