// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Everything that switches an output on against everything that switches it
// off, on a bench with a supply on localhost (the handbook says who may
// switch on again after which off); and the emergency off against devices of
// each protocol family that behave badly. What must hold everywhere:
//
// - off at the device in the end, and it stays off,
// - never shown or said to be off while the device is still on,
// - only who may switches it on again.
//
// One part for each ctest entry (they run side by side):
//   settled   the on was confirmed before the off comes
//   at-once   the off comes right behind the on, which is still on its way
//   silent-here, silent-remote   the device hears nothing when the off comes,
//             and comes back; on by a person or an alarm, by a client or a script
//   node      a setpoint node sets the channel all the while
//   faults    the protocol families and their faults
#include <QApplication>
#include <QStatusBar>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/powersupply.h"
#include "device/metersetup.h"
#include "device/scpi/scpidescription.h"
#include "logic/setpointnode.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/scpiserver.h"
#include "service/servicehost.h"
#include "ui/outputguard.h"
#include "fakesupply.h"
#include "outputready.h"
#include "testutil.h"

namespace
{
/// Runs the event loop for @p ms.
void pass(int ms)
{
  waitFor([] { return false; }, ms);
}

// ---------------------------------------------------------------- the bench

enum class Who { Person, Alarm, Client, Script };
constexpr Who kWho[] = { Who::Person, Who::Alarm, Who::Client, Who::Script };

enum class Off
{
  EStop,        ///< the key in the status bar, Ctrl+Pause
  ScpiAllOff,   ///< QTDMM:OUTPut:ALL:OFF of another client
  Person,
  Alarm,
  Client,       ///< OUTPut OFF of another client
  Node,         ///< a setpoint node without input ("switch the output off")
  Leaves,       ///< the connection that switched it on goes
  Bench,        ///< another bench is loaded
  Quit          ///< QtDMM ends
};
constexpr Off kOffs[] = { Off::EStop, Off::ScpiAllOff, Off::Person, Off::Alarm, Off::Client, Off::Node, Off::Leaves, Off::Bench, Off::Quit };

enum class When { Settled, AtOnce, Silent };

QString name(Who who)
{
  switch (who)
  {
    case Who::Person: return "a person";
    case Who::Alarm:  return "an alarm";
    case Who::Client: return "a client";
    case Who::Script: return "a script";
  }
  return {};
}

QString name(Off off)
{
  switch (off)
  {
    case Off::EStop:      return "E-Stop";
    case Off::ScpiAllOff: return "SCPI all off";
    case Off::Person:     return "off by hand";
    case Off::Alarm:      return "off by an alarm";
    case Off::Client:     return "off by a client";
    case Off::Node:       return "off by a node";
    case Off::Leaves:     return "its connection gone";
    case Off::Bench:      return "another bench";
    case Off::Quit:       return "the end of QtDMM";
  }
  return {};
}

/// Whether @p off reaches what @p by switched on.
bool reaches(Off off, Who by)
{
  if (off == Off::Leaves)
    return by == Who::Client || by == Who::Script;
  return off != Off::Quit || by != Who::Person;   // what a person switched on stays on without QtDMM
}

/// Whether @p who may switch on after @p off; a script: the one that ran then.
bool mayAgain(Off off, Who who)
{
  if (who == Who::Person)
    return true;
  switch (off)
  {
    case Off::EStop:
    case Off::Quit:       return false;
    case Off::ScpiAllOff: return who != Who::Script;   // does not lock, but ends the scripts
    case Off::Alarm:      return who == Who::Alarm;    // held off for remote control
    default:              return true;
  }
}

/// A script's connection: the local way in, with its token.
class Script
{
public:
  explicit Script(ScpiServer *scpi) : m_scpi(scpi), m_token(scpi->addToken(true))
  {
    m_socket.connectToHost(QHostAddress::LocalHost, scpi->localPort());
    check(waitFor([this] { return m_socket.state() == QAbstractSocket::ConnectedState; }), "a script connects");
    send("QTDMM:REM:TOK \"" + m_token.toLatin1() + '"');
  }
  ~Script()
  {
    leave();
    m_scpi->removeToken(m_token);
  }
  Script(const Script &) = delete;
  Script &operator=(const Script &) = delete;
  /// Sends @p line and waits until it has run.
  void send(const QByteArray &line)
  {
    m_socket.write(line + "\n*IDN?\n");
    check(waitFor([this] { return m_socket.canReadLine(); }), "a script's line has run: " + line);
    m_socket.readAll();
  }
  void leave()
  {
    m_socket.disconnectFromHost();
    waitFor([this] { return m_socket.state() == QAbstractSocket::UnconnectedState; });
    pass(30);   // the server sees it
  }

private:
  ScpiServer *m_scpi;
  QString     m_token;
  QTcpSocket  m_socket;
};

/// A supply, a simulated meter whose alarms switch it, a guard.
class Bench
{
public:
  Bench()
  {
    session.setInstanceId("test");
    session.setConfigDir(m_dir.path());
    m_id = m_lib.add("Supply", { { "DMM/model", "Rigol DP712 *" },
                                 { "Port settings/device", QString("TCPIP 127.0.0.1:%1").arg(fake.server.serverPort()) } });
    const QString sim = m_lib.add("Meter", { { "DMM/model", "QtDMM Simulated meter" }, { "Port settings/device", "calc V/DC 1" } });
    MeterController *ctl = session.open(m_id);
    m_meter = session.open(sim);
    psu = ctl ? ctl->powerSupply() : nullptr;
    check(psu && m_meter, "a supply and a meter");
    if (!psu || !m_meter)
      return;
    check(waitFor([this] { return outputReady(psu); }, 6000), "the supply is connected");
    check(scpi()->startLocal(), "the scripts' way in");
    fresh();
    // at every moment: what reads as off and waits for nothing is off
    QObject::connect(&m_watch, &QTimer::timeout, &m_watch, [this] { look(); });
    QObject::connect(psu, &OutputDevice::stateChanged, &m_watch, [this] { look(); });
    QObject::connect(psu, &OutputDevice::offPendingChanged, &m_watch, [this] { look(); });
    QObject::connect(&OutputRegistry::instance(), &OutputRegistry::allOffConfirmed, &m_watch, [this] { m_lied = m_lied || fake.output; });
    m_watch.start(3);
  }
  ScpiServer *scpi() const { return session.host()->scpi(); }
  bool usable() const { return psu && m_meter; }

