// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DeviceLink: a device is connected while its link is; a timeout soon after
// a command is a supply settling and no lost link until the time is over,
// without settling (the generators) it is one at once.

#include <QCoreApplication>

#include "device/meterconnection.h"
#include "service/devicelink.h"
#include "testutil.h"

using LinkState = MeterConnection::LinkState;

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  constexpr int kSettleMs = 200;

  // never opened: the test says what the link does
  MeterConnection connection(nullptr);
  auto link = [&connection](LinkState state) { Q_EMIT connection.linkStateChanged(state, QString()); };

  int calls = 0;
  bool supplyOn = true, generatorOn = true, linkUp = true;
  DeviceLink supply(&connection, [&](bool on, bool up) { supplyOn = on; linkUp = up; ++calls; }, kSettleMs, nullptr);
  const DeviceLink generator(&connection, [&](bool on, bool) { generatorOn = on; }, 0, nullptr);
  check(calls == 1 && !supplyOn && !generatorOn && !linkUp, "closed: said at once, not connected");

  link(LinkState::Connecting);
  check(!supplyOn && !generatorOn, "connecting: not yet");
  link(LinkState::Connected);
  check(supplyOn && generatorOn, "connected");
  link(LinkState::Timeout);
  check(!supplyOn && !generatorOn, "a timeout with nothing sent: lost");

  link(LinkState::Connected);
  supply.sent();
  link(LinkState::Timeout);
  check(supplyOn && !generatorOn, "a timeout after a command: the supply settles, the generator is lost");
  check(!linkUp, "settling or not: the link is down, what was read may not hold");
  check(waitFor([&] { return !supplyOn; }, 2000), "still silent once the time is over: lost");

  link(LinkState::Connected);
  supply.sent();
  link(LinkState::Timeout);
  link(LinkState::Connected);
  waitFor([&] { return !supplyOn; }, 2 * kSettleMs);
  check(supplyOn, "it answered meanwhile: stays connected");

  supply.sent();
  link(LinkState::Error);
  check(!supplyOn, "the port gone: lost at once, settling or not");

  if (failed == 0)
    qInfo() << "All device link tests passed.";
  return failed == 0 ? 0 : 1;
}
