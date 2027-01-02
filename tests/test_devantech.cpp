// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Devantech ETH relay cards (DecoderDevantech, MeterRelayCard) against
// a card made here on a local TCP port: the model by the module info, a
// relay switched and confirmed by the read of the outputs, one switched on
// the card itself, a refusal, a card that wants a password, the emergency
// off, the connection lost; the models' outputs, the login, the settings
// of the relays with the device's entry, the network address.

#include <QApplication>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTemporaryDir>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "device/decoders/devantech.h"
#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "service/meterrelaycard.h"
#include "service/metercontroller.h"
#include "ui/netaddressedit.h"
#include "outputready.h"
#include "testutil.h"

namespace
{
using SetState = RelayCard::SetState;

/// A Devantech card on a local port: the commands of the ETH008 page.
class FakeCard
{
public:
  explicit FakeCard(int id = 19) : id(id)
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      ++connections;
      m_client = client;
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client]
      {
        const QByteArray request = client->readAll();
        const QByteArray answer = ignore ? QByteArray() : take(request);
        if (!answer.isEmpty() && !mute)
          client->write(answer);
      });
    });
  }
  QString port() const { return QString("TCP 127.0.0.1:%1").arg(m_server.serverPort()); }
  void drop()
  {
    if (m_client)
      m_client->abort();
  }

  int     id;
  quint32 outputs = 0;
  quint32 inputs = 0;
  QString password;      ///< empty: none
  bool    refuse = false;
  bool    refuseAll = false;    ///< only the command for all outputs
  bool    mute = false;
  int     connections = 0;
  bool    ignore = false;       ///< nothing is done either
  bool    loggedIn = false;
  QList<QByteArray> commands;   ///< relay commands as hex

private:
  QByteArray take(const QByteArray &r)
  {
    const quint8 c = quint8(r.at(0));
    const DecoderDevantech::Model *m = DecoderDevantech::modelOf(id);
    auto byte = [](int v) { return QByteArray(1, char(v)); };
    switch (c)
    {
      case 0x10: return byte(id) + byte(2) + byte(4);
      case 0x7A: return byte(password.isEmpty() ? 255 : loggedIn ? 30 : 0);
      case 0x79:
        loggedIn = r.mid(1) == password.toLatin1();
        return byte(loggedIn ? 1 : 2);
      case 0x20:
      case 0x21:
      {
        commands << r.toHex(' ');
        if (refuse || (!password.isEmpty() && !loggedIn) || r.size() != 3)
          return byte(1);
        const quint32 bit = 1u << (quint8(r.at(1)) - 1);
        outputs = c == 0x20 ? outputs | bit : outputs & ~bit;
        return byte(0);
      }
      case 0x23:
      {
        commands << r.toHex(' ');
        if (refuse || refuseAll || (!password.isEmpty() && !loggedIn) || r.size() != 1 + m->outputBytes)
          return byte(1);
        outputs = 0;
        for (int i = 0; i < m->outputBytes; ++i)
          outputs |= quint32(quint8(r.at(1 + i))) << (8 * i);
        return byte(0);
      }
      case 0x24:
      {
        QByteArray out;
        for (int i = 0; i < m->outputBytes; ++i)
          out += byte((outputs >> (8 * i)) & 0xFF);
        return out;
      }
      case 0x25:
      {
        QByteArray in;
        for (int i = m->inputBytes - 1; i >= 0; --i)
          in += byte((inputs >> (8 * i)) & 0xFF);
        return in;
      }
      case 0x32: return byte(0x03) + byte(0xE8);   // 1000
      default: return QByteArray();
    }
  }

  QTcpServer m_server;
  QPointer<QTcpSocket> m_client;
};

void configure(MeterController &ctl, const FakeCard &card, const char *model = "Devantech ETH008 *",
               const char *password = "")
{
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", model }, { "DMM/data-format", "DevantechEth" },
                                       { "Port settings/device", card.port() }, { "Port settings/password", password } }));
}