  /// As after a start: nothing locked or held, a new client and a new script.
  void fresh()
  {
    if (!psu->heldOffBy(0).isEmpty())
    {
      // a person's on ends it
      m_watching = false;
      waitFor([this] { return outputReady(psu); }, 6000);
      psu->requestOutput(0, true);
      psu->requestOutput(0, false);
      check(waitFor([this] { return !fake.output && !psu->outputOn(0) && !psu->offPending(); }, 6000) && psu->heldOffBy(0).isEmpty(),
            "no alarm holds it any more");
    }
    m_script.reset();
    scpi()->unlockRemote();
    scpi()->setOutputControl(true);
    ++m_client;
    m_script = std::make_unique<Script>(scpi());
  }
  void switchOn(Who who)
  {
    m_watching = false;   // on its way: shown off, rightly
    switch (who)
    {
      case Who::Person: psu->requestOutput(0, true); break;
      case Who::Alarm:  Q_EMIT m_meter->outputRequested("device:" + m_id, 0, true, "Alarm Cold"); break;
      case Who::Client: scpi()->endpoint().run("INST:SEL \"Supply\";:OUTP ON", m_client); break;
      case Who::Script: m_script->send("INST:SEL \"Supply\";:OUTP ON"); break;
    }
  }
  bool isOn() const { return fake.output && psu->outputOn(0); }
  /// Switches it off; @p by switched it on. The names it says did not confirm.
  QStringList switchOff(Off off, Who by)
  {
    // from here on "off" must be true
    m_watching = true;
    switch (off)
    {
      case Off::EStop:      guard.allOff(); break;
      case Off::ScpiAllOff: scpi()->endpoint().run("QTDMM:OUTP:ALL:OFF", kOther); break;
      case Off::Person:     psu->requestOutput(0, false); break;
      case Off::Alarm:      Q_EMIT m_meter->outputRequested("device:" + m_id, 0, false, "Alarm Hot"); break;
      case Off::Client:     scpi()->endpoint().run("INST:SEL \"Supply\";:OUTP OFF", kOther); break;
      case Off::Node:
      {
        SetpointNode node;
        node.setFinder([this](const QString &) { return psu; });
        node.setTarget("device:" + m_id, 0, "voltage");
        node.setGap(SetpointNode::Gap::Off);
        LogicNode::Context none;
        none.inputs << std::nullopt;
        node.evaluate(none);
        break;
      }
      case Off::Leaves:
        if (by == Who::Script)
          m_script->leave();
        else
          scpi()->endpoint().gone(m_client);
        break;
      case Off::Bench:      return OutputGuard::offBeforeClose(session.controllers());
      case Off::Quit:       return guard.endRemoteControl();
    }
    return {};
  }
  /// Whether it was ever said to be off while it was on.
  bool lied() const { return m_lied; }
  void forgetLie() { m_lied = false; }

  FakeSupply    fake;
  QStatusBar    bar;
  DeviceSession session;
  OutputGuard   guard{ &session, &bar };
  PowerSupply  *psu = nullptr;

private:
  void look()
  {
    if (m_watching && fake.output && !psu->outputOn(0) && !psu->offPending())
      m_lied = true;
  }
  static constexpr quintptr kOther = 1;   ///< another client

