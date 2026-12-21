// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ICStation relay modules (DecoderIcstation, MeterRelayCard) against a
// module played here on a local TCP port (RawTcp in place of the serial
// port): nothing sent on connecting, the start of a module just plugged in
// and of one that runs, a wrong answer to that question, the emergency off,
// what the front shows and asks.

#include <QAbstractButton>
#include <QApplication>
#include <QMessageBox>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

#include "core/outputregistry.h"
#include "device/decoders/icstation.h"
#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "service/metercontroller.h"
#include "service/meterrelaycard.h"
#include "ui/mnemoniccheck.h"
#include "testutil.h"
#include "ui/relayfrontpanel.h"
#include "ui/views/relaylcdwidget.h"

namespace
{
using SetState = RelayCard::SetState;

/// The module: before its start it knows 50 and 51, then every byte is a state.
/// The front counts a relay as switched when the byte is sent; it gets here
/// later (seen on macOS), so the tests wait for both.
class Module
{
public:
  explicit Module(char id = char(0xAB)) : id(id)
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client]
      {
        for (char c : client->readAll())
        {
          bytes += c;
          if (running)
            relays = quint8(~c & 0x0f);
          else if (c == 0x50)
            client->write(QByteArray(1, this->id));
          else if (c == 0x51)
            running = true;
        }
      });
    });
  }
  QString port() const { return QString("TCP 127.0.0.1:%1").arg(m_server.serverPort()); }

  char       id;
  bool       running = false;
  quint8     relays = 0;
  QByteArray bytes;

private:
  QTcpServer m_server;
};

void configure(MeterController &ctl, const Module &module)
{
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "ICStation ICSE012A *" }, { "DMM/data-format", "IcstationRelay" },
                                       { "Port settings/device", module.port() } }));
}

bool connected(MeterController &ctl)
{
  return ctl.dmm()->open() && waitFor([&] { return ctl.dmm()->linkState() == MeterConnection::LinkState::Connected; }, 5000);
}

void settle(int ms)
{
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms)
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

void testDecoder()
{
  DecoderIcstation d(FrameFormat::IcstationRelay);
  d.setModel("ICStation ICSE012A *");
  check(d.pollRequest().isEmpty() && d.urgentRequest().isEmpty() && d.ownFrame().size() == 2, "at first: nothing to send, not known");
  d.start(false);
  d.queueRelay(2, true);
  check(d.pollRequest().toHex() == "0b" && d.pollRequest().isEmpty(), "relay 3 on, once");
  // an exempted relay asked on and not sent yet when the offs come
  d.queueRelay(0, true);
  check(d.ownFrame().isEmpty(), "asked but not sent: the state before is not told again");
  d.queueOff(1, true);
  check(d.urgentRequest().toHex() == "0b" && d.pollRequest().isEmpty(), "the emergency off drops the on that waited, relay 3 stays");
  d.queueRelay(0, true);
  d.queueOff(1, false);
  check(d.urgentRequest().toHex() == "0a", "a single off leaves it");
  d.connectionClosed();
  check(d.needsStart() && d.pollRequest().isEmpty() && d.ownFrame().at(0) == 'N', "closed: from the start again");
}

void testFresh()
{
  Module module;
  MeterController ctl;
  configure(ctl, module);
  RelayCard *card = ctl.relayCard();
  check(card && card->channelCount() == 4 && !card->readsBack() && card->needsStart(), "4 relays, no read back, not started");
  if (!card)
    return;
  check(connected(ctl) && card->state(0).connected && !card->state(0).known(), "connected: the relays are not known");
  settle(1200);
  check(module.bytes.isEmpty(), "nothing sent by connecting: " + module.bytes.toHex(' '));
  check(ctl.lastReading(0).noNumber(), "no value while it is not known");

  // nobody there to ask: an alarm, a script
  card->setArmed(true);
  card->requestOutput(1, true);
  settle(400);
  check(card->state(1).relay.state == SetState::Failed && card->state(1).relay.error.contains("not started") && module.bytes.isEmpty(),
        "on without the start: refused, nothing sent: " + card->state(1).relay.error);

  card->start(true);
  card->requestOutput(1, true);
  check(card->state(1).relay.state == SetState::Pending, "started: sent, not done yet");
  check(waitFor([&] { return card->outputOn(1) && module.relays == 0x02; }, 4000) && module.running
          && module.bytes == QByteArray::fromHex("50510d"),
        "just plugged in: 50, 51, then relay 2 on: " + module.bytes.toHex(' '));
  check(!card->needsStart() && static_cast<MeterRelayCard *>(card)->identity() == "ICSE012A", "it said who it is");
  check(waitFor([&] { return ctl.lastReading(1).value == 1 && ctl.lastReading(0).value == 0; }, 2000), "the values are what was sent");
  card->requestOutput(3, true);
  check(waitFor([&] { return card->outputOn(3) && module.relays == 0x0a; }, 2000), "relay 4 on too, relay 2 stays");
  card->requestOutput(1, false);
  check(waitFor([&] { return !card->outputOn(1) && module.relays == 0x08; }, 2000), "relay 2 off, 4 stays");
  module.bytes.clear();
  card->requestOutput(0, true);   // not sent yet: goes with the emergency off
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return !card->outputOn(3) && !card->offPending() && module.relays == 0; }, 2000) && module.bytes == QByteArray(1, 0x0f),
        "the emergency off: one byte for all: " + module.bytes.toHex(' '));
  settle(600);
  check(module.relays == 0, "and nothing goes on after it");
  ctl.dmm()->close();
  check(card->needsStart() && !card->state(0).known(), "closed: not known, asked again");
}

