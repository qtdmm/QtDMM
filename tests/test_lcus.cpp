// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// LC Tech LCUS relay modules (DecoderLcus) against a module played here on
// a local TCP port (RawTcp in place of the serial port): the bytes, the
// relays asked in turn, switched and confirmed, an answer from before an
// off, the emergency off, a module that does not answer.

#include <QApplication>
#include <QTcpServer>
#include <QTcpSocket>

#include "core/outputregistry.h"
#include "core/relaycard.h"
#include "device/decoders/lcus.h"
#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "service/metercontroller.h"
#include "outputready.h"
#include "testutil.h"

namespace
{
using SetState = RelayCard::SetState;

/// Takes the commands of four bytes from the stream one by one. TCP may put
/// two into one read on a slow runner (FreeBSD CI), so the stream is cut
/// into commands, as a serial converter does; one that does not check out
/// counts as bad.
class Module
{
public:
  Module()
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      m_stream.clear();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client]
      {
        m_stream += client->readAll();
        while (m_stream.size() >= 4)
        {
          const QByteArray r = m_stream.first(4);
          m_stream.remove(0, 4);
          take(client, r);
        }
      });
    });
  }
  QString port() const { return QString("TCP 127.0.0.1:%1").arg(m_server.serverPort()); }

  quint8 relays = 0;
  bool   mute = false;
  int    bad = 0;
  QList<QByteArray> switched;

private:
  void take(QTcpSocket *client, const QByteArray &r)
  {
    if (quint8(r[0]) != 0xA0 || quint8(r[0] + r[1] + r[2]) != quint8(r[3]))
    {
      ++bad;
      return;
    }
    const quint8 bit = quint8(1u << (r[1] - 1));
    if (r[2] == 5)
    {
      if (!mute)
      {
        const char state = relays & bit ? 1 : 0;
        QByteArray a = r.first(2) + state;
        a.append(char(r[0] + r[1] + state));
        client->write(a);
      }
      return;
    }
    switched << r.toHex(' ');
    relays = quint8(r[2] == 1 ? relays | bit : relays & ~bit);
  }

  QByteArray m_stream;

private:
  QTcpServer m_server;
};

QByteArray answer(int relay, int state)
{
  QByteArray a;
  a.append(char(0xA0)).append(char(relay)).append(char(state)).append(char(0xA0 + relay + state));
  return a;
}

void testDecoder()
{
  check(DecoderLcus::request(0, DecoderLcus::On).toHex() == "a00101a2" && DecoderLcus::request(7, DecoderLcus::Off).toHex() == "a00800a8"
          && DecoderLcus::request(1, DecoderLcus::Ask).toHex() == "a00205a7",
        "relay 1 on, 8 off, 2 asked");
  DecoderLcus d(FrameFormat::LcusRelay);
  d.setModel("LC Tech LCUS-4 *");
  check(d.outputBits().size() == 4, "4 relays by the name");
  auto fits = [&d](const char *hex)
  {
    QByteArray ring(FIFO_LENGTH, char(0));
    const QByteArray f = QByteArray::fromHex(hex);
    ring.replace(0, f.size(), f);
    return d.checkFormat(ring.constData(), size_t(f.size() - 1));
  };
  check(fits("a00101a2") && !fits("a00101a3") && !fits("a00901aa") && !fits("a00105a6") && !fits("a10101a3"),
        "a frame: head, relay, state and sum");

  QList<std::pair<quint32, quint32>> told;
  QObject::connect(&d, &RelayDecoder::relayStates, &d, [&told](quint32 bits, quint32 settled) { told << std::pair { bits, settled }; });
  for (int relay = 1; relay <= 4; ++relay)
  {
    check(d.pollRequest() == DecoderLcus::request(relay - 1, DecoderLcus::Ask) && d.followUpMs() == 0, QString("relay %1 asked").arg(relay));
    const auto r = d.decode(answer(relay, relay == 3), 0);
    check(relay < 4 ? !r && d.repeated() : r && r->channels.size() == 4 && r->channels[2].dval == 1 && r->channels[3].dval == 0,
          relay < 4 ? "no reading yet, and no error" : "all asked: the reading 0 0 1 0");
  }
  check(told.size() == 4 && told[2] == std::pair<quint32, quint32>(0x4, 0x4), "each answer tells of its relay only");

  // the off while the answer of before is on the way
  d.pollRequest();   // relay 1
  d.queueOff(0, true);
  check(d.urgentRequest().toHex() == "a00100a1" && d.urgentRequest().isEmpty(), "relay 1 off at once");
  told.clear();
  d.decode(answer(1, 0), 0);
  check(told.isEmpty(), "the answer from before the off says nothing");
  check(d.pollRequest().toHex() == "a00105a6", "relay 1 asked next");
  d.decode(answer(1, 0), 0);
  check(told == QList<std::pair<quint32, quint32>>({ { 0x4, 0x1 } }), "and that answer counts");

  // switched: the question follows
  d.queueRelay(3, true);
  d.queueRelay(3, false);
  d.queueRelay(3, true);
  check(d.pollRequest().toHex() == "a00401a5" && d.followUpMs() > 0 && d.followUp().toHex() == "a00405a9", "relay 4 on once, then asked");
  check(d.pollRequest()[2] == DecoderLcus::Ask && d.followUp().isEmpty(), "and not switched a second time");
  d.queueRelay(1, true);
  d.queueOff(2, false);
  d.connectionClosed();
  check(d.pollRequest() == DecoderLcus::request(0, DecoderLcus::Ask) && d.urgentRequest().isEmpty(), "closed: what waited is dropped");
  check(!d.decode(answer(4, 0), 0) && d.repeated(), "the last relay's answer alone is no reading");
}