  QTemporaryDir    m_dir;
  DeviceLibrary    m_lib{ m_dir.path() };
  QString          m_id;
  MeterController *m_meter = nullptr;
  std::unique_ptr<Script> m_script;
  quintptr         m_client = 100;
  QTimer           m_watch;
  bool             m_watching = false;
  bool             m_lied = false;
};

/// Who may not switch on again tries to, one after the other.
void refused(Bench &b, Off off, const QString &what)
{
  for (Who who : kWho)
    if (!mayAgain(off, who))
    {
      b.fake.outputs.clear();
      const bool waiting = b.psu->offPending();
      b.switchOn(who);
      pass(150);
      // an on that is taken ends the wait for the off, also of a silent one
      check(!b.fake.outputs.contains("OUTP ON") && b.psu->offPending() == waiting, what + ": " + name(who) + " may not switch it on again");
    }
}

/// A person always may.
void byHand(Bench &b, const QString &what)
{
  b.switchOn(Who::Person);
  check(waitFor([&] { return b.isOn(); }, 6000), what + ": a person switches it on again");
  b.psu->requestOutput(0, false);
  check(waitFor([&] { return !b.fake.output && !b.psu->offPending() && !b.psu->outputOn(0); }, 6000), what + ": off again");
}

void testPaths(When when, const QList<Who> &whoever = { Who::Person, Who::Alarm, Who::Client, Who::Script })
{
  Bench b;
  if (!b.usable())
    return;
  for (Who by : whoever)
    for (Off off : kOffs)
    {
      const QString what = QString("on by %1, %2").arg(name(by), name(off));
      b.fresh();
      b.forgetLie();
      b.fake.outputs.clear();
      b.switchOn(by);
      if (when != When::AtOnce)
        check(waitFor([&] { return b.isOn(); }, 6000), what + ": on first");
      if (when == When::Silent)
        b.fake.silent = true;
      const QStringList named = b.switchOff(off, by);

      if (!reaches(off, by))
      {
        // not what this off is for: it stays as it is
        b.fake.silent = false;
        check(waitFor([&] { return b.isOn() && outputReady(b.psu); }, 9000), what + ": stays on");
        pass(200);
        check(b.isOn() && !b.psu->offPending(), what + ": and is left alone");
        b.psu->requestOutput(0, false);
        check(waitFor([&] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); }, 6000), what + ": off afterwards");
        continue;
      }
      if (when == When::Silent)
      {
        check(b.fake.output && b.psu->offPending(), what + ": silent: not confirmed");
        check((off != Off::Bench && off != Off::Quit) || named == QStringList({ "Supply" }), what + ": silent: named: " + named.join(','));
        refused(b, off, what + ", silent");
        b.fake.outputs.clear();
        b.fake.silent = false;
      }
      check(waitFor([&] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); }, 15000), what + ": off, and confirmed");
      // after a silence its setpoints are read first: every "on" would be refused
      check(waitFor([&] { return outputReady(b.psu); }, 6000), what + ": connected again");
      pass(when == When::AtOnce ? 400 : 100);
      check(!b.fake.output, what + ": stays off " + b.fake.outputs.join(','));
      refused(b, off, what);
      check(!b.lied(), what + ": never said to be off while it is on");
      if (when == When::Settled)
        byHand(b, what);
    }
}

/// After each off every one of those that may, each from the same start.
void testAgain()
{
  Bench b;
  if (!b.usable())
    return;
  for (Off off : { Off::ScpiAllOff, Off::Person, Off::Alarm, Off::Client, Off::Node, Off::Bench })
    for (Who who : { Who::Alarm, Who::Client, Who::Script })
    {
      if (!mayAgain(off, who))
        continue;
      const QString what = QString("%1, then %2").arg(name(off), name(who));
      b.fresh();
      b.switchOn(Who::Person);
      check(waitFor([&] { return b.isOn(); }, 6000), what + ": on first");
      b.switchOff(off, Who::Person);
      check(waitFor([&] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); }, 6000), what + ": off");
      b.switchOn(who);
      check(waitFor([&] { return b.isOn(); }, 6000), what + ": on again");
      b.psu->requestOutput(0, false);
      check(waitFor([&] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); }, 6000), what + ": off at last");
    }
}

/// A client switched it on, then it went off and on again: the client goes,
/// and only what is still its own goes off with it.
void testLeaves()
{
  Bench b;
  if (!b.usable())
    return;
  auto off = [&b] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); };
  for (Who first : { Who::Client, Who::Script })
  {
    for (Who then : { Who::Person, Who::Alarm, first })
      for (bool confirmed : { true, false })
      {
        const QString what = QString("on by %1, off, on by %2%3, then it leaves").arg(name(first), name(then), confirmed ? "" : " at once");
        b.fresh();
        b.switchOn(first);
        check(waitFor([&] { return b.isOn(); }, 6000), what + ": on first");
        b.switchOff(Off::Person, first);
        check(!confirmed || waitFor(off, 6000), what + ": off");
        b.switchOn(then);
        if (confirmed)
          check(waitFor([&] { return b.isOn(); }, 6000), what + ": on again");
        b.switchOff(Off::Leaves, first);
        if (then == first)
          check(waitFor(off, 6000), what + ": off with it");
        else
        {
          pass(300);
          check(waitFor([&] { return b.isOn(); }, 6000) && !b.psu->offPending(), what + ": stays on");
        }
        b.psu->requestOutput(0, false);
        check(waitFor(off, 6000), what + ": off at last");
      }
    // on all the time, a person's on changes nothing
    const QString what = QString("on by %1, on by a person too, then it leaves").arg(name(first));
    b.fresh();
    b.switchOn(first);
    check(waitFor([&] { return b.isOn(); }, 6000), what + ": on first");
    b.switchOn(Who::Person);
    b.switchOff(Off::Leaves, first);
    check(waitFor(off, 6000), what + ": off with it");
  }
}

