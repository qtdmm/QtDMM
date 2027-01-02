// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// OutputGuard without the main window: a status bar, a session and simulated
// supplies on localhost. What must hold: nothing is said to be off that has
// not confirmed it, and no device is closed with an output on unnoticed.
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QToolButton>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/powersupply.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/scpiserver.h"
#include "service/servicehost.h"
#include "ui/elidedlabel.h"
#include "ui/outputguard.h"
#include "fakesupply.h"
#include "outputready.h"
#include "testutil.h"

namespace
{
struct Bench
{
  Bench()
  {
    session.setInstanceId("test");
    session.setConfigDir(dir.path());
  }
  /// Opens a supply of @p name behind @p fake; its id.
  QString open(const QString &name, const FakeSupply &fake)
  {
    const QString id = lib.add(name, { { "DMM/model", "Rigol DP712 *" },
                                       { "Port settings/device", QString("TCPIP 127.0.0.1:%1").arg(fake.server.serverPort()) } });
    session.open(id);
    const PowerSupply *psu = supply(id);
    check(psu && waitFor([&] { return outputReady(psu); }, 6000), name + ": connected");
    return id;
  }
  MeterController *ctl(const QString &id) const { return session.controller("device:" + id); }
  PowerSupply *supply(const QString &id) const { return ctl(id) ? ctl(id)->powerSupply() : nullptr; }
  bool on(const QString &id, const FakeSupply &fake) const
  {
    supply(id)->requestOutput(0, true);
    return waitFor([&] { return fake.output && supply(id)->outputOn(0); }, 6000);
  }

