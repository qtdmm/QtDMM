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
#include "device/decoders/scpi_psu.h"
#include "device/meterconnection.h"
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
  void sendValue(int ch, Value v, double value) override { confirmValue(ch, v, value); }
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
  check(!supply->state(1).output, "a hidden channel that is on goes off too (R31-01)");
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

  // two silent ones, one closed: the other is still waited for, and nobody
  // says "all off" (R26-15)
  {
    int confirmed = 0, late = 0, refreshed = 0;
    auto c1 = QObject::connect(&reg, &OutputRegistry::allOffConfirmed, [&confirmed](int) { ++confirmed; });
    auto c2 = QObject::connect(&reg, &OutputRegistry::allOffLate, [&late] { ++late; });
    auto c3 = QObject::connect(&reg, &OutputRegistry::offPendingChanged, [&refreshed] { ++refreshed; });
    auto other = std::make_unique<TestSupply>();
    reg.add(other.get());
    supply->deaf = other->deaf = true;
    reg.allOff();
    check(reg.offPending().size() == 2, "two silent: both awaited");
    other.reset();
    check(waitFor([&] { return late == 1; }, 4000) && reg.offPending() == QList<QObject *>{ supply.get() },
          "one closed: the other is said to be late");
    refreshed = 0;
    supply->deaf = false;
    check(waitFor([&] { return reg.offPending().isEmpty(); }, 2000) && refreshed > 0 && confirmed == 0,
          "... it confirms: told, but not all are known to be off");
    // closed after it confirmed: nothing is missing
    other = std::make_unique<TestSupply>();
    reg.add(other.get());
    supply->deaf = true;
    reg.allOff();
    reg.remove(other.get());
    supply->deaf = false;
    check(waitFor([&] { return confirmed == 1; }, 2000), "closed after it confirmed: all off is said");

    // asked on again meanwhile: not "all off" (R26-17)
    confirmed = 0;
    supply->deaf = true;
    reg.allOff();
    supply->requestOutput(0, true);
    check(reg.offPending().isEmpty() && confirmed == 0 && supply->state(0).output, "on again while awaited: not all off");
    // the confirmed one goes on again while the other is awaited
    reg.allOff();
    gen->external(false);
    gen->requestOutput(0, true);
    supply->deaf = false;
    check(waitFor([&] { return reg.offPending().isEmpty(); }, 2000) && confirmed == 0 && gen->state(0).output,
          "another one on again meanwhile: not all off");
    reg.allOff();
    check(confirmed == 1 && !gen->state(0).output, "the next emergency off says it again");
    for (const auto &c : { c1, c2, c3 })
      QObject::disconnect(c);
  }

  // the E-Stop of one device: only that one, said for it alone
  {
    int all = 0, late = 0, on = 0;
    QList<QObject *> stopped;
    auto c1 = QObject::connect(&reg, &OutputRegistry::allOffConfirmed, [&all](int) { ++all; });
    auto c2 = QObject::connect(&reg, &OutputRegistry::allOffLate, [&late] { ++late; });
    auto c3 = QObject::connect(&reg, &OutputRegistry::stopConfirmed, [&stopped](QObject *d) { stopped << d; });
    auto c4 = QObject::connect(&reg, &OutputRegistry::switchedOn, [&on] { ++on; });
    supply->requestOutput(0, true);
    gen->requestOutput(0, true);
    check(on == 2, "asked on: said each time");
    reg.stop(supply.get());
    check(stopped == QList<QObject *>{ supply.get() } && all == 0 && !supply->state(0).output && gen->state(0).output,
          "stop: the supply off and said so, the generator stays");
    waitFor([] { return false; }, OutputRegistry::kConfirmMs + 300);
    check(late == 0 && stopped.size() == 1, "stop: confirmed, never late");
    supply->requestOutput(0, true);
    supply->deaf = true;
    reg.stop(supply.get());
    check(waitFor([&] { return late == 1; }, 4000) && stopped.size() == 1, "stop: silent, said to be late");
    supply->deaf = false;
    check(waitFor([&] { return stopped.size() == 2; }, 2000), "stop: it answers, confirmed");
    supply->requestOutput(0, true);
    supply->deaf = true;
    reg.stop(supply.get());
    supply->requestOutput(0, true);
    check(stopped.size() == 2 && !supply->offPending(), "stop: on again meanwhile, nothing said");
    reg.stop(supply.get());
    reg.allOff();
    supply->deaf = false;
    check(waitFor([&] { return all == 1; }, 2000) && stopped.size() == 2, "stop, then all off: said once, for all");
    TestSupply stranger;
    stranger.force(0, true);
    reg.stop(&stranger);
    check(!stranger.state(0).output && stopped.size() == 2, "one not in the registry goes off, nothing said");
    for (const auto &c : { c1, c2, c3, c4 })
      QObject::disconnect(c);
  }

  // gone: destroyed or removed
  changes = 2;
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
    // OUTP? takes its own words only: the P4000's late "0.000" is a current (R26-16)
    auto *connection = ctl->findChild<MeterConnection *>();
    PowerSupply *psu = ctl->powerSupply();
    if (connection && psu)
    {
      for (const auto &[answer, on] : { std::pair{ "ON", true }, { "0.000", true }, { "OFF", false }, { "1.000", false },
                                        { "1", true }, { "0", false } })
      {
        Q_EMIT connection->scpiAnswer("OUTP?", answer);
        check(psu->state(0).output == on, QString("OUTP? answered with %1").arg(answer));
      }
    }
    check(connection != nullptr, "the controller's connection");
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
      check(psu->state(1).at(PowerSupply::Value::Voltage).value == 5.0
              && std::isnan(psu->state(0).at(PowerSupply::Value::Voltage).value),
            "CH2's setpoint read back, CH1's not");
      check(psu->state(2).output && !psu->state(0).output, "CH3's output on");
      check(psu->state(0).mode == PowerSupply::Mode::CC && psu->state(0).at(PowerSupply::Value::Ovp).value == 12.5, "CH1 in CC, OVP 12.5 V");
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
      check(psu->state(0).at(PowerSupply::Value::Voltage).value == 5.0 && psu->state(0).output && psu->state(0).mode == PowerSupply::Mode::CC
              && psu->state(0).at(PowerSupply::Value::Ovp).value == 12.5,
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
      check(psu->state(3).at(PowerSupply::Value::Voltage).value == 12.0 && psu->state(3).output, "CH4: VOLT? and OUTP? 1");
      // refused (SYST:ERR?): the value fails, the old one read back does not
      // clear it, another one or a new connection does
      auto voltage = [psu] { return psu->state(3).at(PowerSupply::Value::Voltage); };
      auto *connection = ctl->findChild<MeterConnection *>();
      psu->requestValue(3, PowerSupply::Value::Voltage, 20);
      psu->gotAnswer(":INST:NSEL 4;:VOLT?", "12.000");
      Q_EMIT connection->scpiRefused(":INST:NSEL 4;:VOLT?", "Data out of range");
      psu->gotAnswer(":INST:NSEL 4;:VOLT?", "12.000");
      check(voltage().state == PowerSupply::SetState::Failed && voltage().error == "Data out of range" && voltage().value == 12.0
              && psu->state(2).at(PowerSupply::Value::Voltage).state != PowerSupply::SetState::Failed,
            "CH4's voltage refused: failed with the supply's reason, also after the next read-back");
      psu->gotAnswer(":INST:NSEL 4;:VOLT?", "11.000");
      check(voltage().state == PowerSupply::SetState::Confirmed && voltage().error.isEmpty(), "set at the supply: no error any more");
    }
    check(DecoderScpiPsu::supplyOf("HMP4040").onChannel(2, "VOLT 5.000") == ":INST:NSEL 2;:VOLT 5.000"
            && DecoderScpiPsu::supplyOf("DP711").onChannel(1, ":SOUR:VOLT?") == ":SOUR:VOLT?",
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