/// An alarm's on while the off before it is not confirmed yet is the alarm's
/// all the same; an on at the device itself ends an alarm's hold.
void testAlarms()
{
  Bench b;
  if (!b.usable())
    return;
  auto off = [&b] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); };
  for (Off by : { Off::Person, Off::Alarm })
  {
    const QString what = name(by) + ", on by an alarm at once, quit";
    b.fresh();
    b.switchOn(Who::Person);
    check(waitFor([&] { return b.isOn(); }, 6000), what + ": on first");
    b.switchOff(by, Who::Person);
    b.switchOn(Who::Alarm);
    pass(600);
    check(waitFor([&] { return b.isOn(); }, 6000) && !b.psu->onByAlarm().isEmpty(), what + ": on, the alarm's");
    b.switchOff(Off::Quit, Who::Alarm);
    check(waitFor(off, 6000), what + ": off");
  }
  b.fresh();
  b.switchOn(Who::Person);
  check(waitFor([&] { return b.isOn(); }, 6000), "held: on first");
  b.switchOff(Off::Alarm, Who::Person);
  check(!b.psu->heldOffBy(0).isEmpty() && waitFor(off, 6000), "held: off by an alarm");
  check(!b.psu->heldOffBy(0).isEmpty(), "held: also once it is confirmed");
  b.fake.output = true;
  check(waitFor([&] { return b.psu->outputOn(0); }, 6000) && b.psu->heldOffBy(0).isEmpty(), "on at the device itself: held no more");
  b.psu->requestOutput(0, false);
  check(waitFor(off, 6000), "held: off at last");
}

// ---------------------------------------------------------------- with a node

/// A node that sets a new voltage all the time: no off is lost over it, and
/// after all off it sets nothing.
void testNode()
{
  Bench b;
  if (!b.usable())
    return;
  for (Off off : { Off::EStop, Off::ScpiAllOff, Off::Person, Off::Alarm, Off::Client, Off::Bench })
  {
    const QString what = "a node sets it, " + name(off);
    b.fresh();
    b.forgetLie();
    SetpointNode node;
    node.setOwnerName("Ramp");
    node.setFinder([&b](const QString &) { return b.psu; });
    node.setTarget("device:supply", 0, "voltage");
    int step = 0;
    QTimer ramp;
    QObject::connect(&ramp, &QTimer::timeout, &ramp, [&]
    {
      LogicNode::Context ctx;
      Reading r;
      r.value = 1 + (++step % 40) * 0.1;
      ctx.inputs << r;
      node.evaluate(ctx);
    });
    b.switchOn(Who::Person);
    check(waitFor([&] { return b.isOn(); }, 6000), what + ": on first");
    b.fake.settings = 0;
    ramp.start(40);
    check(waitFor([&] { return b.fake.settings > 3; }, 4000) && b.psu->state(0).external, what + ": the node sets it");
    b.switchOff(off, Who::Person);
    check(waitFor([&] { return !b.fake.output && !b.psu->outputOn(0) && !b.psu->offPending(); }, 6000), what + ": off, and confirmed");
    const bool stops = off == Off::EStop || off == Off::ScpiAllOff || off == Off::Bench;
    check(node.locked() == stops, what + (stops ? ": the node stopped" : ": the node goes on"));
    const int sent = b.fake.settings;
    pass(500);
    check(!b.fake.output, what + ": stays off");
    check((b.fake.settings == sent) == stops, what + QString(": %1 values set after it").arg(b.fake.settings - sent));
    check(!b.lied(), what + ": never said to be off while it is on");
  }
}

// ---------------------------------------------------------------- faults

enum class Proto { Line, Korad, Devantech };
enum class Fault
{
  None,
  Slow,         ///< answers after 0.4 s
  TooLate,      ///< answers after 1.5 s from the on on: past the time QtDMM waits, which is no confirmation
  HangsUp,      ///< closes the connection at the first off, which it does not do
  IgnoresOff,   ///< stays on, and says so
  Deaf          ///< answers nothing any more after the on
};
constexpr Fault kFaults[] = { Fault::None, Fault::Slow, Fault::TooLate, Fault::HangsUp, Fault::IgnoresOff, Fault::Deaf };

QString name(Fault f)
{
  switch (f)
  {
    case Fault::None:       return "sound";
    case Fault::Slow:       return "slow";
    case Fault::TooLate:    return "too late with its answers";
    case Fault::HangsUp:    return "hangs up at the off";
    case Fault::IgnoresOff: return "ignores the off";
    case Fault::Deaf:       return "answers no more";
  }
  return {};
}

/// Whether a device with @p f is known to be off at last.
bool confirms(Fault f) { return f == Fault::None || f == Fault::Slow || f == Fault::HangsUp; }
/// Whether it never may be; one too late with its answers may or may not.
bool neverConfirms(Fault f) { return f == Fault::IgnoresOff || f == Fault::Deaf; }
/// Whether it shows its output as on.
bool tells(Fault f) { return f != Fault::Deaf && f != Fault::TooLate; }

struct Family
{
  const char *title;
  Proto       proto;
  QByteArray  on, off, query;   ///< Proto::Line
  QVariantMap keys;
  const char *port;
};

