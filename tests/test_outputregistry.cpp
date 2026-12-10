// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// OutputRegistry, the emergency off: power supplies and generators added
// and counted, every shown output off at once - also one set from outside
// (EXT) and while control is not allowed - a hidden channel untouched, a
// device destroyed or removed leaving with changed().

#include <cmath>

#include <QCoreApplication>

#include <memory>

#include "core/functiongenerator.h"
#include "core/outputregistry.h"
#include "core/powersupply.h"
#include "device/metersetup.h"
#include "service/metercontroller.h"
#include "service/owonsdsgenerator.h"
#include "service/scpipowersupply.h"
#include "testutil.h"

namespace
{
class TestSupply : public PowerSupply
{
public:
  TestSupply() { channelsChanged(); }
  int channelCount() const override { return 2; }
  ChannelInfo channel(int ch) const override
  {
    ChannelInfo info;
    info.name = QString("CH%1").arg(ch + 1);
    return info;
  }
  bool allowed = true;
  bool controlAllowed() const override { return allowed; }
  void external(int ch, bool on) { setExternal(ch, on); }
  void force(int ch, bool on) { confirmOutput(ch, on); }

protected:
  void sendVoltage(int ch, double u) override { confirmVoltage(ch, u); }
  void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
  void sendOff(int ch, bool dropOthers) override
  {
    ++offs;
    dropped = dropped || dropOthers;
    if (!deaf)
      confirmOutput(ch, false);
  }

public:
  bool deaf = false;      ///< the command gets lost
  int  offs = 0;
  bool dropped = false;
};

class TestGen : public FunctionGenerator
{
public:
  TestGen() { channelsChanged(); }
  int channelCount() const override { return 1; }
  ChannelInfo channel(int) const override { return ChannelInfo(); }
  void external(bool on) { setExternal(0, on); }
  void force(bool on) { confirmOutput(0, on); }

protected:
  void sendShape(int ch, Shape shape, const QString &arbitrary) override { confirmShape(ch, shape, arbitrary); }
  void sendValue(int ch, Value v, double value) override { confirmValue(ch, v, value); }
  void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
};
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  OutputRegistry &reg = OutputRegistry::instance();
  int changes = 0;
  QObject::connect(&reg, &OutputRegistry::changed, [&changes] { ++changes; });

  check(reg.count() == 0 && reg.allOff() == 0, "none open: nothing to switch off");

  auto supply = std::make_unique<TestSupply>();
  auto gen = std::make_unique<TestGen>();
  reg.add(supply.get());
  reg.add(gen.get());
  reg.add(supply.get());
  check(reg.count() == 2 && changes == 2, "two devices, each added once");

  // outputs on: CH1 set from outside, CH2 hidden; the generator from outside too
  supply->force(0, true);
  supply->force(1, true);
  supply->external(0, true);
  PowerSupply::ChannelSettings hidden;
  hidden.shown = false;
  supply->setSettings(1, hidden);
  supply->allowed = false;
  gen->force(true);
  gen->external(true);

  check(reg.allOff() == 2, "both asked");
  check(!supply->state(0).output, "supply CH1 off, though set from outside and control not allowed");
  check(supply->state(1).output, "a hidden channel is never touched");
  check(!gen->state(0).output, "generator off, though set from outside");

  // a device that does not answer: said so, not "all off"; repeated until it does
  {
    int confirmed = 0, late = 0;
    auto c1 = QObject::connect(&reg, &OutputRegistry::allOffConfirmed, [&confirmed](int n) { confirmed += n; });
    auto c2 = QObject::connect(&reg, &OutputRegistry::allOffLate, [&late] { ++late; });
    reg.allOff();
    check(confirmed == 2 && reg.offPending().isEmpty(), "both answer: confirmed");
    confirmed = 0;
    supply->allowed = true;
    supply->external(0, false);
    supply->requestOutput(0, true);
    supply->deaf = true;
    supply->offs = 0;
    supply->dropped = false;
    reg.allOff();
    check(confirmed == 0 && supply->dropped && reg.offPending() == QList<QObject *>{ supply.get() }, "one is silent: not confirmed");
    check(waitFor([&] { return late == 1; }, 4000) && confirmed == 0 && supply->offs >= 3 && supply->state(0).output,
          QString("... said after a while, sent %1 times").arg(supply->offs));
    supply->deaf = false;
    check(waitFor([&] { return confirmed == 2; }, 2000) && !supply->state(0).output && !supply->offPending(), "it answers again: off and confirmed");
    // switched on again by the user: the wish is over
    supply->deaf = true;
    supply->force(0, true);
    supply->switchOff(0);
    check(supply->offPending(), "a single output asked off waits too");
    supply->requestOutput(0, true);
    check(!supply->offPending(), "asked on again: no longer");
    supply->deaf = false;
    QObject::disconnect(c1);
    QObject::disconnect(c2);
  }

