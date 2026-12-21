// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Modbus relay modules (DecoderModbusRelay): the frames, one question at a
// time, an off that waits for the answer but not long, late answers, the
// emergency off with and without FC 15, and whole connections to a module
// played here on a local port, as RTU over TCP and as Modbus TCP.

#include <QApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/relaycard.h"
#include "device/decoders/modbusrelay.h"
#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "device/modbus/modbus.h"
#include "service/metercontroller.h"
#include "testutil.h"

namespace
{
using SetState = RelayCard::SetState;

/// 10IOA (name empty): registers. Else a module with @p relays coils and @p inputs discrete inputs.
class Module
{
public:
  Module(int unit, int relays, int inputs, const QByteArray &name, bool tcp) : unit(unit), count(relays), inputCount(inputs), name(name), m_tcp(tcp)
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client] { got(client, client->readAll()); });
    });
  }
  QString port() const { return QString("%1 127.0.0.1:%2").arg(m_tcp ? "MODBUSTCP" : "TCP").arg(m_server.serverPort()); }

  int        unit;
  int        count;
  int        inputCount;
  QByteArray name;
  bool       noAllOff = false;   ///< knows no FC 15
  bool       silent = false;     ///< switches, but does not answer
  quint8     relays = 0;
  quint8     inputs = 0;
  quint8     stuck = 0;          ///< these do not go off
  QList<QByteArray> writes;      ///< PDUs that switch

private:
  void got(QTcpSocket *client, const QByteArray &bytes)
  {
    const auto r = m_tcp ? Modbus::parseTcp(bytes) : Modbus::parseRtu(bytes);
    if (!r || r->unit != unit)
      return;
    const QByteArray pdu = answer(QByteArray(1, char(r->function)) + r->data);
    if (silent)
      return;
    client->write(m_tcp ? Modbus::tcpFrame(r->transaction, r->unit, pdu) : Modbus::rtuFrame(r->unit, pdu));
  }
  static QByteArray refuse(char function, char code)
  {
    QByteArray a(1, char(function | 0x80));
    return a.append(code);
  }
  QByteArray answer(const QByteArray &pdu)
  {
    const int first = quint8(pdu[1]) << 8 | quint8(pdu[2]);
    const int n = quint8(pdu[3]) << 8 | quint8(pdu[4]);
    if (name.isEmpty())
    {
      auto word = [&pdu](int v) { return pdu.first(1) + '\x02' + char(v >> 8) + char(v); };
      if (pdu[0] == Modbus::ReadHoldingRegisters && n == 1 && (first == 0x80 || first == 0x90 || first == 0xF7))
        return word(first == 0x80 ? relays : first == 0x90 ? inputs : 1000 + count);
      if (pdu[0] != Modbus::WriteSingleRegister || first != 0x80)
        return refuse(pdu[0], 2);
      writes << pdu;
      relays = quint8(n | (relays & stuck));
      return pdu;
    }
    switch (pdu[0])
    {
      case Modbus::ReadCoils:
      case Modbus::ReadDiscreteInputs:
        if (first + n > (pdu[0] == Modbus::ReadCoils ? count : inputCount))
          return refuse(pdu[0], 2);
        return pdu.first(1) + '\x01' + char(pdu[0] == Modbus::ReadCoils ? relays : inputs);
      case Modbus::WriteSingleCoil:
        writes << pdu;
        relays = quint8(n ? relays | (1u << first) : relays & (~(1u << first) | stuck));
        return pdu;
      case Modbus::WriteMultipleCoils:
        writes << pdu;
        if (noAllOff)
          return refuse(pdu[0], 1);
        relays = quint8(quint8(pdu[6]) | (relays & stuck));
        return pdu.first(5);
      case Modbus::ReadHoldingRegisters:
        return pdu.first(1) + char(2 * n) + name.leftJustified(2 * n, '\0', true);
      default:
        return refuse(pdu[0], 1);
    }
  }
  bool m_tcp;
  QTcpServer m_server;
};

QByteArray pduOf(const QByteArray &frame) { return frame.isEmpty() ? QByteArray() : frame.mid(1, frame.size() - 3); }

