// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// An output goes on only when what it puts out is read (OutputDevice::Reading,
// R36-03): a supply switched off and on behind an open port has other
// setpoints than the ones QtDMM read before.

#include <QAbstractButton>
#include <QApplication>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QToolButton>

#include <cmath>

#include "core/devicelibrary.h"
#include "core/electronicload.h"
#include "core/powersupply.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/scpiserver.h"
#include "service/servicehost.h"
#include "ui/psufrontpanel.h"
#include "fakesupply.h"
#include "outputready.h"
#include "testutil.h"

namespace
{
using Reading = OutputDevice::Reading;
using Value = PowerSupply::Value;

struct Bench
{
  explicit Bench(const QString &model = "Rigol DP712 *")
  {
    session.setInstanceId("test");
    session.setConfigDir(dir.path());
    id = lib.add("Supply", { { "DMM/model", model },
                             { "Port settings/device", QString("TCPIP 127.0.0.1:%1").arg(fake.server.serverPort()) } });
    ctl = session.open(id);
    psu = ctl ? ctl->powerSupply() : nullptr;
    check(psu != nullptr, "a supply");
    session.host()->scpi()->setOutputControl(true);
    QObject::connect(ctl, &MeterController::error, ctl, [this](const QString &e) { errors << e; });
  }
  double volts() const { return psu->state(0).at(Value::Voltage).value; }
  QString ask(const QByteArray &line) { return QString::fromLatin1(session.host()->scpi()->process(line)).trimmed(); }
  void alarm() { Q_EMIT ctl->outputRequested("device:" + id, 0, true, "Alarm Cold"); }

