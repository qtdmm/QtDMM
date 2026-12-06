// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// InstanceChannel: a second start with the same settings file reaches the
// running instance and asks it to come to the front; another file does not.
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include "service/instancechannel.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir dir;
  const QString mine = dir.path() + "/QtDMM.conf";
  const QString other = dir.path() + "/QtDMM_lab.conf";

  check(InstanceChannel::serverName(mine) == InstanceChannel::serverName(dir.path() + "/./QtDMM.conf"), "same file, same name");
  check(InstanceChannel::serverName(mine) != InstanceChannel::serverName(other), "another file, another name");

  check(!InstanceChannel::requestRaise(mine, {}, 200), "nobody listening: no answer");

  InstanceChannel channel;
  QStringList raised;
  check(channel.listen(mine, [&raised](const QString &token) { raised << token; }), "listens");

  // the asking side blocks, so it runs in a thread of its own
  bool answered = false;
  QThread *asker = QThread::create([&] { answered = InstanceChannel::requestRaise(mine, "tok-123"); });
  asker->start();
  check(waitFor([&] { return asker->isFinished(); }), "the request ends");
  delete asker;
  check(answered, "the running instance answers");
  check(raised == QStringList({ "tok-123" }), "raised once with the token: " + raised.join(","));

  QThread *plain = QThread::create([&] { answered = InstanceChannel::requestRaise(mine); });
  plain->start();
  check(waitFor([&] { return plain->isFinished(); }), "the second request ends");
  delete plain;
  check(answered && raised.size() == 2 && raised.last().isEmpty(), "no token: an empty one");

  QThread *wrong = QThread::create([&] { answered = InstanceChannel::requestRaise(other, {}, 200); });
  wrong->start();
  check(waitFor([&] { return wrong->isFinished(); }), "the third request ends");
  delete wrong;
  check(!answered && raised.size() == 2, "another settings file: not this instance");

  return failed == 0 ? 0 : 1;
}