/// The decoder alone, its questions answered by hand.
struct Bench
{
  DecoderModbusRelay d { FrameFormat::ModbusRelay };
  QList<std::pair<quint32, quint32>> told;
  bool held = false;   ///< with the last of them
  QStringList refused;
  explicit Bench(const QString &model)
  {
    d.setModel(model);
    QObject::connect(&d, &RelayDecoder::relayStates, &d, [this](quint32 bits, quint32 settled, bool offHeld)
                     {
                       told << std::pair { bits, settled & 0xffu };
                       held = offHeld;
                     });
    QObject::connect(&d, &RelayDecoder::relayRefused, &d, [this](int bit, const QString &why) { refused << QString("%1: %2").arg(bit).arg(why); });
  }
  QByteArray poll() { return pduOf(d.pollRequest()).toHex(); }
  QByteArray urgent() { return pduOf(d.urgentRequest()).toHex(); }
  std::optional<DmmDecoder::DmmResponse> answer(const char *pdu, int unit = 32)
  {
    return d.decode(Modbus::rtuFrame(quint8(unit), QByteArray::fromHex(pdu)), 0);
  }
  /// The relays read once, @p states; the name not there.
  void begin(const QByteArray &states)
  {
    poll();
    answer("0101" + states);
    poll();
    answer("8302");
    told.clear();
  }
};

void testDecoder()
{
  check(DecoderModbusRelay::defaultAddress("Ebyte ME31-XXAX0060 *") == 1 && DecoderModbusRelay::defaultAddress("MA02-AACX2240 *") == 32
          && DecoderModbusRelay::defaultAddress("Uni-Trend UT61E") == 0, "the addresses they are sold with");
  int modules = 0;
  for (const DmmDecoder::DMMInfo &info : DmmDecoder::getDeviceConfigurations())
    if (info.protocol == FrameFormat::ModbusRelay)
    {
      ++modules;
      const DecoderModbusRelay::Model *m = DecoderModbusRelay::modelNamed(info.name);
      check(m && m->relays + m->inputs == info.valueCount(), "values of " + info.name);
    }
  check(modules == 23, "5 ME31, 7 MA01, 7 MA02, 4 10IOA");
  Bench b("Ebyte MA01-AXCX4020 *");
  check(b.d.outputBits().size() == 2, "2 relays");
  const QByteArray first = b.d.pollRequest();
  check(first == Modbus::rtuFrame(32, QByteArray::fromHex("0100000002")), "the relays first, at address 32: " + first.toHex(' '));
  check(b.poll().isEmpty(), "one question at a time");
  check(!b.answer("010101", 33) && b.d.repeated() && b.poll().isEmpty(), "another module's answer: not ours, still waiting");
  check(!b.d.decode(QByteArray::fromHex("200101019999"), 0) && !b.d.repeated(), "a wrong CRC is an error");
  const auto r = b.answer("010102");
  check(r && r->channels.size() == 6 && r->channels[1].dval == 1 && r->channels[0].dval == 0 && r->channels[2].noValue
          && b.told == QList<std::pair<quint32, quint32>>({ { 2, 0xff } }), "relay 2 is on, the inputs not known yet");
  QString identity;
  QObject::connect(&b.d, &RelayDecoder::identified, &b.d, [&identity](const QString &name) { identity = name; });
  check(b.poll() == "0307d00007", "who it is");
  b.answer("030e4d4130312d415843583430323000");
  check(identity == "MA01-AXCX4020", "its name: " + identity);
  check(b.poll() == "0200000004" && !b.answer("020105") && b.d.repeated(), "the inputs: no reading of their own");
  check(b.poll() == "0100000002", "the relays in turn");
  const auto with = b.answer("010100");
  check(with && with->channels[2].dval == 1 && with->channels[3].dval == 0 && with->channels[4].dval == 1 && !with->channels[2].noValue,
        "the inputs with them: 1 0 1 0");

  // switched
  b.d.setAddress(7);
  b.d.queueRelay(0, false);
  b.d.queueRelay(0, true);
  b.told.clear();
  const QByteArray on = b.d.pollRequest();
  check(on == Modbus::rtuFrame(7, QByteArray::fromHex("050000ff00")), "relay 1 on, once, at address 7");
  check(!b.answer("050000ff00", 7) && b.told.isEmpty(), "the echo alone confirms nothing");
  check(b.poll() == "0100000002" && b.answer("010101", 7) && b.told.last().first == 1, "the read after it does");
  b.d.queueRelay(1, true);
  b.poll();
  b.answer("8504", 7);
  check(b.refused == QStringList("1: Server device failure"), "refused: " + b.refused.join(", "));
  b.d.queueRelay(1, true);
  b.d.queueOff(0, false);
  b.d.connectionClosed();
  check(b.urgent().isEmpty() && b.poll() == "0100000002", "closed: what waited is dropped");
}