/// An instrument with one output and a fault.
class FakeInstrument
{
public:
  FakeInstrument(const Family &family, Fault fault) : m_family(family), m_fault(fault)
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      while (QTcpSocket *c = m_server.nextPendingConnection())
      {
        m_in.clear();
        QObject::connect(c, &QTcpSocket::readyRead, c, [this, c] { m_in += c->readAll(); work(c); });
      }
    });
  }
  QString port() const { return QString("%1 127.0.0.1:%2").arg(QLatin1String(m_family.port)).arg(m_server.serverPort()); }

  bool on = false;

private:
  void reply(QTcpSocket *c, const QByteArray &bytes)
  {
    if (!m_deaf)
      QTimer::singleShot(m_fault == Fault::Slow ? 400 : m_tooLate ? 1500 : 0, c, [c, bytes] { c->write(bytes); });
  }
  void takeOn()
  {
    on = true;
    m_deaf = m_fault == Fault::Deaf;
    m_tooLate = m_fault == Fault::TooLate;
  }
  /// False when it hung up.
  bool takeOff(QTcpSocket *c)
  {
    if (m_fault == Fault::HangsUp && !std::exchange(m_hungUp, true))
    {
      m_in.clear();
      c->abort();
      return false;
    }
    if (m_fault != Fault::IgnoresOff)
      on = false;
    return true;
  }
  void work(QTcpSocket *c)
  {
    switch (m_family.proto)
    {
      case Proto::Line:      return line(c);
      case Proto::Korad:     return korad(c);
      case Proto::Devantech: return devantech(c);
    }
  }
  void line(QTcpSocket *c)
  {
    for (qsizetype end; (end = m_in.indexOf('\n')) >= 0;)
    {
      const QByteArray l = m_in.left(end).trimmed();
      m_in.remove(0, end + 1);
      if (l == m_family.on)
        takeOn();
      else if (l == m_family.off)
      {
        if (!takeOff(c))
          return;
      }
      else if (l == m_family.query)
        reply(c, on ? "1\n" : "0\n");
      else if (l.endsWith('?'))
        reply(c, l.contains("ERR") ? "0,\"No error\"\n" : l.contains("FUNC:MODE") ? "FIX\n" : l.endsWith("FUNC?") ? "CURR\n" : "0\n");
    }
  }
  void korad(QTcpSocket *c)
  {
    // no terminator: the commands by their names
    static const QList<QPair<QByteArray, QByteArray>> answers = {
      { "VOUT1?", "05.00" }, { "IOUT1?", "0.100" }, { "VSET1?", "05.00" }, { "ISET1?", "0.100" }, { "*IDN?", "KORAD KA3005P V5.8 SN:1" } };
    while (!m_in.isEmpty())
    {
      const qsizetype before = m_in.size();
      if (take("STATUS?"))
        reply(c, QByteArray(1, on ? 0x41 : 0x01));
      else if (take("OUT1"))
        takeOn();
      else if (take("OUT0"))
      {
        if (!takeOff(c))
          return;
      }
      else
        for (const auto &[ask, answer] : answers)
          if (take(ask))
          {
            reply(c, answer);
            break;
          }
      if (m_in.size() == before)
        m_in.remove(0, 1);   // nothing we know
    }
  }
  bool take(const QByteArray &command)
  {
    if (!m_in.startsWith(command))
      return false;
    m_in.remove(0, command.size());
    return true;
  }
  void devantech(QTcpSocket *c)
  {
    while (!m_in.isEmpty())
    {
      const quint8 cmd = quint8(m_in[0]);
      const int size = cmd == 0x20 || cmd == 0x21 ? 3 : cmd == 0x23 || cmd == 0x32 ? 2 : 1;
      if (m_in.size() < size)
        return;
      m_in.remove(0, size);
      if (cmd == 0x10)
        reply(c, QByteArray::fromHex("130104"));   // an ETH008
      else if (cmd == 0x7A)
        reply(c, QByteArray::fromHex("ff"));       // no password
      else if (cmd == 0x24)
        reply(c, QByteArray(1, on ? 1 : 0));
      else
      {
        if (cmd == 0x20)
          takeOn();
        else if ((cmd == 0x21 || cmd == 0x23) && !takeOff(c))
          return;
        reply(c, QByteArray(1, 0));
      }
    }
  }

  const Family &m_family;
  const Fault   m_fault;
  QTcpServer    m_server;
  QByteArray    m_in;
  bool          m_deaf = false;
  bool          m_tooLate = false;   ///< not before the on: it may count as away again before the others are there
  bool          m_hungUp = false;
};

/// One device with one fault; many run side by side.
class Cell
{
public:
  Cell(const Family &family, Fault f) : fault(f), what(QString("%1 that is %2").arg(QLatin1String(family.title), name(f))), fake(family, f)
  {
    QVariantMap keys = family.keys;
    keys["Port settings/device"] = fake.port();
    ctl.configure(MeterSetup::fromKeys(keys));
    out = ctl.outputDevice();
    check(out != nullptr, what + ": has outputs");
    if (!out)
      return;
    OutputRegistry &reg = OutputRegistry::instance();
    QObject::connect(out, &OutputDevice::stateChanged, &m_guard, [this] { look(); });
    QObject::connect(out, &OutputDevice::offPendingChanged, &m_guard, [this] { look(); });
    QObject::connect(&reg, &OutputRegistry::stopConfirmed, &m_guard, [this](const QObject *device)
    {
      if (device != out)
        return;
      confirmed = true;
      lied = lied || fake.on;
    });
    ctl.connectMeter(true);
  }
  void look()
  {
    if (asked && fake.on && !out->outputOn(0) && !out->offPending())
      lied = true;
  }

