// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// dcttech USB relay cards (DecoderDcttech, HidRelayDevice, MeterRelayCard)
// against cards made here in place of hidapi: found by the serial number
// and never another card, relays switched and read back, the emergency off
// in one request, a card unplugged and plugged into another port, the
// wrong model, the place in My devices.

#include <QApplication>
#include <QMutex>

#include <algorithm>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "device/decoders/dcttech.h"
#include "device/discovery/discovery.h"
#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "device/transports/hidrelay.h"
#include "service/metercontroller.h"
#include "service/meterrelaycard.h"
#include "outputready.h"
#include "testutil.h"

namespace
{
using SetState = RelayCard::SetState;
using Card = HidRelayDevice::Card;
using Choice = HidRelayDevice::Choice;

/// What is plugged in; the transfers come from the device's thread.
struct FakeCard
{
  Card card;
  quint8 relays = 0;
  bool gone = false;
  QList<QByteArray> sent;
};
QMutex g_mutex;
QList<std::shared_ptr<FakeCard>> g_cards;

/// What the worker thread writes, read under g_mutex (R32 N1).
quint8 relaysOf(const FakeCard &card)
{
  const QMutexLocker lock(&g_mutex);
  return card.relays;
}
QList<QByteArray> sentTo(const FakeCard &card)
{
  const QMutexLocker lock(&g_mutex);
  return card.sent;
}
void clearSent(FakeCard &card)
{
  const QMutexLocker lock(&g_mutex);
  card.sent.clear();
}

class FakeHandle final : public HidRelayDevice::Handle
{
public:
  explicit FakeHandle(std::shared_ptr<FakeCard> card) : m_card(std::move(card)) {}
  bool send(const QByteArray &report) override
  {
    const QMutexLocker lock(&g_mutex);
    if (m_card->gone || report.size() != 8)
      return false;
    m_card->sent << report.first(2).toHex(' ');
    const quint8 bit = quint8(1u << (report[1] - 1));
    if (quint8(report[0]) == 0xff)
      m_card->relays |= bit;
    else if (quint8(report[0]) == 0xfd)
      m_card->relays &= quint8(~bit);
    return true;
  }
  QByteArray read() override
  {
    const QMutexLocker lock(&g_mutex);
    if (m_card->gone)
      return QByteArray();
    return m_card->card.serial.toLatin1() + QByteArray(2, char(0)) + QByteArray(1, char(m_card->relays));
  }
  QString error() const override { return QStringLiteral("No such device"); }

private:
  std::shared_ptr<FakeCard> m_card;
};

std::shared_ptr<FakeCard> plug(const QString &path, const QString &serial, const QString &product = "USBRelay4")
{
  auto card = std::make_shared<FakeCard>();
  card->card = { path, product, serial };
  g_cards << card;
  return card;
}

void useFakes()
{
  HidRelayDevice::backend().cards = []
  {
    QList<Card> cards;
    for (const auto &c : std::as_const(g_cards))
      if (!c->gone)
        cards << c->card;
    return cards;
  };
  HidRelayDevice::backend().open = [](const QString &path, QString *error) -> std::unique_ptr<HidRelayDevice::Handle>
  {
    for (const auto &c : std::as_const(g_cards))
      if (!c->gone && c->card.path == path)
        return std::make_unique<FakeHandle>(c);
    *error = QStringLiteral("no access");
    return nullptr;
  };
}

QString same(const QString &path)
{
  return path;
}

void testDecoder()
{
  check(DecoderDcttech::relaysOf("dcttech USBRelay8 *") == 8 && DecoderDcttech::relaysOf("USBRelay2") == 2
          && DecoderDcttech::relaysOf("USBRelay") == 0 && DecoderDcttech::relaysOf("USBRelay16") == 0,
        "the relays by the name's number");
  DecoderDcttech d(FrameFormat::DcttechRelay);
  d.setModel("dcttech USBRelay4 *");
  check(d.outputBits() == QList<int>({ 0, 1, 2, 3 }) && d.pollRequest().toHex() == "00", "4 relays; the poll only reads");
  d.queueRelay(1, true);
  d.queueRelay(3, true);
  d.queueRelay(3, false);
  check(d.pollRequest().toHex() == "ff02000000000000fd04000000000000", "relay 2 on, 4 off: the newer request for a relay counts");
  check(d.pollRequest().toHex() == "00" && d.urgentRequest().isEmpty(), "sent once");
  d.queueRelay(0, true);
  d.queueOff(1, true);
  d.queueOff(3, true);
  check(d.urgentRequest().toHex() == "fd02000000000000fd04000000000000", "the offs together, relays 1 and 3 left alone");
  check(d.pollRequest().toHex() == "00", "what waited is dropped with them");
  d.queueRelay(0, true);
  d.queueOff(1, false);
  d.connectionClosed();
  check(d.urgentRequest().isEmpty() && d.pollRequest().toHex() == "00", "closed: nothing switches later");

  // a read under way when the off goes is no confirmation of it
  QList<quint32> settled;
  QObject::connect(&d, &RelayDecoder::relayStates, &d, [&settled](quint32, quint32 s) { settled << (s & 0x0f); });
  d.connectionClosed();
  d.pollRequest();
  d.queueOff(1, true);
  d.urgentRequest();
  const QByteArray off = QByteArray::fromHex("4f544845520000 00");
  d.decode(off, 0);
  d.decode(off, 0);
  check(settled == QList<quint32>({ 0x0d, 0x0f }), "the read before the off says nothing of relay 2, the next does");
  d.connectionClosed();

  QList<quint32> states;
  QStringList names;
  QObject::connect(&d, &RelayDecoder::relayStates, &d, [&states](quint32 bits) { states << bits; });
  d.setModel("dcttech USBRelay4 *");
  QObject::connect(&d, &RelayDecoder::identified, &d, [&names](const QString &name) { names << name; });
  const auto r = d.decode(QByteArray::fromHex("485552544d0000f5"), 0);
  check(r && r->channels.size() == 4 && r->channels[0].dval == 1 && r->channels[1].dval == 0 && r->channels[2].dval == 1
          && states == QList<quint32>({ 5 }),
        "state f5 of 4 relays: 1 0 1 0");
  d.decode(QByteArray::fromHex("485552544d000000"), 0);
  check(names == QStringList({ "USBRelay4, serial number HURTM" }), "who it is, once: " + names.join(" / "));
  check(!d.decode(QByteArray::fromHex("ff5552544d000001"), 0) && !d.decode("HURTM", 0) && states.size() == 2, "no state: nothing");
}

void testChoice()
{
  const Card a { "/dev/hidraw1", "USBRelay2", "AAAAA" };
  const Card b { "/dev/hidraw2", "USBRelay2", "BBBBB" };
  const Card b2 { "/dev/hidraw5", "USBRelay2", "BBBBB" };
  const Card silent { "/dev/hidraw7", "USBRelay2", "" };
  auto path = [](const Choice &c) { return c.result == Choice::Found ? c.card.path : QString(); };
  check(path(HidRelayDevice::choose("AAAAA /dev/hidraw1", { a, b }, same)) == a.path, "at its place");
  check(path(HidRelayDevice::choose("HIDRELAY BBBBB /dev/hidraw1", { a, b }, same)) == b.path,
        "another card at its path: the one with the serial number");
  check(HidRelayDevice::choose("AAAAA /dev/hidraw2", { b }, same).result == Choice::Gone, "never another card");
  check(HidRelayDevice::choose("BBBBB /dev/hidraw9", { b, b2 }, same).result == Choice::Ambiguous, "two of one number: not guessed");
  check(path(HidRelayDevice::choose("BBBBB /dev/hidraw5", { b, b2 }, same)) == b2.path, "but the one at its path");
  check(path(HidRelayDevice::choose("- /dev/hidraw2", { a, b }, same)) == b.path
          && HidRelayDevice::choose("- /dev/hidraw9", { a }, same).result == Choice::Gone,
        "no serial number known: by the path only");
  check(path(HidRelayDevice::choose("AAAAA /dev/hidraw7", { silent }, same)) == silent.path
          && path(HidRelayDevice::choose("AAAAA /dev/hidraw7", { silent, a }, same)) == a.path,
        "one that says nothing at the path: only when the number is nowhere else");
  const Card odd { "/dev/hidraw3", "USBRelay1", "A B%C" };
  check(HidRelayDevice::entryFor(odd) == "HIDRELAY A%20B%25C /dev/hidraw3" && HidRelayDevice::serialOf(HidRelayDevice::entryFor(odd)) == "A B%C",
        "a serial number with a space: " + HidRelayDevice::entryFor(odd));
  check(HidRelayDevice::entryFor(silent) == "HIDRELAY - /dev/hidraw7" && HidRelayDevice::serialOf("HIDRELAY - /dev/hidraw7").isEmpty(),
        "none: a dash");
}

void configure(MeterController &ctl, const QString &device, const char *model = "dcttech USBRelay4 *")
{
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", model }, { "DMM/data-format", "DcttechRelay" }, { "Port settings/device", device } }));
}

void testCard()
{
  g_cards.clear();
  const auto other = plug("/dev/hidraw1", "OTHER");
  const auto card = plug("/dev/hidraw2", "HURTM");
  card->relays = 0x08;
  MeterController ctl;
  configure(ctl, "HIDRELAY HURTM /dev/hidraw2");
  RelayCard *relays = ctl.relayCard();
  check(relays && relays->channelCount() == 4 && relays->ownName(3) == "R4" && relays->confirmOutputOn(), "4 relays on the front, asking before on");
  if (!relays)
    return;
  check(ctl.dmm()->open() && waitFor([&] { return relays->state(0).known() && relays->outputOn(3) && outputReady(relays); }, 4000), "connected: R4 is on already");
  check(sentTo(*card).isEmpty(), "nothing switched by connecting");
  check(static_cast<MeterRelayCard *>(relays)->identity() == "USBRelay4, serial number HURTM", "who it is");
  relays->setArmed(true);
  relays->requestOutput(0, true);
  relays->requestOutput(1, true);
  check(waitFor([&] { return relays->outputOn(0) && relays->outputOn(1) && relays->state(1).relay.state == SetState::Confirmed; }, 4000)
          && relaysOf(*card) == 0x0b,
        "R1 and R2 on, read back");
  check(waitFor([&] { return ctl.lastReading(0).value == 1 && ctl.lastReading(2).value == 0; }, 4000), "their values");

  // a hidden relay that is on goes too (R31-01), all in one request
  RelayCard::ChannelSettings fan = relays->settings(3);
  fan.shown = false;
  relays->setSettings(3, fan);
  clearSent(*card);
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return !relays->outputOn(0) && !relays->outputOn(1) && !relays->offPending(); }, 4000) && relaysOf(*card) == 0
          && sentTo(*card) == QList<QByteArray>({ "fd 01", "fd 02", "fd 03", "fd 04" }),
        "the emergency off: at once, the hidden one too: " + sentTo(*card).join(", "));

  // unplugged and into another port, where the other card was
  relays->setArmed(true);
  relays->requestOutput(2, true);
  check(waitFor([&] { return relays->outputOn(2); }, 4000), "R3 on");
  {
    const QMutexLocker lock(&g_mutex);
    card->gone = true;
  }
  check(waitFor([&] { return !relays->state(0).connected && !relays->state(2).known(); }, 4000), "unplugged: not known any more");
  other->card.path = "/dev/hidraw2";
  const auto again = plug("/dev/hidraw6", "HURTM");
  check(waitFor([&] { return relays->state(0).known() && outputReady(relays); }, 9000), "plugged into another port: found again");
  relays->setArmed(true);
  relays->requestOutput(0, true);
  check(waitFor([&] { return relays->outputOn(0); }, 4000) && again->relays == 0x01 && other->sent.isEmpty() && other->relays == 0,
        "the right card switches, the other one never did");
  ctl.dmm()->close();
}