void testOffs()
{
  // an off while a question is open
  {
    Bench b("MA01-XXCX0080");
    b.begin("05");
    check(b.poll() == "0100000008", "asked");
    b.d.queueOff(0, false);
    check(b.urgent().isEmpty(), "the off is not sent into the answer");
    check(b.answer("010105") && b.told.last() == std::pair<quint32, quint32>(5, 0xfe), "a read from before the off says nothing of relay 1");
    check(b.urgent() == "0500000000" && b.urgent().isEmpty(), "then the off");
    b.answer("0500000000");
    check(b.poll() == "0100000008" && b.answer("010104") && b.told.last() == std::pair<quint32, quint32>(4, 0xff), "read next, confirmed");

    // no answer: the off does not wait for long, the answer comes late
    b.poll();
    b.told.clear();
    b.d.queueOff(2, false);
    QThread::msleep(DecoderModbusRelay::kOvertakeMs + 20);
    check(b.urgent() == "0500020000", "without an answer the off goes soon");
    b.answer("0500020000");
    check(b.poll() == "0100000008" && !b.answer("010100") && b.told.isEmpty(), "the next read may be the late one: it does not count");
    check(b.poll() == "0100000008" && b.answer("010100") && b.told.size() == 1, "the one after does");
    b.poll();
    b.d.queueOff(1, false);
    QThread::msleep(DecoderModbusRelay::kOvertakeMs + 20);
    b.urgent();
    b.told.clear();
    b.answer("010102");   // the late one, before the echo
    check(b.told.isEmpty(), "a late read is not the answer to the off");
    b.answer("0500010000");
    check(b.poll() == "0100000008" && b.answer("010100") && b.told.size() == 1, "it came: the next read counts at once");
  }
  // all off
  {
    Bench b("MA01-XXCX0080");
    b.begin("07");
    for (int bit : { 0, 1, 2 })
      b.d.queueOff(bit, true);
    check(b.urgent() == "0f000000080100", "nothing else on: all off at once");
    b.answer("0f00000008");
    check(b.poll() == "0100000008", "read");
    b.answer("010107");
    for (int bit : { 0, 1, 2 })
      b.d.queueOff(bit, true);
    check(b.urgent() == "0500000000", "it had no effect: one by one");
    b.answer("0500000000");
    // repeated while the others wait: those first, then the read
    b.d.queueOff(0, true);
    check(b.urgent() == "0500010000", "the second");
    b.answer("0500010000");
    check(b.urgent() == "0500020000", "the third");
    b.answer("0500020000");
    check(b.urgent().isEmpty() && b.poll() == "0100000008", "the read before the first is sent again");
    b.answer("010100");
    check(b.urgent() == "0500000000", "asked again: sent again");
  }
  {
    Bench b("MA01-XXCX0080");
    b.begin("87");
    for (int bit : { 0, 1, 2 })
      b.d.queueOff(bit, false);
    check(b.urgent() == "0500000000", "relay 8 stays on: one by one");
    Bench c("MA01-XXCX0080");
    c.begin("03");
    c.d.queueRelay(7, true);
    c.poll();
    c.answer("050007ff00");
    for (int bit : { 0, 1 })
      c.d.queueOff(bit, false);
    check(c.urgent() == "0500000000", "relay 8 just sent on: one by one");
    Bench e("MA01-XXCX0080");
    e.begin("03");
    e.d.queueRelay(3, true);
    e.d.queueOff(0, true);
    e.urgent();
    e.answer("0500000000");
    check(e.poll() == "0100000008", "an on that waited goes with the emergency off");
  }
  {
    Bench b("MA01-XXCX0080");
    b.begin("03");
    for (int bit : { 0, 1 })
      b.d.queueOff(bit, true);
    b.urgent();
    b.answer("8f01");
    check(b.urgent() == "0500000000", "all off refused: one by one at once, nobody asks again");
    b.answer("0500010000");
    check(b.poll().isEmpty(), "the echo of another relay is not the answer");
    b.answer("0500000000");
    check(b.urgent() == "0500010000", "the second");
    b.answer("0500010000");
    // on and off again before the relays are read
    b.d.queueRelay(0, true);
    check(b.poll() == "050000ff00", "relay 1 on");
    b.answer("050000ff00");
    b.d.queueOff(0, false);
    check(b.urgent() == "0500000000", "and off: at once, though it was sent off before");
    b.answer("0500000000");
    b.poll();
    b.told.clear();
    b.d.queueRelay(3, true);
    b.answer("010100");
    check(b.told == QList<std::pair<quint32, quint32>>({ { 0, 0xf7 } }), "an on that waits: this read says nothing of relay 4");
  }
}