  const Fault     fault;
  const QString   what;
  FakeInstrument  fake;
  MeterController ctl;
  OutputDevice   *out = nullptr;
  bool            asked = false;       ///< the off was
  bool            confirmed = false;   ///< stopConfirmed()
  bool            lied = false;

private:
  QObject m_guard;
};

using Cells = std::vector<std::unique_ptr<Cell>>;

bool all(const Cells &cells, const std::function<bool(const Cell &)> &holds)
{
  return std::all_of(cells.cbegin(), cells.cend(), [&](const auto &c) { return holds(*c); });
}

/// A device of each family with each of @p faults, connected and on.
Cells switchedOn(const QList<Family> &families, const std::function<bool(Fault)> &wanted)
{
  Cells cells;
  for (const Family &family : families)
    for (Fault f : kFaults)
      // a Korad's answers do not tell what they answer: that late they are
      // not taken, it does not connect
      if (wanted(f) && !(family.proto == Proto::Korad && f == Fault::TooLate))
        cells.push_back(std::make_unique<Cell>(family, f));
  const bool usable = all(cells, [](const Cell &c) { return c.out != nullptr; });
  if (!usable)
    return {};
  waitFor([&] { return all(cells, [](const Cell &c) { return outputReady(c.out); }); }, 15000);
  for (const auto &c : cells)
  {
    check(outputReady(c->out), c->what + ": connected");
    c->out->requestOutput(0, true);
  }
  // one that does not answer in time is on, and nobody says so
  waitFor([&] { return all(cells, [](const Cell &c) { return c.fake.on && (!tells(c.fault) || c.out->outputOn(0)); }); }, 12000);
  for (const auto &c : cells)
    check(c->fake.on && (!tells(c->fault) || c->out->outputOn(0)), c->what + ": on first");
  return cells;
}

/// What holds after the off of @p cells.
void checkOff(const Cells &cells)
{
  waitFor([&] { return all(cells, [](const Cell &c) { return c.fault == Fault::IgnoresOff || (!c.fake.on && (!confirms(c.fault) || !c.out->offPending())); }); }, 20000);
  for (const auto &c : cells)
  {
    c->look();
    check(c->fake.on == (c->fault == Fault::IgnoresOff), c->what + (c->fake.on ? ": still on" : ": off"));
    if (confirms(c->fault) || neverConfirms(c->fault))
      check(c->out->offPending() != confirms(c->fault), c->what + (c->out->offPending() ? ": off not confirmed" : ": taken for confirmed"));
    check(!c->lied, c->what + ": never said to be off while it is on");
  }
}

/// A supply with up to three outputs that takes its time for each answer;
/// @p losesFirst: the first off of each does not reach it.
class FakeChannels
{
public:
  FakeChannels(int delayMs, bool losesFirst) : m_delay(delayMs), m_losesFirst(losesFirst)
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *c = m_server.nextPendingConnection();
      QObject::connect(c, &QTcpSocket::readyRead, c, [this, c] { m_in += c->readAll(); work(c); });
    });
  }
  QString port() const { return QString("TCPIP 127.0.0.1:%1").arg(m_server.serverPort()); }
  bool anyOn() const { return std::any_of(on.cbegin(), on.cend(), [](bool o) { return o; }); }

  std::array<bool, 3> on = {};
  std::array<int, 3>  offs = {};   ///< heard, the lost ones too
  bool firstStays = false;         ///< the first output ignores its off

private:
  // line after line, as a device does: what comes meanwhile waits
  void work(QTcpSocket *c)
  {
    while (!m_busy)
    {
      const qsizetype end = m_in.indexOf('\n');
      if (end < 0)
        return;
      const QByteArray line = m_in.left(end).trimmed();
      m_in.remove(0, end + 1);
      QByteArray answer;
      for (const QByteArray &part : line.split(';'))
        answer = run(part.startsWith(':') ? part.mid(1) : part);
      if (answer.isEmpty())
        continue;
      m_busy = true;
      QTimer::singleShot(m_delay, c, [this, c, answer]
      {
        m_busy = false;
        c->write(answer + '\n');
        work(c);
      });
    }
  }
  QByteArray run(const QByteArray &part)
  {
    if (part.startsWith("INST:NSEL "))
      m_channel = size_t(qBound(1, part.mid(10).toInt(), 3) - 1);
    else if (part == "OUTP ON")
      on[m_channel] = true;
    else if (part == "OUTP OFF")
    {
      if ((++offs[m_channel] > 1 || !m_losesFirst) && !(firstStays && m_channel == 0))
        on[m_channel] = false;
    }
    else if (part == "OUTP?")
      return on[m_channel] ? "1" : "0";
    else if (part.endsWith('?'))
      return part.contains("ERR") ? "0,\"No error\"" : "1.000";
    return {};
  }

  QTcpServer m_server;
  QByteArray m_in;
  const int  m_delay;
  const bool m_losesFirst;
  size_t     m_channel = 0;
  bool       m_busy = false;
};

