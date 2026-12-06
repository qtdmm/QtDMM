// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// Companion programs (DmmDecoder::companion()): the Exec line of a desktop
// entry, the local address check, and MeterConnection starting the program
// on open() when its port does not answer - once, not at every retry.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>

#include "device/companion.h"
#include "device/meterconnection.h"
#include "testutil.h"

namespace
{
quint16 freePort()
{
  QTcpServer probe;
  probe.listen(QHostAddress::LocalHost, 0);
  return probe.serverPort();   // closed again when it goes
}
}   // namespace

int main(int argc, char **argv)
{
  // the applications folder of this test only, set before Qt reads it
  QTemporaryDir data;
  qputenv("XDG_DATA_HOME", data.path().toUtf8());
  qputenv("XDG_DATA_DIRS", data.path().toUtf8());
  QCoreApplication app(argc, argv);

  // --- the Exec value as the Desktop Entry Specification has it ---
  auto split = [](const QString &exec, const QStringList &want)
  {
    const QStringList got = Companion::splitExec(exec);
    check(got == want, QString("%1 -> %2").arg(exec, got.join(" | ")));
  };
  split(R"(java -cp "/opt/owon-vds-tiny/lib/*" com.owon.vds.tiny.Main)",
        { "java", "-cp", "/opt/owon-vds-tiny/lib/*", "com.owon.vds.tiny.Main" });
  split("scope %U --fast", { "scope", "--fast" });
  split(R"("a b" "c\"d" 100%%)", { "a b", R"(c"d)", "100%" });
  split("  spaced   out  ", { "spaced", "out" });
  split("", {});

  // --- from the desktop entry (freedesktop: Linux, the BSDs), or as typed ---
  const CompanionInfo info{ "test-companion", "fallback name" };
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
  QDir(data.path()).mkpath("applications");
  {
    QFile entry(data.path() + "/applications/test-companion.desktop");
    check(entry.open(QIODevice::WriteOnly), "desktop entry written");
    entry.write("[Desktop Entry]\nName=Test Scope\nExec=\"/opt/test scope/run\" %f\n"
                "[Desktop Action other]\nExec=wrong\nName=Wrong\n");
  }
  check(Companion::command(info, {}) == QStringList({ "/opt/test scope/run" }), "command from the desktop entry");
  check(Companion::displayName(info) == "Test Scope", "name from the desktop entry: " + Companion::displayName(info));
  const CompanionInfo missing{ "not-installed", "OWON VDS software" };
  check(Companion::command(missing, {}).isEmpty(), "no desktop entry, no command");
  check(Companion::displayName(missing) == "OWON VDS software", "no desktop entry: the decoder's name");
#endif
  check(Companion::command(info, R"(mine --x "y z")") == QStringList({ "mine", "--x", "y z" }), "a typed command wins");
  check(!CompanionInfo().isValid() && info.isValid(), "isValid");

  // --- this computer or another ---
  for (const char *host : { "localhost", "127.0.0.1", "127.0.1.1", "::1" })
    check(Companion::isLocalHost(host), QString("%1 is this computer").arg(host));
  for (const char *host : { "192.0.2.7", "scope.local", "" })
    check(!Companion::isLocalHost(host), QString("%1 is not this computer").arg(host));

  // --- something listening ---
  QTcpServer server;
  check(server.listen(QHostAddress::LocalHost, 0), "server listens");
  check(Companion::listening("127.0.0.1", server.serverPort()), "a listening port answers");
  const quint16 closed = freePort();
  check(!Companion::listening("127.0.0.1", closed), "a closed port does not");

  // --- MeterConnection: started on open() when the port is closed, once ---
  // (the program here is a shell command: not on Windows)
#ifndef Q_OS_WIN
  QTemporaryDir work;
  const QString marker = work.path() + "/started";
  const QString touch = QString("sh -c \"echo x >> '%1'\"").arg(marker);
  auto starts = [&marker]
  {
    QFile f(marker);
    return f.open(QIODevice::ReadOnly) ? int(f.readAll().count('x')) : 0;
  };
  {
    MeterConnection dmm(nullptr);
    DmmDecoder::DMMInfo vds;
    vds.model = "VDS1022";
    dmm.setDmmInfo(vds);
    dmm.setFormat(FrameFormat::OwonVDS);
    check(dmm.companion().isValid(), "the VDS has a companion program");
    dmm.setCompanion(touch, true);
    dmm.setDevice(QString("TCPIP 127.0.0.1:%1").arg(closed));
    QStringList messages;
    QObject::connect(&dmm, &MeterConnection::linkStateChanged, [&messages](MeterConnection::LinkState, const QString &m)
                     { messages << m; });
    dmm.open(false);
    check(waitFor([&] { return starts() == 1; }), "closed port: the program is started");
    check(dmm.companionStarting(), "the program is coming up");
    check(waitFor([&] { return !messages.isEmpty() && messages.last().startsWith("Waiting for OWON VDS software to start"); }),
          "the state says it waits for the program: " + messages.join(" / "));
    check(dmm.shortState() == "starting program ..." || dmm.linkState() != MeterConnection::LinkState::Error,
          "short state: " + dmm.shortState());
    dmm.close();
    dmm.open(false);
    QTest::qWait(300);
    check(starts() == 1, QString("opened again at once: not started a second time (%1)").arg(starts()));
    dmm.close();
  }
  {
    // the program runs already: nothing started
    MeterConnection dmm(nullptr);
    dmm.setFormat(FrameFormat::OwonVDS);
    dmm.setCompanion(touch, true);
    dmm.setDevice(QString("TCPIP 127.0.0.1:%1").arg(server.serverPort()));
    dmm.open(false);
    QTest::qWait(300);
    check(starts() == 1, "port answers: not started");
    dmm.close();
  }
  {
    // without autostart, or on another computer: nothing started
    MeterConnection off(nullptr);
    off.setFormat(FrameFormat::OwonVDS);
    off.setCompanion(touch, false);
    off.setDevice(QString("TCPIP 127.0.0.1:%1").arg(closed));
    off.open(false);
    MeterConnection remote(nullptr);
    remote.setFormat(FrameFormat::OwonVDS);
    remote.setCompanion(touch, true);
    remote.setDevice("TCPIP 192.0.2.7:5188");
    remote.open(false);
    QTest::qWait(300);
    check(starts() == 1, "no autostart / another computer: not started");
    off.close();
    remote.close();
  }
  {
    // a device without a companion program starts nothing
    MeterConnection other(nullptr);
    other.setFormat(FrameFormat::OwonSDS);
    other.setCompanion(touch, true);
    other.setDevice(QString("TCPIP 127.0.0.1:%1").arg(closed));
    other.open(false);
    QTest::qWait(300);
    check(starts() == 1, "no companion: not started");
    other.close();
  }

#endif
  return failed == 0 ? 0 : 1;
}