  // gone: destroyed or removed
  gen.reset();
  check(reg.count() == 1 && changes == 3, "a generator destroyed leaves");
  reg.remove(supply.get());
  check(reg.count() == 0 && changes == 4, "a supply removed leaves");
  supply.reset();
  check(changes == 4, "destroyed after it was removed: no second change");

  // the real OWON SPM: its controller adds the supply, deleting it leaves
  // (R21-01; a fake port name, nothing opened)
  {
    auto ctl = std::make_unique<MeterController>();
    ctl->configure(MeterSetup::fromKeys({ { "DMM/model", "Manual" },
                                          { "Port settings/device", "/dev/ttyQTDMMFAKE9" },
                                          { "DMM/data-format", "OwonSPM" } }));
    check(ctl->powerSupply() != nullptr, "the OWON SPM controller has a power supply");
    check(reg.count() == 1, "the SPM supply is in the registry (ALL OFF, Ctrl+Pause)");
    ctl.reset();
    check(reg.count() == 0, "the SPM controller deleted: its supply left");
  }

  // a SCPI bench supply (Rigol DP832, three channels): in the registry,
  // its answers by channel (a fake port name, nothing opened)
  {
    auto ctl = std::make_unique<MeterController>();
    ctl->configure(MeterSetup::fromKeys({ { "DMM/model", "Rigol DP832 *" },
                                          { "Port settings/device", "USBTMC /dev/usbtmcQTDMMFAKE9" } }));
    auto *psu = qobject_cast<ScpiPowerSupply *>(ctl->powerSupply());
    check(psu && psu->channelCount() == 3 && reg.count() == 1, "the DP832: a SCPI supply with three channels, in the registry");
    if (psu)
    {
      check(psu->channel(2).uMax == 5 && psu->channel(0).iMax == 3 && psu->channel(1).name == "CH2"
              && (psu->channel(0).caps & PowerSupply::Protection) && (psu->channel(0).caps & PowerSupply::Regulation),
            "the DP832's ratings: CH3 5 V, 3 A; OVP/OCP, CV/CC");
      psu->gotAnswer(":INST:NSEL 2;:SOUR:VOLT?", "5.000");
      psu->gotAnswer(":INST:NSEL 3;:OUTP?", "ON");
      psu->gotAnswer(":INST:NSEL 1;:OUTP:MODE?", "CC");
      psu->gotAnswer(":INST:NSEL 1;:OUTP:OVP:VAL?", "12.500");
      check(psu->state(1).setpoint == 5.0 && std::isnan(psu->state(0).setpoint), "CH2's setpoint read back, CH1's not");
      check(psu->state(2).output && !psu->state(0).output, "CH3's output on");
      check(psu->state(0).mode == PowerSupply::Mode::CC && psu->state(0).ovp == 12.5, "CH1 in CC, OVP 12.5 V");
      DmmDecoder::DmmResponse r;
      r.main() = { 3, 5.0, "5.000", "V", "DC", 0 };
      psu->gotReading(r);
      DmmDecoder::DmmResponse ri;
      ri.main() = { 4, 0.2, "0.200", "A", "DC", 0 };
      ri.addChannel(5) = { 5, 1.0, "1.000", "W", "DC", 0 };
      psu->gotReading(ri);
      check(psu->state(1).u == 5.0 && psu->state(1).i == 0.2 && psu->state(1).p == 1.0, "CH2 measured from ids 3 4");
    }
    ctl.reset();
    check(reg.count() == 0, "the SCPI supply left with its controller");
  }
  {
    // a Rigol DP711: one channel, the commands as they went with their ':' (R22-01)
    auto ctl = std::make_unique<MeterController>();
    ctl->configure(MeterSetup::fromKeys({ { "DMM/model", "Rigol DP711 *" },
                                          { "Port settings/device", "USBTMC /dev/usbtmcQTDMMFAKE9" } }));
    auto *psu = qobject_cast<ScpiPowerSupply *>(ctl->powerSupply());
    check(psu && psu->channelCount() == 1, "the DP711: one channel");
    if (psu)
    {
      psu->gotAnswer(":SOUR:VOLT?", "5.000");
      psu->gotAnswer(":OUTP?", "ON");
      psu->gotAnswer(":OUTP:MODE?", "CC");
      psu->gotAnswer(":OUTP:OVP:VAL?", "12.500");
      check(psu->state(0).setpoint == 5.0 && psu->state(0).output && psu->state(0).mode == PowerSupply::Mode::CC
              && psu->state(0).ovp == 12.5,
            "the DP711 confirms setpoint, output, CC and OVP");
    }
  }
  {
    // an R&S HMP4040: four channels, the compound line from the root again
    auto ctl = std::make_unique<MeterController>();
    ctl->configure(MeterSetup::fromKeys({ { "DMM/model", "Rohde & Schwarz HMP4040 *" },
                                          { "Port settings/device", "USBTMC /dev/usbtmcQTDMMFAKE9" } }));
    auto *psu = qobject_cast<ScpiPowerSupply *>(ctl->powerSupply());
    check(psu && psu->channelCount() == 4 && !(psu->channel(0).caps & PowerSupply::Regulation), "the HMP4040: four channels, no CV/CC query");
    if (psu)
    {
      psu->gotAnswer(":INST:NSEL 4;:VOLT?", "12.000");
      psu->gotAnswer(":INST:NSEL 4;:OUTP?", "1");
      check(psu->state(3).setpoint == 12.0 && psu->state(3).output, "CH4: VOLT? and OUTP? 1");
    }
    check(DecoderScpiPsu::onChannel(DecoderScpiPsu::Family::RohdeSchwarz, 4, 2, "VOLT 5.000") == ":INST:NSEL 2;:VOLT 5.000"
            && DecoderScpiPsu::onChannel(DecoderScpiPsu::Family::Rigol, 1, 1, ":SOUR:VOLT?") == ":SOUR:VOLT?",
          "a channel's line: INST:NSEL;: before; one channel: as it is");
  }