/// No answers: the module may switch all the same, so every off goes again.
void testSilentOffs()
{
  auto expire = [] { QThread::msleep(DecoderModbusRelay::kAnswerMs + 20); };
  Bench b("MA01-XACX0440");
  b.begin("0f");
  auto again = [&b] { for (int bit : { 0, 1, 2, 3 }) b.d.queueOff(bit, false); };
  for (int bit : { 0, 1, 2, 3 })
    b.d.queueOff(bit, true);
  check(b.urgent() == "0f000000040100", "silent: all off");
  again();
  expire();
  check(b.urgent().isEmpty() && b.poll() == "0100000004", "silent: read after it");
  check(b.urgent().isEmpty(), "silent: the read has its time");
  expire();
  QByteArrayList sent;
  for (int k = 0; k < 4; ++k)
  {
    sent << b.urgent();
    again();   // the repeats meanwhile do not start it over
    QThread::msleep(DecoderModbusRelay::kOvertakeMs + 20);
  }
  check(sent == QByteArrayList({ "0500000000", "0500010000", "0500020000", "0500030000" }), "silent: then each relay: " + sent.join(' '));
  expire();
  check(b.urgent().isEmpty() && b.poll() == "0100000004", "silent: read again");
  expire();
  check(b.urgent() == "0f000000040100", "silent: and all off once more");
  expire();
  b.poll();
  again();
  expire();
  check(b.urgent() == "0500000000", "silent: one by one in turn with it");
}