void testRefused()
{
  g_cards.clear();
  plug("/dev/hidraw1", "OTHER");
  plug("/dev/hidraw3", "TWOOO", "USBRelay2");
  MeterController ctl;
  configure(ctl, "HIDRELAY HURTM /dev/hidraw1");
  check(!ctl.dmm()->open() && ctl.dmm()->errorString().contains("HURTM"), "another card at the path is not opened: " + ctl.dmm()->errorString());
  configure(ctl, "HIDRELAY TWOOO /dev/hidraw3", "dcttech USBRelay8 *");
  check(!ctl.dmm()->open() && ctl.dmm()->errorString().contains("USBRelay2"), "a card of 2 set up as one of 8: " + ctl.dmm()->errorString());
  configure(ctl, "HIDRELAY TWOOO /dev/hidraw3", "dcttech USBRelay2 *");
  check(ctl.dmm()->open() && ctl.relayCard()->channelCount() == 2, "with its own model it opens");
  ctl.dmm()->close();
}

void testFound()
{
  g_cards.clear();
  plug("/dev/hidraw4", "HURTM", "USBRelay8");
  QStringList ports;
  HidRelayDevice::availablePorts(ports);
  check(ports == QStringList({ "HIDRELAY HURTM /dev/hidraw4" }), "in the port list: " + ports.join(", "));
  UsbDiscoverer search;
  QList<Candidate> found;
  bool done = false;
  QObject::connect(&search, &Discoverer::found, &search, [&found](const Candidate &c) { found << c; });
  QObject::connect(&search, &Discoverer::finished, &search, [&done] { done = true; });
  search.start();
  waitFor([&] { return done; }, 5000);
  const auto card = std::find_if(found.cbegin(), found.cend(), [](const Candidate &c) { return c.key == "/dev/hidraw4" && c.title.contains("USBRelay8"); });
  check(card != found.cend() && card->models.size() == 4 && card->models.first() == "dcttech USBRelay8 *"
          && card->detail.contains("HURTM") && card->keys.value("Port settings/device") == "HIDRELAY HURTM /dev/hidraw4",
        "Add device: the card, its model first");

  auto place = [](const QString &device)
  { return DeviceLibrary::place({ { "DMM/model", "dcttech USBRelay8 *" }, { "Port settings/device", device } }); };
  check(place("HIDRELAY HURTM /dev/hidraw4") == place("HIDRELAY HURTM /dev/hidraw9")
          && place("HIDRELAY HURTM /dev/hidraw4") != place("HIDRELAY OTHER /dev/hidraw4")
          && place("HIDRELAY - /dev/hidraw4") != place("HIDRELAY - /dev/hidraw9"),
        "My devices: the same card by its serial number");
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  useFakes();
  testDecoder();
  testChoice();
  testCard();
  testRefused();
  testFound();
  if (failed == 0)
    qInfo() << "All dcttech tests passed.";
  else
    qWarning() << failed << "dcttech test(s) failed.";
  return failed == 0 ? 0 : 1;
}