void testModels()
{
  const DecoderDevantech::Model *eth484 = DecoderDevantech::modelNamed("Devantech ETH484 *");
  check(eth484 && eth484->outputBits() == QList<int>({ 0, 1, 2, 3, 8, 9, 10, 11, 12, 13, 14, 15 }),
        "ETH484: relays 1-4, outputs 9-16");
  check(DecoderDevantech::modelNamed("ETH8020")->outputBits().size() == 20 && DecoderDevantech::modelOf(52)
          && !DecoderDevantech::modelNamed("ETH999"),
        "the models by name and id");
  check(DecoderDevantech::relayRequest(2, true).toHex(' ') == "20 03 00" && DecoderDevantech::relayRequest(0, false).toHex(' ') == "21 01 00",
        "relay 3 on, relay 1 off, for good");

  // the login: asked when the card is locked, every 20 s, the password as it is
  DecoderDevantech d(FrameFormat::DevantechEth);
  d.setModel("Devantech ETH008 *");
  d.setPassword("apple");
  check(d.pollRequest().toHex() == "10", "first: who it is");
  d.decode(QByteArray::fromHex("130204"), 0);
  check(d.pollRequest().toHex() == "7a", "then: a password?");
  d.decode(QByteArray::fromHex("00"), 0);
  check(d.pollRequest() == QByteArray("\x79" "apple"), "locked: the login");
  d.decode(QByteArray::fromHex("01"), 0);
  check(d.pollRequest().toHex() == "24", "then the outputs");
  QList<quint32> states;
  QObject::connect(&d, &DecoderDevantech::relayStates, &d, [&states](quint32 bits) { states << bits; });
  const auto reading = d.decode(QByteArray::fromHex("05"), 0);
  check(!d.repeated(), "a reading is one");
  check(states == QList<quint32>({ 5 }) && reading && reading->channels.size() == 8 && reading->channels[2].dval == 1
          && reading->channels[1].dval == 0,
        "outputs 1 and 3 on: values 1 0 1 0 ...");
  check(!d.decode(QByteArray::fromHex("05"), 0) && d.outOfStep(), "an answer not asked for: out of step");
  check(!d.repeated(), "and that is an error");
  check(d.pollRequest().isEmpty() && states.size() == 1, "nothing asked until connected anew");
  d.connectionClosed();
  check(!d.outOfStep(), "a new connection: in step");
  d.pollRequest();
  d.decode(QByteArray::fromHex("130204"), 0);
  d.pollRequest();
  d.decode(QByteArray::fromHex("ff"), 0);
  d.queueRelay(4, true);
  d.queueRelay(4, false);
  check(d.pollRequest().toHex(' ') == "21 05 00" && d.pollRequest().toHex() == "24", "the newer request for a relay replaces one not sent");

  // all off: one command only while no other output is on or was sent on
  check(DecoderDevantech::allOffRequest(*DecoderDevantech::modelNamed("ETH8020")).toHex() == "23000000", "ETH8020: three bytes of outputs");
  DecoderDevantech off(FrameFormat::DevantechEth);
  off.setModel("Devantech ETH008 *");
  off.queueOff(0, true);
  off.queueOff(1, true);
  check(off.urgentRequest().toHex(' ') == "21 01 00", "the other outputs not read yet: one by one");
  off.connectionClosed();
  auto answer = [&off](const char *question, const char *hex)
  {
    check(off.pollRequest().toHex() == question, QString("asks %1").arg(question));
    off.decode(QByteArray::fromHex(hex), 0);
  };
  answer("10", "130204");
  answer("7a", "ff");
  answer("24", "03");
  off.queueRelay(6, true);
  check(off.pollRequest().toHex(' ') == "20 07 00", "R7 on: sent");
  off.queueOff(0, false);
  off.queueOff(1, false);
  check(off.urgentRequest().toHex(' ') == "21 01 00", "R7 may be on: one by one");
  check(!off.decode(QByteArray::fromHex("0000"), 0) && off.repeated(), "\"done\" alone: no reading, and no error (E1)");   // both done
  answer("24", "02");                           // R7 did not go on
  off.queueOff(2, false);
  check(off.urgentRequest().toHex() == "2300", "none other on: all at once");
  QList<int> refused;
  QObject::connect(&off, &DecoderDevantech::relayRefused, &off, [&refused](int bit) { refused << bit; });
  off.decode(QByteArray::fromHex("01"), 0);
  check(refused == QList<int>({ 1, 2 }), "refused: for those it was sent for");
  answer("24", "02");
  off.queueOff(3, false);
  off.queueOff(4, false);
  check(off.urgentRequest().toHex(' ') == "21 04 00", "another left on by it: one by one");

  // a read under way when the off goes is no confirmation of it
  DecoderDevantech race(FrameFormat::DevantechEth);
  race.setModel("Devantech ETH008 *");
  QList<std::pair<quint32, quint32>> told;
  QObject::connect(&race, &RelayDecoder::relayStates, &race, [&told](quint32 bits, quint32 settled) { told << std::pair { bits, settled & 0xffu }; });
  race.pollRequest();
  race.decode(QByteArray::fromHex("130204"), 0);
  race.pollRequest();
  race.decode(QByteArray::fromHex("ff"), 0);
  check(race.pollRequest().toHex() == "24", "the outputs asked");
  race.queueOff(0, true);
  check(race.urgentRequest().toHex(' ') == "21 01 00", "then the off");
  race.decode(QByteArray::fromHex("00"), 0);   // of the read
  check(told.size() == 1 && told[0].second == 0xfe, "the read before the off says nothing of relay 1");
  race.decode(QByteArray::fromHex("00"), 0);   // of the off
  check(race.pollRequest().toHex() == "24", "read again");
  race.queueRelay(3, true);
  race.decode(QByteArray::fromHex("00"), 0);
  check(told.size() == 2 && told[1].second == 0xf7, "relay 1 is off now; relay 4 asked meanwhile is open");

  // ETH8020: 20 outputs, inputs 4 bytes big endian; values at most 16
  DecoderDevantech big(FrameFormat::DevantechEth);
  big.setModel("Devantech ETH8020 *");
  big.pollRequest();
  big.decode(QByteArray::fromHex("150101"), 0);
  big.pollRequest();
  big.decode(QByteArray::fromHex("ff"), 0);
  check(big.pollRequest().toHex() == "24", "ETH8020: the outputs");
  const auto many = big.decode(QByteArray::fromHex("010008"), 0);   // relays 1 and 20
  check(many && many->channels.size() == 16 && many->channels[0].dval == 1, "16 values at most, the relays first");
  check(big.pollRequest().toHex() == "25", "then the digital inputs");

  // the card says it is an ETH484 although an ETH008 was chosen: its widths
  DecoderDevantech other(FrameFormat::DevantechEth);
  other.setModel("Devantech ETH008 *");
  QList<quint32> got;
  QObject::connect(&other, &DecoderDevantech::relayStates, &other, [&got](quint32 bits) { got << bits; });
  other.pollRequest();
  other.decode(QByteArray::fromHex("140101"), 0);
  other.pollRequest();
  other.decode(QByteArray::fromHex("ff"), 0);
  other.pollRequest();
  const std::optional<DmmDecoder::DmmResponse> wider = other.decode(QByteArray::fromHex("1101"), 0);
  check(wider && got == QList<quint32>({ 0x101 }),
        "the card's model counts: 2 bytes of outputs, bit 5 is none: " + QString::number(got.value(0), 16));
  // R31-02: what the card is, and its relay the model chosen has not
  check(wider && wider->error.contains("Relay 9.") && wider->error.contains("ETH484"),
        "a larger card: told, and its relay on: " + (wider ? wider->error : QString()));
  // an answer that does not fit: anew, the questions left are not read
  // into the next answers
  other.queueOff(0, false);
  check(other.urgentRequest().toHex(' ') == "21 01 00" && other.pollRequest().toHex() == "24",
        "an off, then the read that confirms it");
  check(!other.decode(QByteArray::fromHex("0011"), 0), "one byte short for both: does not fit");
  check(other.outOfStep() && other.pollRequest().isEmpty(), "out of step: nothing asked");
  check(!other.decode(QByteArray::fromHex("0081"), 0) && got.size() == 1, "and nothing read as the outputs");

  // an answer a second late (a WLAN that stalls) is still that question's:
  // the "done" of the off behind it is no read of the outputs
  DecoderDevantech late(FrameFormat::DevantechEth);
  late.setModel("Devantech ETH008 *");
  QList<quint32> read;
  QList<int> refusedLate;
  QObject::connect(&late, &DecoderDevantech::relayStates, &late, [&read](quint32 bits) { read << bits; });
  QObject::connect(&late, &DecoderDevantech::relayRefused, &late, [&refusedLate](int bit) { refusedLate << bit; });
  late.pollRequest();
  late.decode(QByteArray::fromHex("130204"), 0);
  late.pollRequest();
  late.decode(QByteArray::fromHex("ff"), 0);
  check(late.pollRequest().toHex() == "24", "the outputs asked");
  QThread::msleep(1200);
  late.queueOff(0, true);
  check(late.urgentRequest().toHex(' ') == "21 01 00", "an off goes while the answer is late");
  check(late.pollRequest().isEmpty() && !late.outOfStep(), "but no further question");
  late.decode(QByteArray::fromHex("03"), 0);
  check(read == QList<quint32>({ 3 }) && refusedLate.isEmpty(), "the late answer: outputs 1 and 2 on");
  check(late.pollRequest().toHex() == "24", "the read that confirms the off");
  late.decode(QByteArray::fromHex("00"), 0);
  check(read.size() == 1, "the off is done: no read of the outputs");
  late.decode(QByteArray::fromHex("02"), 0);
  check(read == QList<quint32>({ 3, 2 }), "then the outputs: only 2 on");
}