void testRunning()
{
  // it runs since before, with relays on
  Module module;
  module.running = true;
  module.relays = 0x05;
  MeterController ctl;
  configure(ctl, module);
  RelayCard *card = ctl.relayCard();
  check(connected(ctl), "connected to one that runs");
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return card->state(0).known() && !card->offPending() && module.relays == 0; }, 2000) && card->needsStart(),
        "the emergency off goes without the start");
  card->start(false);
  card->requestOutput(2, true);
  check(waitFor([&] { return card->outputOn(2) && module.relays == 0x04; }, 2000) && module.bytes == QByteArray::fromHex("0f0b"),
        "already running: only states: " + module.bytes.toHex(' '));
  ctl.dmm()->close();

  // said to be just plugged in, but it runs: put right without an answer
  module.bytes.clear();
  check(connected(ctl), "connected again");
  card->start(true);
  card->requestOutput(0, true);
  check(waitFor([&] { return card->outputOn(0) && module.relays == 0x01; }, 4000) && module.bytes == QByteArray::fromHex("500e"),
        "no answer to 50: no 51, the state at once: " + module.bytes.toHex(' '));
  ctl.dmm()->close();
}

void testOtherModel()
{
  Module module(char(0xAC));   // an ICSE014A
  MeterController ctl;
  configure(ctl, module);
  RelayCard *card = ctl.relayCard();
  check(connected(ctl), "connected to another model");
  card->start(true);
  card->requestOutput(0, true);
  check(waitFor([&] { return card->state(0).relay.state == SetState::Failed; }, 1500) && card->state(0).relay.error.contains("ICSE014A")
          && !module.running && module.bytes == QByteArray(1, 0x50),
        "another model: not started, says which: " + card->state(0).relay.error);
  ctl.dmm()->close();
}

void testFront()
{
  Module module;
  MeterController ctl;
  configure(ctl, module);
  RelayFrontPanel panel(ctl.relayCard());
  panel.resize(600, 360);
  panel.show();
  check(connected(ctl) && panel.display()->statusText().isEmpty() && panel.display()->stateText(0) == "?", "nothing sent: ? on the tiles, no NO ACK yet");
  auto box = [&panel]() -> QMessageBox *
  {
    for (QMessageBox *b : panel.window()->findChildren<QMessageBox *>())
      if (b->isVisible())
        return b;
    return nullptr;
  };
  ctl.relayCard()->setArmed(true);
  panel.activate(2);
  check(box() && box()->findChild<QAbstractButton *>("ui_relayFresh"), "the first on asks how the card is, also ARMed");
  if (!box())
    return;
  const QStringList letters = MnemonicCheck::window(box());
  check(letters.isEmpty(), "the question's Alt letters: " + letters.join("; "));
  check(!box()->isModal(), "the window is not blocked: E-Stop takes a click");
  // the emergency off, clicked while it asks: gone as Cancel
  panel.emergencyStopKey()->click();
  check(!box() && ctl.relayCard()->needsStart(), "E-Stop closes it, not started");
  settle(400);
  check(module.bytes == QByteArray(1, 0x0f), "and sends off: " + module.bytes.toHex(' '));
  module.bytes.clear();
  panel.activate(2);
  box()->button(QMessageBox::Cancel)->click();
  settle(400);
  check(module.bytes.isEmpty() && ctl.relayCard()->needsStart(), "Cancel: nothing sent");
  panel.activate(2);
  box()->findChild<QAbstractButton *>("ui_relayFresh")->click();
  check(waitFor([&] { return panel.display()->stateText(2) == "ON" && module.relays == 0x04; }, 4000), "just plugged in: started, relay 3 on");
  check(panel.display()->statusText() == "NO ACK" && OutputRegistry::instance().unconfirming() == QList<QObject *>({ ctl.relayCard() }),
        "NO ACK now; its off is never confirmed");
  ctl.relayCard()->setArmed(true);
  panel.activate(0);
  check(!box() && waitFor([&] { return module.relays == 0x05; }, 2000), "then no such question any more");
  ctl.dmm()->close();
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testDecoder();
  testFresh();
  testRunning();
  testOtherModel();
  testFront();
  if (failed == 0)
    qInfo() << "All ICStation tests passed.";
  else
    qWarning() << failed << "ICStation test(s) failed.";
  return failed == 0 ? 0 : 1;
}