/// Several outputs of one slow device, off together: each gets its off again
/// until it says so, none is forgotten over the others (R35-01).
void testChannels()
{
  struct Supply
  {
    Supply(int channels, int delayMs, bool losesFirst)
      : count(channels), what(QString("%1 outputs, %2 ms%3").arg(channels).arg(delayMs).arg(losesFirst ? ", the first off lost" : "")),
        fake(delayMs, losesFirst)
    {
      ctl.configure(MeterSetup::fromKeys({ { "DMM/model", QString("Acme Multi%1").arg(channels) }, { "DMM/data-format", "ScpiCustom" },
                                           { "Port settings/device", fake.port() } }));
      out = ctl.outputDevice();
      ctl.connectMeter(true);
    }
    bool allOn() const
    {
      for (int ch = 0; ch < count; ++ch)
        if (!out->outputOn(ch))
          return false;
      return true;
    }
    const int       count;
    const QString   what;
    FakeChannels    fake;
    MeterController ctl;
    OutputDevice   *out = nullptr;
  };
  for (int n : { 2, 3 })
  {
    QByteArrayList channels;
    for (int i = 0; i < n; ++i)
      channels << R"({ "uMax": 30, "iMax": 3 })";
    QString error;
    const auto description = ScpiDescription::fromJson(R"({ "vendor": "Acme", "model": "Multi)" + QByteArray::number(n)
      + R"(", "interval": 100, "errors": true, "supply": { "select": "INST:NSEL {ch}", "channels": [ )" + channels.join(',')
      + R"( ], "measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?" }, "voltage": "VOLT", "current": "CURR",
            "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" } } })", &error);
    check(description && ScpiDescription::add(*description, &error), "a supply with several outputs described: " + error);
  }
  std::vector<std::unique_ptr<Supply>> supplies;
  for (int n : { 2, 3 })
    for (int delay : { 20, 200, 300, 400 })
      for (bool loses : { false, true })
        supplies.push_back(std::make_unique<Supply>(n, delay, loses));
  auto each = [&supplies](const std::function<bool(const Supply &)> &holds)
  {
    return std::all_of(supplies.cbegin(), supplies.cend(), [&](const auto &s) { return holds(*s); });
  };
  if (!each([](const Supply &s) { return s.out != nullptr; }))
  {
    check(false, "supplies with several outputs");
    return;
  }
  // busy with the offs for long it counts as away until its next reading, and
  // takes no "on"
  auto connected = [&]
  {
    auto ready = [](const Supply &s)
    {
      for (int ch = 0; ch < s.count; ++ch)
        if (!outputReady(s.out, ch))
          return false;
      return true;
    };
    check(waitFor([&] { return each(ready); }, 30000), "all are connected");
  };
  connected();
  for (const auto &s : supplies)
    for (int ch = 0; ch < s->count; ++ch)
      check(s->out->requestOutput(ch, true), s->what + ": takes the on");
  waitFor([&] { return each([](const Supply &s) { return s.allOn(); }); }, 30000);
  for (const auto &s : supplies)
  {
    check(s->allOn(), s->what + ": all on first");
    s->fake.offs = {};
    s->out->allOff(true);
  }
  waitFor([&] { return each([](const Supply &s) { return !s.out->offPending(); }); }, 40000);
  for (const auto &s : supplies)
    check(!s->fake.anyOn() && !s->out->offPending(),
          s->what + QString(": all off and confirmed; offs heard %1/%2/%3").arg(s->fake.offs[0]).arg(s->fake.offs[1]).arg(s->fake.offs[2]));

  // the first ignores it: the others are off and say so all the same
  connected();
  for (const auto &s : supplies)
    for (int ch = 0; ch < s->count; ++ch)
      check(s->out->requestOutput(ch, true), s->what + QString(": output %1 takes the on again").arg(ch + 1));
  waitFor([&] { return each([](const Supply &s) { return s.allOn(); }); }, 30000);
  for (const auto &s : supplies)
  {
    check(s->allOn(), s->what + ": all on for the one that ignores it");
    s->fake.offs = {};
    s->fake.firstStays = true;
    s->out->allOff(true);
  }
  waitFor([&] { return each([](const Supply &s) { return s.out->offPendingChannels() == QList<int>{ 0 }; }); }, 30000);
  for (const auto &s : supplies)
  {
    check(s->out->offPendingChannels() == QList<int>{ 0 } && s->fake.on[0] && !s->fake.on[1] && !s->fake.on[2],
          s->what + QString(": only the one that ignores it waits; offs heard %1/%2/%3").arg(s->fake.offs[0]).arg(s->fake.offs[1]).arg(s->fake.offs[2]));
    s->fake.firstStays = false;
  }
  waitFor([&] { return each([](const Supply &s) { return !s.out->offPending(); }); }, 30000);
  check(each([](const Supply &s) { return !s.out->offPending() && !s.fake.anyOn(); }), "that one too, once it listens");

  // one more while the off of another is not confirmed: it goes at once
  connected();
  for (const auto &s : supplies)
    for (int ch = 0; ch < 2; ++ch)
      check(s->out->requestOutput(ch, true), s->what + QString(": output %1 takes the on again").arg(ch + 1));
  waitFor([&] { return each([](const Supply &s) { return s.out->outputOn(0) && s.out->outputOn(1); }); }, 30000);
  for (const auto &s : supplies)
  {
    check(s->out->outputOn(0) && s->out->outputOn(1), s->what + ": two on again");
    s->fake.offs = {};
    s->out->requestOutput(0, false);
  }
  pass(150);
  for (const auto &s : supplies)
    s->out->requestOutput(1, false);
  // a tick, and the answer under way
  check(waitFor([&] { return each([](const Supply &s) { return s.fake.offs[1] > 0; }); }, 2000), "the off of another output is not left out");
  waitFor([&] { return each([](const Supply &s) { return !s.out->offPending(); }); }, 30000);
  for (const auto &s : supplies)
    check(!s->fake.anyOn() && !s->out->offPending(), s->what + ": both off and confirmed");
}

