// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// The emergency off on its way to a real supply: a simulated Rigol DP712
// behind a raw SCPI socket on localhost, with MeterController and all in
// between. It arrives while the supply pauses, before a queue of settings,
// after the supply was silent, and an "on" that waited is never sent after
// the connection was lost (R26-01, 05, 06, 07).
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include "core/alarm.h"
#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/powersupply.h"
#include "device/metersetup.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/scpiserver.h"
#include "service/servicehost.h"
#include "testutil.h"

namespace
{
/// One channel. `delay`: ms before each answer; `silent`: hears nothing.
class FakeSupply : public QObject
{
public:
  FakeSupply()
  {
    server.listen(QHostAddress::LocalHost, 0);
    connect(&server, &QTcpServer::newConnection, this, [this]
    {
      client = server.nextPendingConnection();
      buffer.clear();
      connect(client, &QTcpSocket::readyRead, this, [this] { buffer += client->readAll(); next(); });
    });
  }
  void drop()
  {
    if (client)
      client->abort();
    client = nullptr;
  }

  QTcpServer server;
  QPointer<QTcpSocket> client;
  bool output = false;
  bool silent = false;
  int  delay = 0;
  double volts = 1;
  int  settings = 0;      ///< voltages set
  QByteArrayList outputs; ///< the commands that switch

private:
  // line after line, as a device does: what comes meanwhile waits
  void next()
  {
    if (busy)
      return;
    const qsizetype end = buffer.indexOf('\n');
    if (end < 0)
      return;
    const QByteArray line = buffer.left(end).trimmed().toUpper();
    buffer.remove(0, end + 1);
    const QByteArray answer = silent ? QByteArray() : run(line.startsWith(':') ? line.mid(1) : line);
    if (answer.isEmpty())
      return next();
    busy = true;
    QTimer::singleShot(delay, this, [this, answer]
    {
      busy = false;
      if (client)
        client->write(answer + '\n');
      next();
    });
  }
  QByteArray run(const QByteArray &line)
  {
    if (line == "OUTP ON" || line == "OUTP OFF")
    {
      output = line.endsWith("ON");
      outputs << line;
      return {};
    }
    if (line.startsWith("SOUR:VOLT "))
    {
      volts = line.mid(10).toDouble();
      ++settings;
      return {};
    }
    if (!line.endsWith('?'))
      return {};
    return line == "OUTP?" ? QByteArray(output ? "ON" : "OFF") : line == "OUTP:MODE?" ? QByteArray("CV")
           : line == "SOUR:VOLT?" ? QByteArray::number(volts, 'f', 3) : QByteArray("1.000");
  }
  QByteArray buffer;
  bool busy = false;
};
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  FakeSupply fake;
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Rigol DP712 *" },
                                       { "Port settings/device", QString("TCPIP 127.0.0.1:%1").arg(fake.server.serverPort()) } }));
  ctl.connectMeter(true);
  PowerSupply *psu = ctl.powerSupply();
  check(psu != nullptr, "a supply");
  if (!psu)
    return 1;
  OutputRegistry &reg = OutputRegistry::instance();
  auto connected = [&] { return psu->state(0).connected; };
  auto on = [&]
  {
    psu->requestOutput(0, true);
    return waitFor([&] { return fake.output && psu->state(0).output; }, 6000);
  };
  check(waitFor(connected, 6000), "connected");

  // the supply pauses just when off is pressed: several moments of the pause
  for (int pause : { 400, 700, 1300 })
  {
    check(on(), QString("pause of %1 ms: on first").arg(pause));
    fake.delay = pause;
    waitFor([] { return false; }, pause / 2);
    reg.allOff();
    waitFor([] { return false; }, 50);
    fake.delay = 0;
    check(waitFor([&] { return !fake.output && reg.offPending().isEmpty(); }, 5000) && !psu->state(0).output,
          QString("pause of %1 ms: off, and confirmed").arg(pause));
  }

  // always slow
  check(on(), "slow: on first");
  fake.delay = 450;
  reg.allOff();
  check(waitFor([&] { return !fake.output; }, 3000), "slow: off");
  check(waitFor([&] { return reg.offPending().isEmpty(); }, 8000), "slow: confirmed");
  fake.delay = 0;

  // a hundred settings wait: off goes first, they go no more
  check(waitFor(connected, 6000) && on(), "queue: on first");
  fake.settings = 0;
  for (int i = 0; i < 100; ++i)
    psu->requestValue(0, PowerSupply::Value::Voltage, 1 + i * 0.01);
  QElapsedTimer t;
  t.start();
  reg.allOff();
  check(waitFor([&] { return !fake.output; }, 5000) && t.elapsed() < 1500, QString("queue: off after %1 ms").arg(t.elapsed()));
  waitFor([] { return false; }, 1000);
  check(fake.settings < 10, QString("queue: %1 of 100 settings sent").arg(fake.settings));

  // an "on" that waits is not sent after the off
  fake.outputs.clear();
  psu->requestValue(0, PowerSupply::Value::Voltage, 2);
  psu->requestOutput(0, true);
  reg.allOff();
  waitFor([] { return false; }, 1500);
  check(!fake.output && !fake.outputs.contains("OUTP ON"), "an on that waited: not sent " + fake.outputs.join(','));

  // the supply is silent: not confirmed, and off as soon as it hears again
  check(on(), "silent: on first");
  fake.silent = true;
  waitFor([] { return false; }, 500);
  int late = 0;
  QObject::connect(&reg, &OutputRegistry::allOffLate, [&late] { ++late; });
  reg.allOff();
  check(waitFor([&] { return late == 1; }, 4000) && fake.output && !reg.offPending().isEmpty(), "silent: not confirmed");
  fake.silent = false;
  check(waitFor([&] { return !fake.output && reg.offPending().isEmpty(); }, 15000), "silent: off when it answers again");

  // on asked, the connection closed at once, off pressed meanwhile, connected again
  check(waitFor(connected, 10000), "reopen: connected");
  fake.outputs.clear();
  psu->requestOutput(0, true);
  ctl.connectMeter(false);
  reg.allOff();
  waitFor([] { return false; }, 300);
  ctl.connectMeter(true);
  check(waitFor([&] { return connected() && reg.offPending().isEmpty(); }, 10000), "reopen: connected, off confirmed");
  waitFor([] { return false; }, 1000);
  check(!fake.output && !fake.outputs.contains("OUTP ON"), "reopen: the old on never sent " + fake.outputs.join(','));

  // an alarm of a meter switches the supply's output off (Alarm::output);
  // a SCPI client without the permission for outputs may not set that
  {
    QTemporaryDir dir;
    DeviceLibrary lib(dir.path());
    FakeSupply other;
    const QString id = lib.add("Bench supply", { { "DMM/model", "Rigol DP712 *" },
                                                 { "Port settings/device", QString("TCPIP 127.0.0.1:%1").arg(other.server.serverPort()) } });
    const QString sim = lib.add("Bench sim", { { "DMM/model", "QtDMM Simulated meter" }, { "Port settings/device", "calc V/DC 1" } });
    DeviceSession session;
    session.setInstanceId("test");
    session.setConfigDir(dir.path());
    MeterController *dev = session.open(id);
    MeterController *meter = session.open(sim);
    PowerSupply *supply = dev ? dev->powerSupply() : nullptr;
    check(supply && meter, "alarm output: a supply and a meter");
    if (supply && meter)
    {
      check(waitFor([&] { return supply->state(0).connected; }, 6000), "alarm output: connected");
      supply->requestOutput(0, true);
      check(waitFor([&] { return other.output && supply->state(0).output; }, 6000), "alarm output: on first");
      auto ask = [&](const QByteArray &line) { return QString::fromLatin1(session.host()->scpi()->process(line)).trimmed(); };
      const QByteArray select = "INSTrument:SELect BENCH_SIM;:";
      ask(select + "QTDMM:ALAR:DEF {\"name\":\"cut\",\"condition\":\"above\",\"a\":1,\"output\":\"off\","
          "\"output-device\":\"device:" + id.toLatin1() + "\"}");
      check(ask("SYST:ERR?").startsWith("-203,") && meter->alarms()->alarms().isEmpty(),
            "alarm output: a client without the permission may not set it");
      Alarm cut;
      cut.name = "cut";
      cut.condition = Alarm::Above;
      cut.a = 1;
      cut.output = Alarm::OutputOff;
      cut.outputDevice = "device:" + id;
      meter->setAlarms({ cut });
      check(waitFor([&] { return !other.output && !supply->state(0).output; }, 8000), "alarm output: the alarm switched it off");
      ask(select + "QTDMM:ALAR:DEF {\"name\":\"cut\",\"condition\":\"above\",\"a\":2,\"output\":\"off\","
          "\"output-device\":\"device:" + id.toLatin1() + "\"}");
      check(ask("SYST:ERR?").startsWith("0,") && meter->alarms()->alarms().value(0).a == 2
            && meter->alarms()->alarms().value(0).output == Alarm::OutputOff,
            "alarm output: the same client may change the rest, the switching kept");
    }
  }

  // closing over SCPI does not take an off with it that is not confirmed (R26-19)
  ctl.connectMeter(false);
  {
    QTemporaryDir dir;
    DeviceLibrary lib(dir.path());
    FakeSupply other;
    const QString id = lib.add("Bench supply", { { "DMM/model", "Rigol DP712 *" },
                                                 { "Port settings/device", QString("TCPIP 127.0.0.1:%1").arg(other.server.serverPort()) } });
    DeviceSession session;
    session.setInstanceId("test");
    session.setConfigDir(dir.path());
    auto ask = [&](const QByteArray &line) { return QString::fromLatin1(session.host()->scpi()->process(line)).trimmed(); };
    MeterController *dev = session.open(id);
    PowerSupply *supply = dev ? dev->powerSupply() : nullptr;
    check(supply != nullptr, "close: a supply of My devices");
    if (supply)
    {
      check(waitFor([&] { return supply->state(0).connected; }, 6000), "close: connected");
      supply->requestOutput(0, true);
      check(waitFor([&] { return other.output && supply->state(0).output; }, 6000), "close: on first");
      // an output on: refused, it stays open and the client's leaving still reaches it (R33-01)
      const QByteArray closeOn = "QTDMM:DEV:CLOS \"" + id.toLatin1() + '"';
      ask(closeOn);
      const QString refused = ask("SYST:ERR?");
      check(refused.startsWith("-221,") && refused.contains("switch it off first") && session.controller("device:" + id) == dev && other.output,
            "close: refused while an output is on: " + refused);
      other.silent = true;
      reg.allOff();
      const QByteArray close = "QTDMM:DEV:CLOS \"" + id.toLatin1() + '"';
      ask(close);
      check(ask("SYST:ERR?").startsWith("-221,") && session.controller("device:" + id) == dev && dev->offPending(),
            "close: refused while the off is not confirmed");
      other.silent = false;
      check(waitFor([&] { return !dev->offPending(); }, 15000) && !other.output, "close: off and confirmed");
      ask(close);
      check(ask("SYST:ERR?").startsWith("0,") && !session.controller("device:" + id), "close: then it closes");
    }
  }

  if (failed == 0)
    qInfo() << "All tests of the emergency off passed.";
  return failed == 0 ? 0 : 1;
}