void testCard()
{
  FakeCard card;
  MeterController ctl;
  configure(ctl, card);
  RelayCard *relays = ctl.relayCard();
  check(relays && ctl.outputDevice() == relays && relays->channelCount() == 8 && relays->confirmOutputOn(),
        "a relay card, 8 relays, asking before on");
  if (!relays)
    return;
  check(relays->ownName(0) == "R1" && !relays->state(0).known(), "R1 .. R8, not known before the first read");
  check(ctl.dmm()->open() && waitFor([&] { return relays->state(7).known() && outputReady(relays, 7); }, 8000),
        "connected: every relay read");
  check(card.commands.isEmpty() && !relays->outputOn(2), "nothing switched by connecting");
  check(static_cast<MeterRelayCard *>(relays)->identity() == "ETH008, hardware 2, firmware 4", "the card's module info");

  // on: sent, confirmed by the next read; the value follows
  relays->requestOutput(2, true);
  check(relays->state(2).relay.state == SetState::Pending, "on: sent, not confirmed yet");
  check(waitFor([&] { return relays->outputOn(2) && relays->state(2).relay.state == SetState::Confirmed; }, 4000)
          && card.commands.last() == "20 03 00",
        "relay 3 on: 20 03 00, confirmed");
  check(waitFor([&] { return ctl.lastReading(2).value == 1 && ctl.lastReading(0).value == 0; }, 4000), "its value is 1");

  // switched on the card itself: shown with the next read
  card.outputs |= 1u << 5;
  check(waitFor([&] { return relays->outputOn(5); }, 4000), "switched on the card: R6 on");

  // refused: failed, with the reason
  card.refuse = true;
  relays->requestOutput(0, true);
  check(waitFor([&] { return relays->state(0).relay.state == SetState::Failed; }, 4000)
          && relays->state(0).relay.error.contains("refused") && !relays->outputOn(0),
        "refused: R1 failed, why: " + relays->state(0).relay.error);
  card.refuse = false;

  // the emergency off: every relay with one command, what failed before is over
  card.commands.clear();
  OutputRegistry::instance().allOff();
  check(relays->state(2).relay.state == SetState::Pending, "an off shows as sent");
  check(waitFor([&] { return !relays->outputOn(2) && !relays->outputOn(5) && !relays->offPending(); }, 4000)
          && card.outputs == 0 && card.commands == QList<QByteArray>({ "23 00" }),
        "the emergency off: all off with one command: " + card.commands.join(", "));
  check(relays->state(0).relay.state == SetState::Confirmed && relays->state(0).relay.error.isEmpty(),
        "and the refusal of R1 is gone");

  // the command for all refused: relay after relay
  card.outputs = 0x03;
  check(waitFor([&] { return relays->outputOn(0) && relays->outputOn(1); }, 4000), "two on");
  card.commands.clear();
  card.refuseAll = true;
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return card.outputs == 0 && !relays->offPending(); }, 8000) && card.commands.count("23 00") == 1
          && card.commands.contains("21 01 00") && card.commands.contains("21 02 00"),
        "refused for all: one by one: " + card.commands.join(", "));
  card.refuseAll = false;

  // a hidden relay that is on goes off too (R31-01)
  RelayCard::ChannelSettings fan = relays->settings(7);
  fan.shown = false;
  relays->setSettings(7, fan);
  card.outputs = 0x81;
  check(waitFor([&] { return relays->outputOn(0) && relays->outputOn(7); }, 4000), "R1 and the hidden R8 on");
  card.commands.clear();
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return !relays->outputOn(0) && !relays->outputOn(7) && !relays->offPending(); }, 8000)
          && card.outputs == 0 && card.commands.contains("23 00"),
        "a hidden relay on: off with the others: " + card.commands.join(", "));
  fan.shown = true;
  relays->setSettings(7, fan);
  card.outputs = 0;

  // a state that does not count for a relay yet leaves its off waiting
  card.outputs = 0x01;
  check(waitFor([&] { return relays->outputOn(0); }, 4000), "R1 on");
  card.mute = card.ignore = true;
  relays->switchOff(0);
  Q_EMIT ctl.dmm()->relayStates(0, 0xfe);
  check(relays->offPending() && relays->outputOn(0), "a read from before the off: not confirmed");
  Q_EMIT ctl.dmm()->relayStates(0, 0xff);
  check(!relays->offPending() && !relays->outputOn(0), "one after it: confirmed");
  card.mute = card.ignore = false;
  card.outputs = 0;

  // a card that wants its password, set in the device's settings
  card.password = "apple";
  ctl.dmm()->close();
  configure(ctl, card, "Devantech ETH008 *", "apple");
  relays = ctl.relayCard();
  check(ctl.dmm()->open() && waitFor([&] { return relays->state(0).known() && card.loggedIn && outputReady(relays, 1); }, 8000), "logged in with the password");
  relays->setArmed(true);
  relays->requestOutput(1, true);
  check(waitFor([&] { return relays->outputOn(1); }, 4000), "and the relay switches");
  ctl.dmm()->close();
  card.outputs = 0;
  card.loggedIn = false;
  configure(ctl, card, "Devantech ETH008 *", "pear");
  relays = ctl.relayCard();
  check(ctl.dmm()->open() && waitFor([&] { return relays->state(0).known() && outputReady(relays, 1); }, 8000), "a wrong password: read all the same");
  relays->setArmed(true);
  relays->requestOutput(1, true);
  check(waitFor([&] { return relays->state(1).relay.state == SetState::Failed; }, 4000)
          && relays->state(1).relay.error.contains("refused the password"),
        "but not switched: " + relays->state(1).relay.error);
  ctl.dmm()->close();
  configure(ctl, card);
  relays = ctl.relayCard();

  // a card that wants a password QtDMM does not have: refused, and why
  card.password = "apple";
  ctl.dmm()->close();
  check(ctl.dmm()->open() && waitFor([&] { return relays->state(0).known() && outputReady(relays, 1); }, 8000), "connected again");
  relays->setArmed(true);
  relays->requestOutput(1, true);
  check(waitFor([&] { return relays->state(1).relay.state == SetState::Failed; }, 4000)
          && relays->state(1).relay.error.contains("password"),
        "a card with a password: " + relays->state(1).relay.error);
  card.password.clear();

  // the card says nothing any more while the emergency off runs: connected
  // anew, and the off goes then
  ctl.dmm()->close();
  configure(ctl, card);
  relays = ctl.relayCard();
  card.outputs = 0x01;
  check(ctl.dmm()->open() && waitFor([&] { return relays->outputOn(0); }, 8000), "R1 on");
  const int before = card.connections;
  card.mute = true;
  card.ignore = true;
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return card.connections > before; }, 9000), "no answer: a new connection");
  check(relays->offPending() && card.outputs == 1, "the off still waits");
  card.mute = card.ignore = false;
  check(waitFor([&] { return card.outputs == 0 && !relays->offPending(); }, 9000), "and is done once the card answers");

  // the connection lost: not known
  card.mute = true;
  card.drop();
  check(waitFor([&] { return !relays->state(0).connected || !relays->state(0).known(); }, 10000), "lost: not known any more");
  ctl.dmm()->close();
}