/// Answers that say nothing of the relay as it is now.
void testStale()
{
  DecoderLcus d(FrameFormat::LcusRelay);
  d.setModel("LC Tech LCUS-2 *");
  int told = 0;
  QObject::connect(&d, &RelayDecoder::relayStates, &d, [&told] { ++told; });
  auto counts = [&](int relay, int state)
  {
    told = 0;
    d.decode(answer(relay, state), 0);
    return told == 1;
  };

  d.pollRequest();   // relay 1
  d.queueOff(0, false);
  check(!counts(1, 0), "an off waits: the answer does not count");
  d.urgentRequest();
  d.pollRequest();   // relay 1 again
  check(counts(1, 0), "asked after the off: it does");

  d.pollRequest();   // relay 2
  d.queueRelay(1, true);
  check(!counts(2, 1), "a switching waits: the answer does not count");
  d.pollRequest();
  d.followUp();
  check(counts(2, 1), "asked after it: it does");

  // asked, switched and asked again before the first answer is there
  d.connectionClosed();
  d.pollRequest();
  d.queueOff(0, false);
  d.urgentRequest();
  check(d.pollRequest() == DecoderLcus::request(0, DecoderLcus::Ask), "relay 1 asked again");
  check(!counts(1, 0) && counts(1, 0), "the first of two answers is from before the off, the second counts");

  // an answer so late that the next relay was asked already
  d.connectionClosed();
  d.pollRequest();
  d.pollRequest();   // relay 2
  d.queueOff(0, false);
  d.urgentRequest();
  check(!counts(1, 0), "a late answer does not confirm the off");

  // the emergency off drops what waits for the others too
  d.connectionClosed();
  d.queueRelay(1, true);
  d.queueOff(0, true);
  d.urgentRequest();
  check(d.pollRequest()[2] == DecoderLcus::Ask, "nothing goes on after the emergency off");
}

void testModule()
{
  Module board;
  board.relays = 0x04;
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "LC Tech LCUS-4 *" }, { "DMM/data-format", "LcusRelay" },
                                       { "Port settings/device", board.port() } }));
  RelayCard *card = ctl.relayCard();
  check(card && card->channelCount() == 4 && card->confirmOutputOn() && card->readsBack(), "4 relays on the front, asking before on");
  if (!card)
    return;
  check(ctl.dmm()->open() && waitFor([&] { return card->state(3).known() && card->outputOn(2) && outputReady(card, 3); }, 5000), "connected: R3 is on already");
  check(board.switched.isEmpty(), "nothing switched by connecting");
  check(waitFor([&] { return ctl.lastReading(2).value == 1 && ctl.lastReading(3).value == 0; }, 3000), "the values");
  card->setArmed(true);
  for (int ch : { 0, 1, 3 })
    card->requestOutput(ch, true);
  check(waitFor([&] { return board.relays == 0x0f && card->outputOn(0) && card->outputOn(1) && card->outputOn(3); }, 1900),
        "three on, confirmed before any of them gives up");
  check(card->state(3).relay.state == SetState::Confirmed, "the last too");
  board.switched.clear();
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return board.relays == 0; }, 600), "the emergency off: all off within 0.6 s");
  check(waitFor([&] { return !card->offPending(); }, 2500) && board.bad == 0, "and confirmed; one command at a time");

  // a module that only takes commands
  board.mute = true;
  check(waitFor([&] { return ctl.dmm()->linkState() == MeterConnection::LinkState::Timeout; }, 6000) && !card->state(0).connected,
        "no answers: no data, not connected");
  ctl.dmm()->close();
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testDecoder();
  testStale();
  testModule();
  if (failed == 0)
    qInfo() << "All LCUS tests passed.";
  else
    qWarning() << failed << "LCUS test(s) failed.";
  return failed == 0 ? 0 : 1;
}