/// The module has more relays than the model chosen.
void testMoreRelays()
{
  {
    Bench b("MA01-XACX0440");
    b.poll();
    b.answer("01010f");
    b.poll();
    b.answer("030e4d4130312d585843583030383000");
    b.poll();
    b.answer("0101cf");
    check(b.told.last() == std::pair<quint32, quint32>(0xcf, 0xff), "more relays: told as usual");
    b.d.queueOff(0, false);
    check(b.urgent() == "0500000000", "more relays: one off is one off");
    b.answer("0500000000");
    check(b.poll() == "0100000008", "more relays: all are read");
    b.answer("0101ce");
    for (int bit : { 0, 1, 2, 3 })
      b.d.queueOff(bit, true);
    check(b.urgent() == "0f000000080100", "more relays: the emergency off is for all 8");
    b.answer("8f01");
    QByteArrayList sent;
    for (QByteArray q = b.urgent(); !q.isEmpty() && sent.size() < 9; q = b.urgent())
    {
      sent << q;
      b.answer(q.constData());
    }
    check(sent.size() == 8 && sent.last() == "0500070000", "more relays: refused, all 8 one by one");
    b.poll();
    const auto stuck = b.answer("010180");
    check(b.told.last() == std::pair<quint32, quint32>(0x80, 0xff) && b.held, "more relays: relay 8 still on, the offs are held");
    check(stuck && stuck->error.contains("Relay 8.") && !stuck->error.contains("Relay 7") && stuck->error.contains("XXCX0080"),
          "more relays: it is named: " + (stuck ? stuck->error : QString()));
    b.poll();
    const auto later = b.answer("010180");
    check(later && later->error.contains("Relay 8."), "more relays: and stays named");
    b.d.queueOff(0, false);
    b.urgent();
    b.answer("0500000000");
    QByteArrayList rest;
    for (QByteArray q = b.urgent(); !q.isEmpty() && rest.size() < 9; q = b.urgent())
    {
      rest << q;
      b.answer(q.constData());
    }
    check(rest.contains("0500070000"), "more relays: relay 8 is sent off again");
    b.poll();
    b.answer("010100");
    check(b.told.last() == std::pair<quint32, quint32>(0, 0xff) && !b.held, "more relays: now it is confirmed");
    b.d.queueOff(1, false);
    check(b.urgent() == "0500010000" && b.answer("0500010000") == std::nullopt && b.urgent().isEmpty(), "more relays: after it one is one again");
  }
  {
    // the emergency off before the module said what it is
    Bench b("10IOA04");
    b.poll();
    for (int bit : { 0, 1, 2, 3 })
      b.d.queueOff(bit, true);
    b.answer("030200cf", 1);
    check(b.urgent() == "06008000c0", "early: the four known");
    b.answer("06008000c0", 1);
    b.poll();
    b.answer("030200c0", 1);
    check(b.held, "early: not confirmed before the name");
    check(b.poll() == "0300f70001", "early: asked who it is");
    b.answer("030203f0", 1);
    check(b.urgent() == "0600800000", "early: a 10IOA08, all its relays off");
    b.answer("0600800000", 1);
    b.poll();
    b.answer("03020000", 1);
    check(b.told.last() == std::pair<quint32, quint32>(0, 0xff) && !b.held, "early: confirmed");
  }
  {
    // an on after it ends it: the others are left alone again
    Bench b("10IOA04");
    b.poll();
    b.answer("030200c1", 1);
    b.poll();
    b.answer("030203f0", 1);
    for (int bit : { 0, 1, 2, 3 })
      b.d.queueOff(bit, true);
    check(b.urgent() == "0600800000", "10IOA: all off is all of its 8");
    b.answer("0600800000", 1);
    b.d.queueRelay(0, true);
    b.poll();
    const auto again = b.answer("030200c0", 1);   // 7 and 8 did not go off
    check(again && again->error.contains("Relay 7, Relay 8.") && !b.held, "10IOA: the off is over, but they are still on");
    check(b.poll() == "06008000c1", "10IOA: relay 1 on, 7 and 8 as they are");
    b.answer("06008000c1", 1);
    b.poll();
    const auto on = b.answer("030200c1", 1);
    check(on && on->error.contains("Relay 7, Relay 8."), "10IOA: named with relay 1 on again");
    b.poll();
    b.answer("03020000", 1);   // the inputs
    b.poll();
    const auto one = b.answer("03020081", 1);
    check(one && one->error.contains("Relay 8.") && !one->error.contains("Relay 7"), "10IOA: 7 went off, 8 still on");
    b.poll();
    b.answer("03020000", 1);
    b.poll();
    const auto back = b.answer("03020041", 1);
    check(back && !back->error.contains("still on"), "10IOA: 8 off; 7 on again by something else is not said to be left on");
    b.poll();
    b.answer("03020000", 1);
    b.poll();
    b.answer("030200c1", 1);
    b.d.queueOff(0, false);
    check(b.urgent() == "06008000c0", "10IOA: relay 1 off alone");
  }
  {
    // one relay chosen: its own off is not the emergency off
    Bench b("10IOA01");
    b.poll();
    b.answer("030200c1", 1);
    b.poll();
    b.answer("030203f0", 1);
    b.d.queueOff(0, false);
    check(b.urgent() == "0300800001", "10IOA01: read before the off");
    b.answer("030200c1", 1);
    check(b.urgent() == "06008000c0", "10IOA01: relay 1 off, the others stay");
  }
  // whole connections: not confirmed before the last relay is off
  for (const bool registers : { false, true })
  {
    const QString how = registers ? "10IOA04 chosen: " : "XACX0440 chosen: ";
    Module module(registers ? 1 : 32, 8, 0, registers ? QByteArray() : QByteArray("MA01-XXCX0080"), false);
    module.relays = 0xc1;
    MeterController ctl;
    ctl.configure(MeterSetup::fromKeys({ { "DMM/model", registers ? "Eletechsup 10IOA04 *" : "Ebyte MA01-XACX0440 *" },
                                         { "DMM/data-format", "ModbusRelay" }, { "Port settings/device", module.port() } }));
    QString error;
    QObject::connect(ctl.dmm(), &MeterConnection::error, ctl.dmm(), [&error](const QString &e) { error = e; });
    check(ctl.dmm()->open() && waitFor([&] { return error.contains(registers ? "10IOA08" : "XXCX0080"); }, 5000), how + "says which it is");
    check(error.endsWith(")") && error.contains(" ("), how + "the port apart from it: " + error);
    // relay 7 is stuck: the four are off, but the emergency off is not done
    RelayCard *card = ctl.relayCard();
    if (!card)
      continue;
    module.stuck = 0x40;
    int late = 0;
    int failures = 0;
    int asked = 0;
    QObject::connect(card, &OutputDevice::requestFailed, ctl.dmm(), [&failures] { ++failures; });
    QObject::connect(card, &OutputDevice::settingRequested, ctl.dmm(), [&asked] { ++asked; });
    QObject::connect(&OutputRegistry::instance(), &OutputRegistry::allOffLate, ctl.dmm(), [&late] { ++late; });
    OutputRegistry::instance().allOff();
    check(waitFor([&] { return late == 1; }, 4000) && card->offPending() && module.relays == 0x40, how + "relay 7 stuck: not confirmed");
    check(failures == 0 && !card->outputOn(0) && card->state(0).relay.state == SetState::Confirmed && error.contains("Relay 7."),
          how + "relay 7 stuck: the four are off, relay 7 is named: " + error);
    check(asked == 4, how + QString("relay 7 stuck: each shown as asked once, not with every repeat: %1").arg(asked));
    module.stuck = 0;
    check(waitFor([&] { return module.relays == 0 && !card->offPending(); }, 3000), how + "relay 7 goes off: confirmed");
    check(waitFor([&] { return !error.contains("Relay 7."); }, 1000), how + "and no longer named");
    module.relays = 0xc1;
    waitFor([] { return false; }, 500);
    int leftOn = -1;
    QObject::connect(&OutputRegistry::instance(), &OutputRegistry::allOffConfirmed, ctl.dmm(), [&] { leftOn = module.relays; });
    OutputRegistry::instance().allOff();
    check(waitFor([&] { return module.relays == 0; }, 1000), how + "the emergency off is for all 8");
    check(waitFor([&] { return leftOn >= 0; }, 4000) && leftOn == 0, how + "confirmed with all off");
    ctl.dmm()->close();
  }
}