// R31-02: an ETH008 set up as ETH002; R5 (no channel here) on from its web
// page goes off with the emergency off, and the reading says what it is
void testLargerCard()
{
  FakeCard card;
  MeterController ctl;
  configure(ctl, card, "Devantech ETH002 *");
  RelayCard *relays = ctl.relayCard();
  check(relays && relays->channelCount() == 2, "ETH002 chosen: 2 relays");
  if (!relays)
    return;
  card.outputs = 0x11;
  check(ctl.dmm()->open() && waitFor([&] { return relays->outputOn(0); }, 8000), "R1 on, R5 on the card");
  card.commands.clear();
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return card.outputs == 0 && !relays->offPending(); }, 8000)
          && card.commands == QList<QByteArray>({ "23 00" }),
        "the emergency off: R5 off too: " + card.commands.join(", "));
  // R31-04: R2 hidden and off, so one off only: still the command for all
  RelayCard::ChannelSettings two = relays->settings(1);
  two.shown = false;
  relays->setSettings(1, two);
  card.outputs = 0x11;
  check(waitFor([&] { return relays->outputOn(0); }, 4000), "R1 on again, R5 too");
  card.commands.clear();
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return card.outputs == 0 && !relays->offPending(); }, 8000) && card.commands.contains("23 00"),
        "one off only: R5 off too: " + card.commands.join(", "));
  ctl.dmm()->close();
}

