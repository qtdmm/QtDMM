// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RelayCard and the simulated card (SimRelayNode): a relay counts as
// switched when the card gives it back and fails without an answer, an off
// goes on being repeated, the emergency off and the relays exempted from it,
// names and settings there and back, the question before on; the simulated
// card's values, count and entry, an alarm that switches it.

#include <QCoreApplication>
#include <QJsonDocument>
#include <QTemporaryDir>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/relaycard.h"
#include "device/devicetype.h"
#include "logic/simrelaynode.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/noderunner.h"
#include "service/scpiserver.h"
#include "service/servicehost.h"
#include "testutil.h"

namespace
{
using SetState = RelayCard::SetState;

/// Answers when told, at once or never.
class TestCard : public RelayCard
{
public:
  TestCard() { channelsChanged(); }
  int  channelCount() const override { return 3; }
  bool silent = false;
  QStringList sent;
  void answer(int ch, bool on) { confirmRelay(ch, on); }
  void refuse(int ch, const QString &why) { failRelay(ch, why); }
  void connected(bool on) { setConnected(on); }

protected:
  void sendRelay(int ch, bool on) override
  {
    sent << QString("%1%2").arg(ch + 1).arg(on ? "+" : "-");
    if (!silent)
      confirmRelay(ch, on);
  }
};

void testCard()
{
  TestCard card;
  card.setConfirmTimeout(150);
  check(!card.state(0).known() && !card.outputOn(0) && card.state(9).relay.state == SetState::Idle, "not read yet: not known");
  card.answer(0, true);
  check(card.state(0).known() && card.outputOn(0) && card.sent.isEmpty(), "switched at the card: shown");
  check(card.requestOutput(1, true) && card.outputOn(1) && card.state(1).relay.state == SetState::Confirmed, "on, read back");
  card.answer(2, false);
  card.silent = true;
  card.requestOutput(2, true);
  check(!card.outputOn(2) && card.state(2).relay.state == SetState::Pending, "sent is not on yet");
  check(waitFor([&] { return card.state(2).relay.state == SetState::Failed; }) && !card.state(2).relay.error.isEmpty(), "no answer: failed");
  card.answer(2, false);
  check(card.state(2).relay.state == SetState::Failed, "off read after that: still not switched, the reason stays");
  card.answer(2, true);
  check(card.outputOn(2) && card.state(2).relay.state == SetState::Confirmed, "on after all");
  card.refuse(2, "stuck");
  check(card.state(2).relay.error == "stuck", "refused by the card: why");

  // an off is repeated until the card gives it back, and says meanwhile that it failed
  card.sent.clear();
  card.requestOutput(1, false);
  check(waitFor([&] { return card.sent.count("2-") >= 2; }, 4000) && card.offPending() && card.outputOn(1)
          && card.state(1).relay.state == SetState::Failed,
        "an off not confirmed: again, and an error: " + card.sent.join(' '));
  card.answer(1, false);
  check(!card.offPending() && !card.outputOn(1) && card.state(1).relay.state == SetState::Confirmed, "off at last");
  card.silent = false;

  // ALL OFF: all but the exempted one; everyOne (the emergency off): that too
  for (int ch = 0; ch < 3; ++ch)
    card.requestOutput(ch, true);
  card.setSettings(1, { {}, "Fan", true });
  card.setArmed(true);
  card.allOff();
  check(!card.outputOn(0) && card.outputOn(1) && !card.outputOn(2) && !card.armed(), "ALL OFF, the fan stays, ARM off");
  check(card.requestOutput(1, false) && !card.outputOn(1) && card.requestOutput(1, true), "by hand it goes off");
  card.allOff(true);
  check(!card.outputOn(1), "every one: the fan too");

  // names and settings there and back; the question before on
  check(card.name(0) == "R1" && card.name(1) == "Fan", "its own name, the user's");
  const QJsonObject stored = card.settingsJson();
  TestCard again;
  again.setSettingsJson(stored);
  check(again.settings(1).name == "Fan" && again.settings(1).stays && !again.settings(0).stays && again.name(0) == "R1",
        "stored: " + QString::fromUtf8(QJsonDocument(stored).toJson(QJsonDocument::Compact)));
  check(card.confirmOutputOn(), "a real card asks");
  // one relay not asked for (a lamp): stored, the others still asked
  RelayCard::ChannelSettings lamp = card.settings(2);
  lamp.ask = false;
  card.setSettings(2, lamp);
  check(card.asksBeforeOn(0) && !card.asksBeforeOn(2), "relay 3 is not asked for, relay 1 is");
  TestCard third;
  third.setSettingsJson(card.settingsJson());
  check(!third.settings(2).ask && third.settings(0).ask, "not asked: stored");
  card.setArmed(true);
  card.setConfirm(false);
  check(!card.confirmOutputOn() && !card.armed() && !card.asksBeforeOn(0), "unless told not to, ARM off with it");

  // a connection lost: nobody knows
  card.requestOutput(0, true);
  card.connected(false);
  check(!card.state(0).known() && !card.requestOutput(0, true), "not connected: not known, nothing sent");
  card.connected(true);
  card.answer(0, true);
  check(card.state(0).known() && card.outputOn(0), "connected again and read");
}

void testSimulated()
{
  check(DeviceType::id(DeviceType::Relay) == "relay" && DeviceType::fromId("relay") == DeviceType::Relay
          && DeviceType::id(DeviceType::Generic) == "generic" && DeviceType::ofNodeModel("QtDMM Relay card") == DeviceType::Relay,
        "device type relay");
  SimRelayNode node;
  RelayCard *card = node.relayCard();
  check(card && node.outputDevice() == card && node.count() == 4 && !card->confirmOutputOn() && card->state(3).known(), "four relays, off, no question");
  card->requestOutput(2, true);
  const LogicNode::Values values = node.evaluate({});
  check(values.size() == 4 && values[0] == 0.0 && values[2] == 1.0 && node.outputs()[2].name == "R3", "its values");
  card->setSettings(2, { {}, "Pump", false });
  RelayCard::ChannelSettings hidden;
  hidden.shown = false;
  card->setSettings(0, hidden);
  check(node.outputs().size() == 3 && node.outputs()[1].name == "Pump" && node.evaluate({})[1] == 1.0, "named, the hidden one gone");
  node.setCount(8);
  check(node.count() == 8 && card->outputOn(2) && card->state(7).known() && !card->outputOn(7), "more: those there stay as they are");
  node.setCount(99);
  check(node.count() == SimRelayNode::kMaxCount, "20 at most");
  node.setCount(5);

  const std::unique_ptr<LogicNode> back = LogicNode::fromJsonText(node.toJsonText());
  check(back && back->relayCard() && back->relayCard()->channelCount() == 5 && back->relayCard()->name(2) == "Pump"
          && !back->relayCard()->outputOn(2) && back->outputs().size() == 4,
        "stored and back, every relay off: " + node.toJsonText());
  check(!back->relayCard()->confirm(), "a simulation asks nothing at first");
  card->setConfirm(true);
  const std::unique_ptr<LogicNode> asks = LogicNode::fromJsonText(node.toJsonText());
  check(asks && asks->relayCard()->confirm() && asks->relayCard()->asksBeforeOn(0), "asked to ask: stored");
}

void testSession()
{
  QTemporaryDir dir;
  DeviceLibrary lib(dir.path());
  const QString relays = lib.add("Relays", { { "DMM/model", "QtDMM Relay card" }, { "Node/json", SimRelayNode().toJsonText() } });
  const QString sim = lib.add("Meter", { { "DMM/model", "QtDMM Simulated meter" }, { "Port settings/device", "calc V/DC 1" } });
  DeviceSession session;
  session.setInstanceId("test");
  session.setConfigDir(dir.path());
  MeterController *dev = session.open(relays);
  MeterController *meter = session.open(sim);
  OutputDevice *card = NodeRunner::outputsOf(dev);
  check(card && meter && !NodeRunner::outputsOf(meter) && !NodeRunner::outputsOf(nullptr) && OutputRegistry::instance().count() == 1,
        "open: a device with outputs");
  if (!card || !meter)
    return;
  Alarm on;
  on.name = "on";
  on.condition = Alarm::Above;
  on.a = 0.5;
  on.output = Alarm::OutputOn;
  on.outputDevice = "device:" + relays;
  on.outputChannel = 1;
  meter->setAlarms({ on });
  check(waitFor([&] { return card->outputOn(1); }, 8000) && !card->outputOn(0), "an alarm switches relay 2 on");
  check(waitFor([&] { return dev->lastReading(1).value == 1; }, 4000), "and its value is 1");
  // exempted from ALL OFF, but not from the emergency off
  auto *relayCard = qobject_cast<RelayCard *>(card);
  RelayCard::ChannelSettings stays = relayCard->settings(1);
  stays.stays = true;
  relayCard->setSettings(1, stays);
  OutputRegistry::instance().allOff();
  check(!card->outputOn(1), "the emergency off reaches it, exempted from ALL OFF or not");

  // locked since the emergency off: an alarm switches nothing on, but off
  ScpiServer *scpi = session.host()->scpi();
  QStringList said;
  QObject::connect(&session, &DeviceSession::error, [&said](const QString &text) { said << text; });
  scpi->lockRemote();
  on.name = "locked";
  meter->setAlarms({ on });
  check(waitFor([&] { return said.join(' ').contains("locked since the emergency off"); }, 8000) && !card->outputOn(1),
        "locked: the alarm does not switch on and says so: " + said.join(" | "));
  card->requestOutput(1, true);
  check(card->outputOn(1), "locked: a person switches it on");
  Alarm off = on;
  off.name = "off";
  off.output = Alarm::OutputOff;
  meter->setAlarms({ off });
  check(waitFor([&] { return !card->outputOn(1); }, 8000), "locked: the alarm switches off");
  check(card->heldOffBy(1).contains("off"), "and holds it: " + card->heldOffBy(1));
  scpi->unlockRemote();
  scpi->setOutputControl(true);
  const ScpiEndpoint remote = scpi->endpoint();
  const auto ask = [&remote](const QByteArray &line) { return QString::fromUtf8(remote.run(line, 7).join()).trimmed(); };
  ask("*CLS");
  ask("ROUT:CLOS (@1,2)");
  check(ask("SYST:ERR?").startsWith("-203,") && !card->outputOn(0) && !card->outputOn(1), "held: closed neither by SCPI, nor the one before it");
  ask("ROUT:CLOS (@1)");
  check(card->outputOn(0), "another relay is not held");
  on.name = "again";
  meter->setAlarms({ on });
  check(waitFor([&] { return card->outputOn(1); }, 8000) && card->heldOffBy(1).isEmpty(), "another alarm may switch it on");
  meter->setAlarms({});
  session.close(relays);
  check(OutputRegistry::instance().count() == 0, "closed: no device with outputs");
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  testCard();
  testSimulated();
  testSession();
  if (failed == 0)
    qInfo() << "All relay card tests passed.";
  return failed == 0 ? 0 : 1;
}