/// It switches but does not answer, and knows no FC 15.
void testSilentModule()
{
  Module module(32, 4, 0, "MA01-XACX0440", false);
  module.relays = 0x0f;
  module.noAllOff = true;
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Ebyte MA01-XACX0440 *" }, { "DMM/data-format", "ModbusRelay" },
                                       { "Port settings/device", module.port() } }));
  RelayCard *card = ctl.relayCard();
  check(card && ctl.dmm()->open() && waitFor([&] { return card->outputOn(3); }, 5000), "silent module: connected, all on");
  module.silent = true;
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return module.relays == 0; }, 5000), "silent module: all four go off");
  check(card && card->offPending(), "silent module: not confirmed");
  module.silent = false;
  check(waitFor([&] { return card && !card->offPending(); }, 6000), "it answers again: confirmed");
  ctl.dmm()->close();
}

void testRegisters()
{
  auto fresh = [](Bench &b, const QByteArray &states)
  {
    check(b.poll() == "0300800001", "the relays: register 0x80");
    check(b.answer("0302" + states, 1).has_value(), "read");
    check(b.poll() == "0300f70001", "the model");
    b.answer("030203ec", 1);
    b.told.clear();
  };
  {
    Bench b("Eletechsup 10IOA04 *");
    fresh(b, "00f5");   // more bits than relays: they stay
    check(b.poll() == "0300900001" && !b.answer("0302000a", 1), "the inputs: register 0x90");
    b.poll();
    const auto r = b.answer("030200f5", 1);
    check(r && r->channels.size() == 8 && r->channels[0].dval == 1 && r->channels[1].dval == 0 && r->channels[5].dval == 1
            && r->channels[4].dval == 0 && r->error.isEmpty(), "4 relays, 4 inputs");
    // several at once, read right before
    b.poll();   // the inputs
    b.d.queueRelay(1, true);
    b.d.queueRelay(3, true);
    b.d.queueRelay(0, false);
    b.answer("0302000a", 1);
    check(b.poll() == "0300800001", "read again before the write");
    b.told.clear();
    b.answer("030200e5", 1);   // changed by something else meanwhile
    check(b.told.last().second == 0xf4, "the read before it says nothing of those three");
    check(b.poll() == "06008000ee", "relays 2 and 4 on, 1 off, in one command; the others as read");
    b.answer("06008000ee", 1);
    check(b.poll() == "0300800001", "read after it");
    b.answer("030200ee", 1);
    // one off, the others stay
    b.d.queueOff(1, false);
    check(b.urgent() == "06008000ec", "just read: relay 2 off at once");
    b.answer("06008000ec", 1);
    b.poll();
    b.answer("030200ec", 1);
    b.poll();
    b.answer("030200ec", 1);
    check(b.poll() == "0300900001", "the inputs in turn");
    b.answer("0302000a", 1);
    b.d.queueOff(2, false);
    check(b.urgent() == "0300800001" && b.urgent().isEmpty(), "not just read: first that");
    b.answer("030200fc", 1);
    check(b.urgent() == "06008000f8", "then the off, with what was read");
    b.answer("8604", 1);
    check(b.refused == QStringList("2: Server device failure"), "refused: " + b.refused.join(", "));
  }
  {
    // no answer to the read: the off goes all the same, as far as is known
    Bench b("10IOA04");
    fresh(b, "0003");
    b.d.queueRelay(3, true);
    b.poll();
    b.answer("03020003", 1);
    check(b.poll() == "060080000b", "relay 4 on");
    b.answer("060080000b", 1);
    b.d.queueOff(0, false);
    check(b.urgent() == "0300800001", "read before the off");
    QThread::msleep(DecoderModbusRelay::kOvertakeMs + 20);
    check(b.urgent() == "060080000a", "no answer: off, relay 4 just sent on stays");
    // the late read comes now, then the echo
    b.told.clear();
    b.answer("0302000b", 1);
    b.answer("060080000a", 1);
    check(b.told.isEmpty(), "the late read is not the answer to the off");
    b.poll();
    b.answer("0302000a", 1);
    check(b.told.size() == 1, "the next one is");
    // the inputs given up: their late answer is not one of the relays
    check(b.poll() == "0300900001", "the inputs");
    for (int bit : { 0, 1, 2, 3 })
      b.d.queueOff(bit, true);
    QThread::msleep(DecoderModbusRelay::kOvertakeMs + 20);
    check(b.urgent() == "0600800000", "all four off: 0, no read needed");
    b.answer("0600800000", 1);
    b.poll();
    b.told.clear();
    b.answer("03020000", 1);
    check(b.told.isEmpty(), "may be the inputs' late answer: does not count");
    b.poll();
    b.answer("03020000", 1);
    check(b.told.size() == 1, "the second does");
  }
  {
    Bench b("10IOA04");
    fresh(b, "0007");
    b.poll();
    b.answer("03020000", 1);   // the inputs
    b.poll();
    b.answer("03020007", 1);
    b.d.queueOff(0, false);
    check(b.urgent() == "0600800006", "relay 1 off");
    b.answer("0600800006", 1);
    check(b.poll() == "0300800001", "read, without an answer");
    b.d.queueOff(1, false);
    QThread::msleep(DecoderModbusRelay::kOvertakeMs + 20);
    check(b.urgent() == "0600800004", "relay 2 off too: relay 1 does not come on again");
    Bench c("10IOA04");
    fresh(c, "0007");
    for (int bit : { 0, 1, 2, 3 })
      c.d.queueOff(bit, true);
    check(c.urgent() == "0600800000", "all off: at once, nothing to read first");
  }
  {
    // an off sent again must not undo a newer on
    Bench b("MA01-XXCX0080");
    b.begin("03");
    b.d.queueOff(0, false);
    b.urgent();
    b.answer("0500000000");
    b.d.queueOff(0, false);
    b.d.queueRelay(0, true);
    check(b.urgent().isEmpty() && b.poll() == "050000ff00", "off again and on: on");
    b.answer("050000ff00");
    b.poll();
    b.answer("010103");
    check(b.urgent().isEmpty(), "and no off after it");
  }
  // whole connection: a 10IOA08 with relay 3 on
  Module module(1, 8, 8, QByteArray(), false);
  module.relays = 0x04;
  module.inputs = 0x80;
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Eletechsup 10IOA08 *" }, { "DMM/data-format", "ModbusRelay" },
                                       { "Port settings/device", module.port() } }));
  RelayCard *card = ctl.relayCard();
  check(card && card->channelCount() == 8, "10IOA08: 8 relays");
  if (!card)
    return;
  check(ctl.dmm()->open() && waitFor([&] { return card->state(7).known() && card->outputOn(2); }, 5000), "10IOA08 connected: R3 is on already");
  check(waitFor([&] { return ctl.lastReading(15).value == 1 && ctl.lastReading(14).value == 0; }, 3000) && module.writes.isEmpty(),
        "10IOA08: input 8, nothing switched by connecting");
  card->setArmed(true);
  card->requestOutput(0, true);
  card->requestOutput(7, true);
  check(waitFor([&] { return card->outputOn(0) && card->outputOn(7); }, 1900) && module.relays == 0x85, "10IOA08: two on, R3 stays");
  card->requestOutput(2, false);
  check(waitFor([&] { return !card->outputOn(2) && !card->offPending(); }, 1900) && module.relays == 0x81, "10IOA08: R3 off, the others stay");
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return module.relays == 0; }, 600) && waitFor([&] { return !card->offPending(); }, 2500), "10IOA08: the emergency off, confirmed");
  ctl.dmm()->close();
  // 8 chosen, a 10IOA04 answers: it refuses nothing, so the reading says it
  module.count = 4;
  QString error;
  QObject::connect(ctl.dmm(), &MeterConnection::error, ctl.dmm(), [&error](const QString &e) { error = e; });
  check(ctl.dmm()->open() && waitFor([&] { return error.contains("10IOA04"); }, 5000), "the wrong 10IOA says which it is: " + error);
  ctl.dmm()->close();
}