void testEth484()
{
  FakeCard card(20);
  MeterController ctl;
  configure(ctl, card, "Devantech ETH484 *");
  RelayCard *relays = ctl.relayCard();
  check(relays && relays->channelCount() == 12 && relays->ownName(4) == "R9", "ETH484: 12 outputs, the fifth is R9");
  if (!relays)
    return;
  card.inputs = 0x0081;
  check(ctl.dmm()->open() && waitFor([&] { return relays->state(4).known() && outputReady(relays, 4); }, 8000), "connected");
  relays->setArmed(true);
  relays->requestOutput(4, true);
  check(waitFor([&] { return relays->outputOn(4); }, 4000) && card.commands.last() == "20 09 00" && card.outputs == 0x100,
        "R9 on: 20 09 00, bit 9");
  // values: 12 outputs, then the first 4 digital inputs
  check(waitFor([&] { return ctl.lastReading(12).value == 1 && ctl.lastReading(13).value == 0; }, 6000), "input 1 is a value");
  ctl.dmm()->close();
}

void testSettings()
{
  // the names with the entry: from it to the card, from the card to it
  FakeCard card;
  MeterController ctl;
  configure(ctl, card);
  QJsonObject stored;
  QObject::connect(&ctl, &MeterController::relaySettingsChanged, &ctl, [&stored](const QJsonObject &s) { stored = s; });
  const QJsonObject pump = QJsonDocument::fromJson(R"({"channels":[{"name":"Pump"},{"name":"Fan","stays":true}]})").object();
  ctl.setRelaySettings(pump);
  check(ctl.relayCard()->name(0) == "Pump" && ctl.relayCard()->settings(1).stays && stored.isEmpty(),
        "from the entry: named, not written back");
  RelayCard::ChannelSettings lamp = ctl.relayCard()->settings(3);
  lamp.name = "Lamp";
  ctl.relayCard()->setSettings(3, lamp);
  check(stored.value("channels").toArray().at(3).toObject().value("name") == "Lamp", "renamed: for the entry");
  configure(ctl, card, "Devantech ETH002 *");
  check(ctl.relayCard()->channelCount() == 2 && ctl.relayCard()->name(0) == "Pump", "another model: the names stay");

  QTemporaryDir dir;
  DeviceLibrary lib(dir.path());
  const QString id = lib.add("Relays", { { "DMM/model", "Devantech ETH008 *" }, { "Port settings/device", card.port() } });
  check(lib.setOutputs(id, "{\"channels\":[]}") && lib.find(id)->outputs == "{\"channels\":[]}", "stored with the entry");
  lib.update(id, { { "DMM/model", "Devantech ETH002 *" }, { "Port settings/device", card.port() } });
  check(lib.find(id)->outputs == "{\"channels\":[]}" && !lib.find(id)->keys.contains("Outputs/settings"), "kept by update(), not a meter key");
  QVariantMap keys { { "DMM/model", "Devantech ETH002 *" }, { "Port settings/device", card.port() }, { "Port settings/password", "apple" } };
  lib.update(id, keys);
  check(lib.find(id)->keys.value("Port settings/password") == "apple", "the card's password with the entry");
  keys["Port settings/device"] = "SERIAL /dev/ttyUSB0";
  check(!DeviceLibrary::entryKeys(keys).contains("Port settings/password"), "but not with a device on a cable");
  const QString copy = lib.duplicate(id);
  check(lib.find(copy)->outputs == "{\"channels\":[]}", "and by a copy");
}

void testAddress()
{
  NetAddressEdit edit;
  edit.setEntry("TCP 192.168.0.200:17494");
  check(edit.way() == NetAddressEdit::RawTcp && edit.entry() == "TCP 192.168.0.200:17494", "TCP host:port there and back");
  check(NetAddressEdit::isNetEntry("TCP 10.0.0.1:17494") && !NetAddressEdit::isNetEntry("SERIAL /dev/ttyUSB0"), "a network entry");
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testModels();
  testCard();
  testEth484();
  testLargerCard();
  testSettings();
  testAddress();
  if (failed == 0)
    qInfo() << "All Devantech tests passed.";
  else
    qWarning() << failed << "Devantech test(s) failed.";
  return failed == 0 ? 0 : 1;
}