void testFaults()
{
  QString error;
  const auto description = ScpiDescription::fromJson(QByteArray(R"({ "vendor": "Acme", "model": "Matrix", "interval": 100, "errors": true,
      "supply": { "channels": [ { "uMax": 30, "iMax": 3 } ],
                  "measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?" }, "voltage": "VOLT", "current": "CURR",
                  "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" } } })"), &error);
  check(description && ScpiDescription::add(*description, &error), "a supply described: " + error);

  const QList<Family> families = {
    { "a SCPI supply", Proto::Line, "OUTP ON", "OUTP OFF", "OUTP?",
      { { "DMM/model", "Acme Matrix" }, { "DMM/data-format", "ScpiCustom" } }, "TCPIP" },
    { "a SCPI load", Proto::Line, ":SOUR:INP:STAT ON", ":SOUR:INP:STAT OFF", ":SOUR:INP:STAT?",
      { { "DMM/model", "Rigol DL3021 *" }, { "DMM/data-format", "ScpiLoad" } }, "TCPIP" },
    { "a Korad supply", Proto::Korad, {}, {}, {}, { { "DMM/model", "Korad KA3005P *" }, { "DMM/data-format", "Korad" } }, "TCP" },
    { "a relay card", Proto::Devantech, {}, {}, {}, { { "DMM/model", "Devantech ETH008 *" }, { "DMM/data-format", "DevantechEth" } }, "TCP" },
  };
  OutputRegistry &reg = OutputRegistry::instance();
  int late = 0, allConfirmed = 0;
  QObject context;
  QObject::connect(&reg, &OutputRegistry::allOffLate, &context, [&late] { ++late; });
  QObject::connect(&reg, &OutputRegistry::allOffConfirmed, &context, [&allConfirmed] { ++allConfirmed; });

  // each device's own E-Stop
  {
    const Cells cells = switchedOn(families, [](Fault) { return true; });
    for (const auto &c : cells)
    {
      c->asked = true;
      reg.stop(c->out);
    }
    checkOff(cells);
    for (const auto &c : cells)
      if (confirms(c->fault) || neverConfirms(c->fault))
        check(c->confirmed == confirms(c->fault), c->what + (c->confirmed ? ": its E-Stop confirmed" : ": its E-Stop not confirmed"));
    check(late > 0, "those that do not confirm are late");
  }
  // all of them: said once the last one is off
  {
    allConfirmed = 0;
    const Cells cells = switchedOn(families, confirms);
    bool early = false;
    QObject::connect(&reg, &OutputRegistry::allOffConfirmed, &context, [&]
    {
      early = early || !all(cells, [](const Cell &c) { return !c.fake.on; });
    });
    for (const auto &c : cells)
      c->asked = true;
    reg.allOff();
    checkOff(cells);
    check(waitFor([&] { return allConfirmed == 1; }) && !early, "all off: said once, when the last one is");
    QObject::disconnect(&reg, nullptr, &context, nullptr);
  }
  // one that ignores it: never said
  {
    bool claimed = false;
    QObject::connect(&reg, &OutputRegistry::allOffConfirmed, &context, [&claimed] { claimed = true; });
    const Cells cells = switchedOn(families, [](Fault f) { return f == Fault::None || f == Fault::IgnoresOff; });
    for (const auto &c : cells)
      c->asked = true;
    reg.allOff();
    checkOff(cells);
    pass(OutputRegistry::kConfirmMs);
    check(!claimed, "some ignore it: never said that all are off");
    checkOff(cells);
  }
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  const QString part = app.arguments().value(1);
  QElapsedTimer t;
  t.start();
  if (part == "settled")
  {
    testPaths(When::Settled);
    testAgain();
  }
  else if (part == "at-once")
    testPaths(When::AtOnce);
  else if (part == "silent-here")
    testPaths(When::Silent, { Who::Person, Who::Alarm });
  else if (part == "silent-remote")
    testPaths(When::Silent, { Who::Client, Who::Script });
  else if (part == "leaves")
  {
    testLeaves();
    testAlarms();
  }
  else if (part == "node")
    testNode();
  else if (part == "channels")
    testChannels();
  else if (part == "faults")
    testFaults();
  else
    check(false, "which part? settled, at-once, silent-here, silent-remote, leaves, node, channels, faults");
  if (failed == 0)
    qInfo() << "The output matrix holds:" << part << t.elapsed() << "ms";
  return failed == 0 ? 0 : 1;
}