  // the OWON SDS215S: its generator is an output too (a fake port name)
  {
    auto ctl = std::make_unique<MeterController>();
    ctl->configure(MeterSetup::fromKeys({ { "DMM/model", "OWON SDS215S" },
                                          { "Port settings/device", "USBTMC /dev/usbtmcQTDMMFAKE9" } }));
    check(ctl->functionGenerator() != nullptr && ctl->powerSupply() == nullptr, "the SDS215S controller has a generator");
    check(ctl->functions().size() == 2 && ctl->functions().first().kind == DeviceFunction::Kind::Generator,
          "the SDS215S: generator first, then the scope");
    check(reg.count() == 1, "the SDS generator is in the registry (ALL OFF, Ctrl+Pause)");
    // its answers as the scope gives them (FW V2.2.0)
    auto *gen = static_cast<OwonSdsGenerator *>(ctl->functionGenerator());
    gen->gotAnswer(":FUNC?", "SQUare->");
    gen->gotAnswer(":FUNC:FREQ?", "2.147484e+03->");
    gen->gotAnswer(":FUNC:AMPL?", "1.100000e+00->");
    gen->gotAnswer(":CHAN?", "ON->");
    const FunctionGenerator::ChannelState st = gen->state(0);
    check(st.shape == FunctionGenerator::Shape::Square && st.output
          && std::abs(st.get(FunctionGenerator::Value::Frequency) - 2147.484) < 1e-6
          && std::abs(st.get(FunctionGenerator::Value::Amplitude) - 1.1) < 1e-9,
          "the SDS generator reads its answers back");
    // an answer one question late: the frequency as the amplitude is none
    gen->gotAnswer(":FUNC:AMPL?", "2.000000e+06->");
    check(std::abs(gen->state(0).get(FunctionGenerator::Value::Amplitude) - 1.1) < 1e-9,
          "a late frequency is not taken for the amplitude");
    gen->gotAnswer(":FUNC:SYMM?", "30.000%->");
    check(std::abs(gen->state(0).get(FunctionGenerator::Value::Symmetry) - 30) < 1e-9, "symmetry read back with its %");
    gen->gotAnswer(":FUNC?", "PULSe->");
    check(gen->state(0).shape == FunctionGenerator::Shape::Arbitrary && gen->state(0).arbitrary == "PULSe",
          "no pulse key on the SDS215S: a pulse set on the scope shows by name");
    gen->gotAnswer(":FUNC?", "Sinc->");
    check(gen->state(0).shape == FunctionGenerator::Shape::Arbitrary && gen->state(0).arbitrary == "Sinc",
          "another shape of the scope's is Arbitrary by its name");
    ctl.reset();
    check(reg.count() == 0, "the SDS controller deleted: its generator left");
  }

  if (failed == 0)
    qInfo() << "All output registry tests passed.";
  return failed == 0 ? 0 : 1;
}