void testModule(bool tcp)
{
  const QString how = tcp ? "Modbus TCP: " : "RTU: ";
  Module module(5, 4, 2, "ME31-AAAX2240", tcp);
  module.relays = 0x04;
  module.inputs = 0x02;
  MeterController ctl;
  QVariantMap keys { { "DMM/model", "Ebyte ME31-AAAX2240 *" }, { "DMM/data-format", "ModbusRelay" },
                     { "Port settings/device", module.port() }, { "Port settings/modbus-address", 5 } };
  check(DeviceLibrary::entryKeys(keys).value("Port settings/modbus-address") == 5, how + "the address with the entry");
  ctl.configure(MeterSetup::fromKeys(keys));
  RelayCard *card = ctl.relayCard();
  check(card && card->channelCount() == 4 && card->readsBack(), how + "4 relays on the front");
  if (!card)
    return;
  check(ctl.dmm()->open() && waitFor([&] { return card->state(3).known() && card->outputOn(2); }, 5000), how + "connected: R3 is on already");
  check(waitFor([&] { return ctl.lastReading(5).value == 1 && ctl.lastReading(4).value == 0; }, 3000) && module.writes.isEmpty(),
        how + "the inputs 0 1, nothing switched by connecting");
  card->setArmed(true);
  for (int ch : { 0, 1, 3 })
    card->requestOutput(ch, true);
  check(waitFor([&] { return card->outputOn(0) && card->outputOn(1) && card->outputOn(3); }, 1900) && module.relays == 0x0f, how + "three on");
  module.writes.clear();
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return module.relays == 0; }, 600) && module.writes.size() == 1, how + "the emergency off: one command");
  check(waitFor([&] { return !card->offPending(); }, 2500), how + "confirmed");

  // a module without FC 15
  module.noAllOff = true;
  card->setArmed(true);
  for (int ch : { 0, 1, 2 })
    card->requestOutput(ch, true);
  check(waitFor([&] { return card->outputOn(0) && card->outputOn(1) && card->outputOn(2); }, 1900), how + "three on again");
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return module.relays == 0; }, 1200), how + "all off is refused: one by one");
  check(waitFor([&] { return !card->offPending(); }, 2500), how + "confirmed too");
  ctl.dmm()->close();
}