  QTemporaryDir dir;
  FakeSupply fake;
  DeviceLibrary lib{ dir.path() };
  DeviceSession session;
  QString id;
  MeterController *ctl = nullptr;
  PowerSupply *psu = nullptr;
  QStringList errors;
};

/// Away, and back with 12 V: by silence, or with an answer from before it.
enum class Away { Lost, Settling, LateAnswer };

void testBack(Away how, int delay)
{
  const QString what = QString("%1, %2 ms").arg(how == Away::Lost ? "silent" : how == Away::Settling ? "silent after a setpoint" : "an old answer").arg(delay);
  Bench b;
  if (!b.psu)
    return;
  b.fake.volts = 3.3;
  check(waitFor([&] { return outputReady(b.psu); }, 9000) && b.volts() == 3.3, what + ": read after connecting");
  b.fake.delay = delay;
  if (how == Away::Settling)
    b.psu->requestValue(0, Value::Voltage, 3.3);
  waitFor([] { return false; }, 300);
  if (how == Away::LateAnswer)
    b.fake.delay = 4600;   // the one under way: what it was before
  else
    b.fake.silent = true;
  check(waitFor([&] { return b.psu->reading(0) == Reading::Waiting; }, 9000) && std::isnan(b.volts()), what + ": away, the old voltage is not known any more");
  check(how != Away::Settling || b.psu->isConnected(0), what + ": it may still settle");
  check(!b.psu->requestOutput(0, true, true) && b.psu->requestOutput(0, false), what + ": no on, always an off");
  b.fake.volts = 12;
  b.fake.delay = delay;
  b.fake.silent = false;
  b.fake.outputs.clear();
  // everybody tries all the time: it goes on only with what it has now
  double known = -1;
  const bool on = waitFor([&]
  {
    b.alarm();
    if (b.fake.outputs.contains("OUTP ON") || b.psu->requestOutput(0, true))
    {
      known = b.volts();
      return true;
    }
    return false;
  }, 20000);
  check(on && known == 12, what + QString(": on with %1 V known").arg(known));
  check(b.errors.join(' ').contains("its setpoints are not read yet") || b.errors.join(' ').contains("not switched on"), what + ": the alarm said why");
  b.psu->requestOutput(0, false);
  check(waitFor([&] { return !b.fake.output && !b.psu->offPending(); }, 9000), what + ": off at last");
}

/// Its voltage is never told: a person may, nobody else.
void testSilent()
{
  Bench b;
  if (!b.psu)
    return;
  b.fake.mute = "SOUR:VOLT?";
  PsuFrontPanel panel(b.psu);
  auto outKey = [&panel] { return panel.outputKey(0); };
  check(waitFor([&] { return b.psu->isConnected(0); }, 9000) && outKey() && !outKey()->isEnabled()
          && outKey()->toolTip().contains("Reading the setpoints first"), "the front: OUT waits for the setpoints, and says so");
  b.errors.clear();
  b.alarm();
  check(b.errors.value(0).contains("its setpoints are not read yet"), "an alarm: refused, with the reason: " + b.errors.join('|'));
  check(waitFor([&] { return b.psu->reading(0) == Reading::Silent; }, 15000), "asked some times, then known not to be told");
  check(outKey() && outKey()->isEnabled() && outKey()->toolTip().contains("does not tell"), "the front: OUT again, and says so");
  b.errors.clear();
  b.alarm();
  check(b.errors.value(0).contains("does not tell its setpoints"), "an alarm: still refused: " + b.errors.join('|'));
  b.ask("INST:SEL \"Supply\";:OUTP ON");
  const QString error = b.ask("SYST:ERR?");
  check(error.startsWith("-240,") && error.contains("does not tell"), "a client: refused: " + error);
  // the front asks, ARMed too
  b.psu->setArmed(true);
  panel.outputKey(0)->click();
  QMessageBox *question = nullptr;
  for (QWidget *w : QApplication::topLevelWidgets())
    if (auto *box = qobject_cast<QMessageBox *>(w); box && box->isVisible())
      question = box;
  check(question && question->text().contains("does not tell its setpoints") && !b.fake.outputs.contains("OUTP ON"), "ARMed: asks all the same");
  if (question)
    question->button(QMessageBox::Yes)->click();
  // behind the last question it does not answer
  check(waitFor([&] { return b.fake.output; }, 9000), "a person may");
}

/// A script right after connecting: refused, or with *OPC? before it right.
void testScript()
{
  Bench b;
  if (!b.psu)
    return;
  b.fake.delay = 100;
  check(waitFor([&] { return b.psu->isConnected(0); }, 9000), "a client: connected");
  check(b.psu->isReading(), "a client: still reading");
  b.ask("INST:SEL \"Supply\";:OUTP ON");
  const QString error = b.ask("SYST:ERR?");
  check(error.startsWith("-240,") && error.contains("*OPC?"), "a client: refused, and told how to wait: " + error);
  b.ask("INST:SEL \"Supply\";*OPC?;:OUTP ON;*OPC?");
  const QString none = b.ask("SYST:ERR?");
  check(none.startsWith("0,") && b.fake.output, "*OPC? waits, then it goes on: " + none);
}

/// The client goes while its *OPC? waits for the setpoints: what comes behind
/// switches nothing on, nobody is there to switch it off (R36-06).
void testGone(bool hold)
{
  Bench b;
  if (!b.psu)
    return;
  const QString what = hold ? "gone, but holds" : "gone while it waits";
  b.fake.delay = 200;
  check(waitFor([&] { return b.psu->isConnected(0); }, 9000) && b.psu->isReading(), what + ": still reading");
  constexpr quintptr kClient = 77;
  const ScpiEndpoint ep = b.session.host()->scpi()->endpoint();
  if (hold)
    ep.run("QTDMM:REM:HOLD ON", kClient);
  QTimer::singleShot(100, b.psu, [&] { ep.gone(kClient); });
  ep.run("INST:SEL \"Supply\";*OPC?;:OUTP ON;*OPC?\n:OUTP ON", kClient);
  waitFor([] { return false; }, 1500);
  check(b.fake.outputs.contains("OUTP ON") == hold && b.fake.output == hold, what + ": " + b.fake.outputs.join(','));
  check(b.session.host()->scpi()->remoteClients() == 0, what + ": no client left behind");
  b.fake.delay = 0;
  ep.run("INST:SEL \"Supply\";*OPC?;:OUTP ON;*OPC?", kClient);
  check(b.fake.output, what + ": another one with its number may");
  ep.gone(kClient);
  check(waitFor([&] { return !b.fake.output; }, 5000), what + ": and that goes off with it");
}

/// Four channels, one after the other, the one wanted first.
class TestSupply final : public PowerSupply
{
public:
  TestSupply() { channelsChanged(); }
  int channelCount() const override { return 4; }
  ChannelInfo channel(int) const override { ChannelInfo i; i.caps = SetVoltage | SetCurrent; return i; }
  void link(bool up) { setConnected(up, up); }
  void tell(int ch) { confirmOutput(ch, false); tellValues(ch); }
  void tellValues(int ch) { confirmValue(ch, Value::Voltage, 1); confirmValue(ch, Value::Current, 1); }
  QList<int> asked;

protected:
  void sendValue(int, Value, double) override {}
  void sendOutput(int, bool) override {}
  void askFor(int ch, quint32) override { asked << ch; }
};

void testChannels()
{
  TestSupply supply;
  supply.link(false);
  supply.link(true);
  check(supply.asked == QList<int>({ 0 }), "four channels: one question of the first");
  supply.readSoon(2);
  check(supply.asked == QList<int>({ 0, 2 }), "the third wanted: next");
  supply.tell(2);
  check(supply.reading(2) == Reading::Done && supply.asked == QList<int>({ 0, 2, 2, 2, 0 }), "all of it, then the first again");
  supply.tell(0);
  supply.tell(1);
  supply.tell(3);
  check(supply.reading(3) == Reading::Done && !supply.isReading() && supply.asked.size() == 13, "all read, each asked once more at most");
}

/// A load: the setpoint by its mode, also when the mode changes later.
class TestLoad final : public ElectronicLoad
{
public:
  TestLoad() { channelsChanged(); }
  int channelCount() const override { return 1; }
  ChannelInfo channel(int) const override { ChannelInfo i; i.name = "CH1"; i.modes = 0xF; return i; }
  void link(bool up) { setConnected(up, up); }
  void tell(Value v, double value) { confirmValue(0, v, value); }
  void tellInput(bool on) { confirmOutput(0, on); }
  void tellOther() { setOtherMode(0, "LIST"); confirmValue(0, Value::Mode, kNone); }
  QList<quint32> asked;

protected:
  void sendValue(int, Value, double) override {}
  void sendOutput(int, bool) override {}
  void askFor(int, quint32 what) override { asked << what; }
};

void testLoad()
{
  using V = ElectronicLoad::Value;
  auto bit = [](V v) { return 1u << int(v); };
  TestLoad load;
  check(load.reading(0) == Reading::Done, "a load without a link (simulated): nothing to read");
  load.link(false);
  load.tellInput(false);
  load.link(true);
  const quint32 input = 1u << 31;
  check(load.reading(0) == Reading::Waiting && load.asked == QList<quint32>({ input }), "the input asked; what came before the link does not count");
  load.tellInput(false);
  check(load.asked.value(1) == bit(V::Mode), "then the mode");
  load.tell(V::Mode, int(ElectronicLoad::Mode::CV));
  check(load.reading(0) == Reading::Waiting && load.asked.value(2) == bit(V::Voltage), "CV: its voltage");
  load.tell(V::Current, 1);
  check(load.reading(0) == Reading::Waiting && load.asked.size() == 3, "the current is not it, nothing asked twice");
  load.tell(V::Voltage, 5);
  check(load.reading(0) == Reading::Done, "the voltage is");
  load.tell(V::Mode, int(ElectronicLoad::Mode::CP));
  check(load.reading(0) == Reading::Waiting && load.asked.value(3) == bit(V::Power), "CP chosen on the load: the power asked");
  load.tell(V::Power, 2);
  check(load.reading(0) == Reading::Done, "read again");
  load.tell(V::Mode, int(ElectronicLoad::Mode::CC));
  check(load.reading(0) == Reading::Done, "CC: its current was read already");
  load.link(false);
  load.link(true);
  load.tellInput(false);
  load.tellOther();
  check(load.reading(0) == Reading::Done, "a list runs it: no setpoint to read");

  // away again and again: only the question under way had its chance (R36-08)
  for (int i = 0; i < OutputDevice::kReadTries; ++i)
  {
    load.link(false);
    load.link(true);
  }
  load.link(false);
  load.asked.clear();
  load.link(true);
  check(load.asked.value(0) == bit(V::Mode) && load.reading(0) == Reading::Waiting, "the input not told three times: the mode asked all the same");
  load.tellOther();
  check(load.reading(0) == Reading::Silent, "then only the input is missing");
  load.link(false);   // nothing was asked: really away
  load.asked.clear();
  load.link(true);
  check(load.asked == QList<quint32>({ input }), "asked for the input again");
}

/// Four channels that tell nothing: a person need not wait for every question.
void testQuiet()
{
  TestSupply supply;
  supply.link(false);
  supply.link(true);
  QElapsedTimer t;
  t.start();
  check(waitFor([&] { return supply.reading(3) == Reading::Silent; }, 20000) && t.elapsed() > 7000 && t.elapsed() < 13000,
        QString("nothing told: silent after %1 ms").arg(t.elapsed()));
  const qsizetype asked = supply.asked.size();
  check(!supply.requestOutput(3, true) && supply.requestOutput(3, true, true), "a person may, nobody else");
  check(waitFor([&] { return supply.asked.size() > asked; }, 9000), "the rest is still asked");
  supply.tell(3);
  check(supply.reading(3) == Reading::Done && supply.reading(0) == Reading::Waiting, "one tells: the others are waited for again");

  // the others told again and again, as the plan does: no more time for it
  TestSupply busy;
  busy.link(false);
  busy.link(true);
  QTimer plan;
  QObject::connect(&plan, &QTimer::timeout, &busy, [&] { for (int ch = 0; ch < 4; ++ch) busy.tellValues(ch); });
  plan.start(200);
  check(waitFor([&] { return busy.reading(0) == Reading::Silent; }, 12000), "only the output not told, the rest all the time: silent");

  // a load that never told its mode: known over a short gap, which its own
  // questions may bring about (R36-12), not when it was really away
  TestLoad load;
  load.link(false);
  load.link(true);
  load.tellInput(false);
  check(waitFor([&] { return load.reading(0) == Reading::Silent; }, 20000), "its mode not told: silent");
  load.link(false);
  load.link(true);
  load.tellInput(false);
  check(load.reading(0) == Reading::Silent, "a short gap: still known");
  load.link(false);
  waitFor([] { return false; }, OutputDevice::kAwayMs + 100);
  load.link(true);
  load.tellInput(false);
  check(load.reading(0) == Reading::Waiting, "really away: asked for the mode again");
}

/// Two questions in a row it does not know: read and switched on by a person
/// all the same, and not "no data" again and again (R36-12).
void testUnknown()
{
  Bench b;
  if (!b.psu)
    return;
  b.fake.mute = "SOUR:VOLT?,SOUR:CURR?";
  check(waitFor([&] { return b.psu->reading(0) == Reading::Silent; }, 25000), "two not told: silent");
  waitFor([] { return false; }, 5000);
  int silent = 0, all = 0;
  QTimer look;   // as often under load
  QObject::connect(&look, &QTimer::timeout, b.psu, [&] { ++all; silent += b.psu->reading(0) == Reading::Silent; });
  look.start(100);
  waitFor([] { return false; }, 15000);
  look.stop();
  check(all > 20 && silent > all * 7 / 10, QString("two not told: stays so, %1 of %2 looks").arg(silent).arg(all));
}

/// Two channels switched on in one line: both are waited for (R36-11).
void testTwoChannels()
{
  Bench b("Rigol DP832 *");
  if (!b.psu)
    return;
  b.fake.delay = 50;
  check(waitFor([&] { return b.psu->isConnected(1); }, 9000) && b.psu->isReading(), "two channels: still reading");
  b.ask("INST:SEL \"Supply\";*OPC?;:OUTP1 ON;:OUTP2 ON;*OPC?");
  const QString outputs = b.fake.lines.join(',');
  check(outputs.contains("NSEL 1;:OUTP ON") && outputs.contains("NSEL 2;:OUTP ON"), "two channels: both go on: " + outputs + ' ' + b.ask("SYST:ERR?"));
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  const QString part = app.arguments().value(1);
  if (part == "back")
    for (int delay : { 20, 300, 600 })
      testBack(Away::Lost, delay);
  else if (part == "settling")
    testBack(Away::Settling, 20);
  else if (part == "late")
    testBack(Away::LateAnswer, 20);
  else if (part == "gone")
  {
    testGone(false);
    testGone(true);
  }
  else if (part == "rest")
  {
    testLoad();
    testChannels();
    testScript();
    testSilent();
  }
  else if (part == "unknown")
  {
    testQuiet();
    testUnknown();
    testTwoChannels();
  }
  else
    check(false, "which part? back, settling, late, gone, unknown, rest");
  if (failed == 0)
    qInfo() << "All tests of reading before on passed:" << part;
  return failed == 0 ? 0 : 1;
}