  QTemporaryDir dir;
  DeviceLibrary lib{ dir.path() };
  DeviceSession session;
};

void ctrlPause(QWidget *to)
{
  QKeyEvent press(QEvent::KeyPress, Qt::Key_Pause, Qt::ControlModifier);
  QApplication::sendEvent(to, &press);
}

/// The key and the red field: said to be off only once it is.
void testEmergencyOff()
{
  FakeSupply fake;
  Bench bench;
  QStatusBar bar;
  bar.show();
  OutputGuard guard(&bench.session, &bar);
  bar.addPermanentWidget(guard.warning());
  bar.addPermanentWidget(guard.button());
  check(guard.button()->isHidden() && guard.warning()->isHidden(), "no device with outputs: no key, no field");

  bench.session.host()->scpi()->setOutputControl(true);
  const QString id = bench.open("Bench supply", fake);
  check(!guard.button()->isHidden(), "a supply open: the key is there");

  // Ctrl+Pause, also in a modal dialog
  check(bench.on(id, fake), "on");
  QDialog dialog;
  dialog.setModal(true);
  dialog.show();
  ctrlPause(&dialog);
  check(bar.currentMessage() == "Switching all outputs off ...", "asked, not claimed: " + bar.currentMessage());
  check(waitFor([&] { return bar.currentMessage() == "All outputs off"; }, 2400) && !fake.output, "off, then said so: " + bar.currentMessage());
  check(bench.session.host()->scpi()->remoteLocked(), "SCPI clients are locked");
  dialog.hide();

  // on again: "All outputs off" is not true any more
  check(bench.on(id, fake) && bar.currentMessage().isEmpty(), "on again: the message is gone: " + bar.currentMessage());

  // it hears nothing: named in red, never said to be off
  fake.silent = true;
  guard.button()->click();
  check(waitFor([&] { return !guard.warning()->isHidden(); }, OutputRegistry::kConfirmMs + 1500)
          && guard.warning()->fullText() == "NOT CONFIRMED OFF: Bench supply" && bar.currentMessage().isEmpty() && fake.output,
        "silent: the red field: " + guard.warning()->fullText() + " / " + bar.currentMessage());
  fake.silent = false;
  check(waitFor([&] { return guard.warning()->isHidden(); }, 9000) && !fake.output, "it hears again: off, the field goes");
}

/// Before a device is closed.
void testClosing()
{
  FakeSupply first, second;
  Bench bench;
  QStatusBar bar;
  OutputGuard guard(&bench.session, &bar);
  const QString a = bench.open("First", first);
  const QString b = bench.open("Second", second);

  // the names of what is on: a hidden one too, one going off not
  check(OutputGuard::onNames(bench.ctl(a)).isEmpty() && OutputGuard::onNames(nullptr).isEmpty(), "off: no names");
  check(bench.on(a, first) && bench.on(b, second), "both on");
  check(OutputGuard::onNames(bench.ctl(a)) == QStringList({ "CH1" }), "on: " + OutputGuard::onNames(bench.ctl(a)).join(','));
  PowerSupply::ChannelSettings hidden = bench.supply(a)->settings(0);
  hidden.shown = false;
  bench.supply(a)->setSettings(0, hidden);
  check(OutputGuard::onNames(bench.ctl(a)) == QStringList({ "CH1 (hidden)" }), "hidden and on: " + OutputGuard::onNames(bench.ctl(a)).join(','));

  // both off, the hidden one as well; nobody to warn of
  QStringList notOff = OutputGuard::offBeforeClose(bench.session.controllers());
  check(notOff.isEmpty() && !first.output && !second.output, "both off before closing: " + notOff.join(','));
  bench.supply(a)->setSettings(0, PowerSupply::ChannelSettings());

  // one is silent: named, after its time and not later
  check(bench.on(a, first) && bench.on(b, second), "both on again");
  second.silent = true;
  QElapsedTimer t;
  t.start();
  notOff = OutputGuard::offBeforeClose(bench.session.controllers());
  check(notOff == QStringList({ "Second" }) && !first.output && second.output, "one silent: named: " + notOff.join(','));
  // a coarse timer may be 5 % early
  check(t.elapsed() >= OutputGuard::kWaitMs * 9 / 10 && t.elapsed() < OutputGuard::kWaitMs + 1500, QString("waited %1 ms").arg(t.elapsed()));
  check(OutputGuard::onNames(bench.ctl(b)).isEmpty(), "asked off already: not named as on");

  // closing it says so, with the output, and closes it all the same
  QList<int> channels;
  notOff = guard.closeDevice(b, &channels);
  check(notOff == QStringList({ "Second" }) && channels == QList<int>({ 0 }) && !bench.ctl(b), "closed unconfirmed: said, with its output");
  check(guard.closeDevice(a).isEmpty() && !bench.ctl(a), "the other closes at once");
}

/// At the end of the program: what a client switched on goes off.
void testEnd()
{
  FakeSupply fake;
  Bench bench;
  QStatusBar bar;
  OutputGuard guard(&bench.session, &bar);
  const QString id = bench.open("Bench supply", fake);
  check(guard.endRemoteControl().isEmpty(), "nothing on: nothing to say");
  // what an alarm switched on goes off, what a person did stays
  check(bench.on(id, fake), "on by hand");
  check(guard.endRemoteControl().isEmpty() && fake.output && !bench.supply(id)->offPending(), "by hand: stays on");
  check(bench.supply(id)->switchOnBy(0, "Alarm Cold") && bench.supply(id)->onByAlarm().isEmpty(), "on already: an alarm's on changes nothing");
  check(guard.endRemoteControl().isEmpty() && fake.output, "... it stays on as well");
  bench.supply(id)->requestOutput(0, false);
  check(waitFor([&] { return !fake.output && !bench.supply(id)->outputOn(0); }, 4000), "off by hand");
  check(bench.supply(id)->switchOnBy(0, "Alarm Cold") && waitFor([&] { return fake.output && bench.supply(id)->outputOn(0); }, 6000),
        "on by an alarm");
  check(guard.endRemoteControl().isEmpty() && !fake.output && bench.session.host()->scpi()->remoteLocked(),
        "by an alarm: off, and none switches on any more");
  check(bench.on(id, fake), "on");
  fake.silent = true;
  bench.supply(id)->switchOff(0);
  check(guard.endRemoteControl() == QStringList({ "Bench supply" }), "an off not confirmed: named");
}

/// A SCPI client goes: what it switched on is said to be off once it is (E2).
void testClientGone()
{
  FakeSupply fake;
  Bench bench;
  QStatusBar bar;
  bar.show();
  OutputGuard guard(&bench.session, &bar);
  bar.addPermanentWidget(guard.warning());
  ScpiServer *scpi = bench.session.host()->scpi();
  scpi->setOutputControl(true);
  const QString id = bench.open("Bench supply", fake);
  const ScpiEndpoint ep = scpi->endpoint();
  auto onBy = [&](int client)
  {
    ep.run("INST:SEL \"Bench supply\";:OUTP ON", client);
    return waitFor([&] { return fake.output && bench.supply(id)->outputOn(0); }, 6000);
  };
  check(onBy(11), "switched on by a client");
  ep.gone(11);
  check(bar.currentMessage().startsWith("A script disconnected: switching 1"), "gone: asked, not claimed: " + bar.currentMessage());
  check(waitFor([&] { return bar.currentMessage().endsWith("are off"); }, 2400) && !fake.output, "off, then said so: " + bar.currentMessage());

  check(onBy(12), "on by the next one");
  fake.silent = true;
  ep.gone(12);
  bool claimed = false;
  check(waitFor([&] { claimed = claimed || bar.currentMessage().endsWith("are off"); return !guard.warning()->isHidden(); }, ScpiServer::kOffConfirmMs + 1500)
          && !claimed && fake.output && guard.warning()->fullText().contains("Bench supply"),
        "silent: never said to be off, but named in red: " + guard.warning()->fullText());
  fake.silent = false;
  check(waitFor([&] { return guard.warning()->isHidden(); }, 9000) && !fake.output, "it hears again: off, the field goes");
}

/// Two outputs of a client that left, and what may not be said of them.
void testClientGoneMixed()
{
  FakeSupply first, second;
  Bench bench;
  QStatusBar bar;
  bar.show();
  OutputGuard guard(&bench.session, &bar);
  bar.addPermanentWidget(guard.warning());
  ScpiServer *scpi = bench.session.host()->scpi();
  scpi->setOutputControl(true);
  QString a = bench.open("First", first);
  const QString b = bench.open("Second", second);
  const ScpiEndpoint ep = scpi->endpoint();
  auto claimed = [&bar] { return bar.currentMessage().endsWith("are off"); };
  auto bothOn = [&](int client)
  {
    ep.run("INST:SEL \"First\";:OUTP ON", client);
    ep.run("INST:SEL \"Second\";:OUTP ON", client);
    return waitFor([&] { return bench.supply(a)->outputOn(0) && bench.supply(b)->outputOn(0); }, 6000);
  };

  // one goes on again, the other is silent: that one is named all the same
  check(bothOn(21), "both on");
  second.silent = true;
  ep.gone(21);
  bench.supply(a)->requestOutput(0, true);
  bool said = false;
  check(waitFor([&] { said = said || claimed(); return !guard.warning()->isHidden(); }, ScpiServer::kOffConfirmMs + 1500)
          && guard.warning()->fullText() == "NOT CONFIRMED OFF: Second" && !said,
        "one on again, one silent: named: " + guard.warning()->fullText());
  second.silent = false;
  // off is confirmed before the first reading: till then it counts as away,
  // and no "on" is taken
  check(waitFor([&] { return guard.warning()->isHidden() && !second.output && outputReady(bench.supply(b)); }, 9000), "it hears again");

  // the same with one closed meanwhile
  check(bothOn(22), "both on again");
  second.silent = true;
  ep.gone(22);
  bench.session.close(a);
  said = false;
  check(waitFor([&] { said = said || claimed(); return !guard.warning()->isHidden(); }, ScpiServer::kOffConfirmMs + 1500) && !said,
        "one closed, one silent: named: " + guard.warning()->fullText());
  second.silent = false;
  check(waitFor([&] { return guard.warning()->isHidden() && !second.output && outputReady(bench.supply(b)); }, 9000), "it hears again, too");

  // the next client switches it on before the first "on" was read back
  second.delay = 250;
  ep.run("INST:SEL \"Second\";:OUTP ON", 23);
  ep.gone(23);
  ep.run("INST:SEL \"Second\";:OUTP ON", 24);
  said = false;
  waitFor([&] { said = said || claimed(); return bench.supply(b)->outputOn(0); }, 6000);
  check(!said && second.output, "on again at once: not said to be off: " + bar.currentMessage());

  // the emergency off comes in between: its word stays
  ep.gone(24);
  guard.allOff();
  check(waitFor([&] { return bar.currentMessage() == "All outputs off"; }, 5000), "the emergency off: " + bar.currentMessage());
  waitFor([] { return false; }, 200);
  check(bar.currentMessage() == "All outputs off", "and it stays: " + bar.currentMessage());
}

/// The window goes: the status bar first, the devices after it.
void testLifetime()
{
  FakeSupply fake;
  Bench bench;
  auto *bar = new QStatusBar;
  auto *guard = new OutputGuard(&bench.session, bar);
  const QString id = bench.open("Bench supply", fake);
  check(bench.on(id, fake), "on");
  // with the red field shown: what the device says next would refresh it
  fake.silent = true;
  guard->allOff();
  check(waitFor([&] { return guard->warning()->isVisibleTo(bar); }, OutputRegistry::kConfirmMs + 1500), "the red field is shown");
  delete bar;
  fake.silent = false;
  QWidget w;
  ctrlPause(&w);
  bench.supply(id)->switchOff(0);
  check(waitFor([&] { return !fake.output && !bench.supply(id)->offPending(); }, 6000), "the devices go on without it");
  bench.session.close(id);
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testEmergencyOff();
  testClosing();
  testEnd();
  testClientGone();
  testClientGoneMixed();
  testLifetime();
  if (failed == 0)
    qInfo() << "All output guard tests passed.";
  return failed == 0 ? 0 : 1;
}