void testWrong()
{
  // 8 relays chosen, the module has 4 and says so
  Module module(32, 4, 0, "MA01-XACX0440", false);
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Ebyte MA01-XXCX0080 *" }, { "DMM/data-format", "ModbusRelay" },
                                       { "Port settings/device", module.port() } }));
  QString error;
  QObject::connect(ctl.dmm(), &MeterConnection::error, ctl.dmm(), [&error](const QString &e) { error = e; });
  check(ctl.dmm()->open(), "the wrong model: opened");
  check(waitFor([&] { return error.contains("MA01-XACX0440"); }, 5000), "it says which it is: " + error);
  ctl.dmm()->close();

  // the wrong address
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Ebyte MA01-XACX0440 *" }, { "DMM/data-format", "ModbusRelay" },
                                       { "Port settings/device", module.port() }, { "Port settings/modbus-address", 3 } }));
  check(ctl.dmm()->open() && waitFor([&] { return ctl.dmm()->linkState() == MeterConnection::LinkState::Timeout; }, 6000),
        "a wrong address: no data");
  ctl.dmm()->close();
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testDecoder();
  testOffs();
  testSilentOffs();
  testMoreRelays();
  testSilentModule();
  testRegisters();
  testModule(false);
  testModule(true);
  testWrong();
  if (failed == 0)
    qInfo() << "All Modbus relay tests passed.";
  else
    qWarning() << failed << "Modbus relay test(s) failed.";
  return failed == 0 ? 0 : 1;
}
