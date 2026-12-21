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

/// A module with @p relays coils and @p inputs discrete inputs.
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
  quint8     relays = 0;
  quint8     inputs = 0;
  QList<QByteArray> writes;      ///< PDUs that switch

private:
  void got(QTcpSocket *client, const QByteArray &bytes)
  {
    const auto r = m_tcp ? Modbus::parseTcp(bytes) : Modbus::parseRtu(bytes);
    if (!r || r->unit != unit)
      return;
    const QByteArray pdu = answer(QByteArray(1, char(r->function)) + r->data);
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
    switch (pdu[0])
    {
      case Modbus::ReadCoils:
      case Modbus::ReadDiscreteInputs:
        if (first + n > (pdu[0] == Modbus::ReadCoils ? count : inputCount))
          return refuse(pdu[0], 2);
        return pdu.first(1) + '\x01' + char(pdu[0] == Modbus::ReadCoils ? relays : inputs);
      case Modbus::WriteSingleCoil:
        writes << pdu;
        relays = quint8(n ? relays | (1u << first) : relays & ~(1u << first));
        return pdu;
      case Modbus::WriteMultipleCoils:
        writes << pdu;
        if (noAllOff)
          return refuse(pdu[0], 1);
        relays = quint8(pdu[6]);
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
  QStringList refused;
  explicit Bench(const QString &model)
  {
    d.setModel(model);
    QObject::connect(&d, &RelayDecoder::relayStates, &d, [this](quint32 bits, quint32 settled) { told << std::pair { bits, settled & 0xffu }; });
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
  check(modules == 19, "5 ME31, 7 MA01, 7 MA02");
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
  testModule(false);
  testModule(true);
  testWrong();
  if (failed == 0)
    qInfo() << "All Modbus relay tests passed.";
  else
    qWarning() << failed << "Modbus relay test(s) failed.";
  return failed == 0 ? 0 : 1;
}
