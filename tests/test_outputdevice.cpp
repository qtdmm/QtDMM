// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// OutputDevice, the base of PowerSupply and FunctionGenerator: the shared
// output and settings logic, and the hooks where the two differ - the
// supply drops ARM on allOff() and when disconnected, the generator reports
// an output change as a setpoint change and takes no request while set
// from outside (the supply still switches its output then).

#include <QCoreApplication>
#include <QJsonArray>

#include "core/functiongenerator.h"
#include "core/powersupply.h"
#include "testutil.h"

namespace
{
class TestSupply : public PowerSupply
{
public:
  TestSupply() { channelsChanged(); }
  int channelCount() const override { return 2; }
  ChannelInfo channel(int) const override { return ChannelInfo(); }
  void external(int ch, bool on) { setExternal(ch, on); }
  void connected(bool on) { setConnected(on); }

protected:
  void sendValue(int ch, Value v, double value) override { confirmValue(ch, v, value); }
  void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
};

class TestGen : public FunctionGenerator
{
public:
  TestGen() { channelsChanged(); }
  int channelCount() const override { return 2; }
  ChannelInfo channel(int) const override { return ChannelInfo(); }
  void external(int ch, bool on) { setExternal(ch, on); }

protected:
  void sendShape(int ch, Shape shape, const QString &arbitrary) override { confirmShape(ch, shape, arbitrary); }
  void sendValue(int ch, Value v, double value) override { confirmValue(ch, v, value); }
  void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
};
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  // the supply: ARM goes with allOff() and with the connection
  {
    TestSupply psu;
    psu.setArmed(true);
    psu.allOff();
    check(!psu.armed(), "supply: allOff() drops ARM");
    psu.setArmed(true);
    psu.connected(false);
    check(!psu.armed(), "supply: disconnected drops ARM");
    psu.connected(true);
    psu.external(0, true);
    check(psu.requestOutput(0, true) && psu.state(0).output, "supply: output switches while external");
    check(!psu.requestValue(0, PowerSupply::Value::Voltage, 5), "supply: no voltage while external");
  }

  // the generator: the output is a setpoint, external blocks
  {
    TestGen gen;
    int setpoints = 0;
    QObject::connect(&gen, &OutputDevice::setpointChanged, [&setpoints](int) { ++setpoints; });
    check(gen.requestOutput(0, true) && gen.state(0).output && setpoints == 1, "generator: output on is a setpoint change");
    gen.external(1, true);
    check(!gen.requestOutput(1, true), "generator: no output request while external");
    gen.allOff();
    check(!gen.state(0).output, "generator: allOff() switches off");
  }

  // R33-02: an off is taken while a node holds the channel and while away
  {
    TestGen gen;
    check(gen.requestOutput(0, true) && gen.state(0).output, "EXT off: on first");
    gen.external(0, true);
    check(!gen.requestOutput(0, true), "EXT: still no on");
    check(gen.requestOutput(0, false) && !gen.state(0).output, "EXT: the off is taken");
  }
  {
    TestSupply psu;
    psu.connected(true);
    psu.setArmed(true);
    check(psu.requestOutput(0, true) && psu.outputOn(0), "away off: on first");
    psu.connected(false);
    check(!psu.requestOutput(0, true), "away: no on");
    check(psu.requestOutput(0, false), "away: the off is taken (sent when back)");
  }

  // the settings shared by both: shown, colour, JSON
  {
    TestSupply psu;
    PowerSupply::ChannelSettings s;
    s.shown = false;
    s.color = Qt::red;
    s.uMax = 12;
    psu.setSettings(1, s);
    check(psu.shownChannels() == QList<int>{ 0 }, "hidden channel not shown");
    check(psu.color(1) == QColor(Qt::red) && psu.color(0) == PowerSupply::defaultColor(0), "colour chosen or default");
    const QJsonObject json = psu.settingsJson();
    check(json.value("channels").toArray().size() == 2, "JSON per channel");
    TestSupply other;
    other.setSettingsJson(json);
    check(other.settings(1) == s && other.settings(0) == PowerSupply::ChannelSettings(), "JSON read back");
    other.setSettingsJson(QJsonObject());
    check(other.settings(1) == PowerSupply::ChannelSettings(), "missing channel: defaults");
  }

  // R31-01: hiding an output that is on does not take it out of the off
  {
    TestSupply psu;
    psu.connected(true);
    psu.setArmed(true);
    check(psu.requestOutput(1, true) && psu.outputOn(1), "hidden: on before hiding");
    PowerSupply::ChannelSettings s;
    s.shown = false;
    psu.setSettings(1, s);
    check(psu.offReaches(1) && !psu.requestOutput(1, true), "hidden and on: the off reaches it, a request not");
    psu.allOff(true);
    check(!psu.outputOn(1), "hidden and on: allOff() switches it off");
    check(!psu.offReaches(1), "hidden and off: out of reach again");
    psu.setArmed(true);
    check(psu.requestOutput(0, true), "shown: on");
    psu.switchOff(1);
    check(!psu.offPending(), "hidden and off: switchOff() sends nothing");
  }

  if (failed == 0)
    qInfo() << "All output device tests passed.";
  return failed == 0 ? 0 : 1;
}
