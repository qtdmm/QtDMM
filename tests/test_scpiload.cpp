// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SCPI electronic loads (DecoderScpiLoad, ScpiElectronicLoad): what the
// Siglent SDL is asked, and a load simulated on a socket: measured, set and
// read back, what is not known of it left alone, a mode QtDMM does not know,
// answers late and missing, the emergency off, the front panel and the SCPI
// server on it; the Rigol DL3000: all modes, run by a list, what tripped; one from a device description that refuses.

#include <QApplication>
#include <QMessageBox>
#include <QQueue>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QToolButton>

#include <cmath>

#include "core/electronicload.h"
#include "core/outputregistry.h"
#include "device/decoders/scpi_load.h"
#include "device/metersetup.h"
#include "device/scpi/scpidescription.h"
#include "service/metercontroller.h"
#include "service/scpidevice.h"
#include "service/scpiserver.h"
#include "testutil.h"
#include "ui/loadfrontpanel.h"
#include "ui/rotaryknob.h"
#include "ui/views/loadlcdwidget.h"

namespace
{
using Mode = ElectronicLoad::Mode;
using Value = ElectronicLoad::Value;
using SetState = ElectronicLoad::SetState;

/// An SDL on a 12 V source; its answers come in order, `lateMs` after the question.
class FakeLoad
{
public:
  FakeLoad()
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      const auto due = std::make_shared<QQueue<QByteArray>>();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client, due]
      {
        while (client->canReadLine())
        {
          const QByteArray answer = take(client->readLine().trimmed());
          if (answer.isEmpty())
            continue;
          due->enqueue(answer);
          QTimer::singleShot(lateMs, Qt::PreciseTimer, client, [client, due] { client->write(due->dequeue() + '\n'); });
        }
      });
    });
  }
  QString port() const { return QString("TCPIP 127.0.0.1:%1").arg(m_server.serverPort()); }
  double amps() const { return on ? (mode == "CURRENT" || mode == "CC" ? set["CURR"] : 1.0) : 0.0; }

  QByteArray mode = "CURRENT";
  QMap<QByteArray, double> set { { "CURR", 1 }, { "VOLT", 5 }, { "RES", 100 }, { "POW", 20 } };
  bool on = false;
  int lateMs = 0;
  QByteArray mute;             ///< a question not answered
  bool rigol = false;          ///< a DL3000
  QByteArray run = "FIX";      ///< FUNC:MODE
  int status = 16384;          ///< STAT:QUES:COND, here VON
  bool refuses = false;        ///< setpoints are not taken
  QByteArray error = "0,\"No error\"";
  QByteArrayList commands;     ///< all but questions

private:
  QByteArray take(const QByteArray &c)
  {
    if (!mute.isEmpty() && c == mute)
      return {};
    if (c == ":MEAS:VOLT:DC?")
      return "12.000000";
    if (c == ":MEAS:CURR:DC?")
      return QByteArray::number(amps(), 'f', 6);
    if (c == ":MEAS:POW:DC?")
      return QByteArray::number(12 * amps() + 0.5, 'f', 6);   // its own, not U times I
    if (c == ":SOUR:INP:STAT?")
      return on ? "1" : "0";
    if (c == ":SOUR:FUNC?")
      return mode;
    if (rigol && c == ":SOUR:FUNC:MODE?")
      return run;
    if (rigol && c == ":STAT:QUES:COND?")
      return QByteArray::number(status);
    if (c == "SYST:ERR?")
      return std::exchange(error, "0,\"No error\"");
    for (auto it = set.cbegin(); it != set.cend(); ++it)
      if (c == ":SOUR:" + it.key() + ":LEV:IMM?")
        return QByteArray::number(it.value(), 'f', 3);
    if (c.endsWith('?'))
      return {};
    commands << c;
    if (c == ":SOUR:INP:STAT ON" || c == ":SOUR:INP:STAT OFF")
      on = c.endsWith("ON");
    else if (rigol && c == ":SOUR:FUNC:MODE FIX")
      run = "FIX";
    else if (rigol && c.startsWith(":SOUR:FUNC "))
      mode = QMap<QByteArray, QByteArray> { { "CURR", "CC" }, { "VOLT", "CV" }, { "RES", "CR" }, { "POW", "CP" } }.value(c.mid(11), "?");
    else if (c.startsWith(":SOUR:FUNC "))
      mode = c.endsWith("CURR") ? "CURRENT" : c.endsWith("VOLT") ? "VOLTAGE" : "?";
    else
      for (auto it = set.begin(); it != set.end(); ++it)
        if (c.startsWith(":SOUR:" + it.key() + ":LEV:IMM "))
        {
          if (refuses)
            error = "-222,\"Data out of range\"";
          else
            it.value() = c.mid(c.indexOf(' ') + 1).toDouble();
        }
    return {};
  }

  QTcpServer m_server;
};

void testPlan()
{
  const std::shared_ptr<DmmDecoder> decoder = DmmDecoder::getInstance(FrameFormat::ScpiLoad);
  decoder->setModel("SDL1030X-E *");
  QByteArrayList asked;
  for (int k = 0; k < 9; ++k)
  {
    asked << decoder->pollRequest().trimmed();
    const auto r = decoder->decode(asked.last() == ":MEAS:POW:DC?" ? "31.867329\n" : "2\n", 0);
    if (asked.last() == ":MEAS:POW:DC?")
      check(r && r->channels.size() == 1 && r->main().id == 2 && r->main().unit == "W" && qFuzzyCompare(r->main().dval, 31.867329),
            "the power as the load measures it");
    if (asked.last() == ":MEAS:CURR:DC?")
      check(r && r->channels.size() == 1 && r->main().id == 1, "the current alone, no power of its own");
  }
  check(asked == QByteArrayList({ ":MEAS:VOLT:DC?", ":MEAS:CURR:DC?", ":MEAS:POW:DC?", ":SOUR:INP:STAT?", ":SOUR:FUNC?",
                                  ":SOUR:CURR:LEV:IMM?", ":SOUR:VOLT:LEV:IMM?", ":SOUR:RES:LEV:IMM?", ":SOUR:POW:LEV:IMM?" }),
        "what the SDL is asked: " + QString(asked.join('|')));
}

void configure(MeterController &ctl, const FakeLoad &device, const char *model = "Siglent SDL1030X *", const char *format = "ScpiLoad")
{
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", model }, { "DMM/data-format", format }, { "Port settings/device", device.port() } }));
}

void testSiglent()
{
  FakeLoad device;
  MeterController ctl;
  configure(ctl, device);
  ElectronicLoad *load = ctl.electronicLoad();
  check(load && ctl.outputDevice() == load && !ctl.powerSupply() && load->confirmOutputOn(), "a load, asking before the input goes on");
  if (!load)
    return;
  const ElectronicLoad::ChannelInfo info = load->channel(0);
  check(info.iMax == 30 && info.uMax == 150 && info.has(Mode::CC) && info.has(Mode::CV) && !info.has(Mode::CR) && !info.has(Mode::CP),
        "30 A, 150 V; no CR and CP without their ratings");
  auto state = [load] { return load->state(0); };
  check(ctl.dmm()->open(), "it opens");
  check(waitFor([&] { return state().connected && state().modeKnown() && state().at(Value::Power).value == 20 && !std::isnan(state().p); }, 8000),
        "connected, mode and setpoints read");
  check(device.commands.isEmpty(), "nothing set by connecting: " + QString(device.commands.join('|')));
  check(state().u == 12 && state().i == 0 && state().p == 0.5 && !state().output && state().at(Value::Resistance).value == 100,
        "measured, and the setpoints of modes not set are shown");

  check(load->requestValue(0, Value::Current, 2.5) && waitFor([&] { return state().at(Value::Current).value == 2.5; })
          && device.commands == QByteArrayList({ ":SOUR:CURR:LEV:IMM 2.500" }),
        "2.5 A: " + QString(device.commands.join('|')));
  check(load->requestValue(0, Value::Current, 99) && waitFor([&] { return state().at(Value::Current).value == 30; }), "not above 30 A");
  device.commands.clear();
  check(!load->requestValue(0, Value::Power, 10) && !load->requestMode(0, Mode::CP) && !load->requestMode(0, Mode::CR)
          && !load->requestValue(0, Value::Resistance, 10),
        "CP and CR refused");
  check(load->requestMode(0, Mode::CV) && waitFor([&] { return state().mode() == Mode::CV; })
          && device.commands == QByteArrayList({ ":SOUR:FUNC VOLT" }),
        "CV, and nothing else sent: " + QString(device.commands.join('|')));
  load->requestMode(0, Mode::CC);
  load->requestValue(0, Value::Current, 2);
  load->requestOutput(0, true);
  check(waitFor([&] { return state().output && state().i == 2 && state().p == 24.5; }, 4000) && device.on, "input on: 2 A, 24.5 W");

  // changed on the device: CR is read, LED is no mode QtDMM knows
  device.mode = "RESISTANCE";
  check(waitFor([&] { return state().modeKnown() && state().mode() == Mode::CR; }, 5000), "CR chosen on the device");
  device.mode = "LED";
  check(waitFor([&] { return !state().modeKnown() && state().otherMode == "LED"; }, 5000)
          && state().at(Value::Mode).state != SetState::Failed,
        "LED: no mode, the load's own named, no error");

  // the front: no key pressed, CC asks although it was the last mode known
  {
    LoadFrontPanel panel(load);
    panel.show();
    check(!panel.knob(0)->isEnabled() && panel.knob(0)->toolTip().contains("LED runs") && panel.modeKey(0, Mode::CC)->isEnabled(),
          "LED: the knob locked and why, the mode keys not: " + panel.knob(0)->toolTip());
    check(panel.display()->modeFlag(0) == "LED" && panel.display()->lastFlag(0) == "SET" && panel.display()->toolTip().contains("LED runs"),
          "LED lit in place of the modes, no ERR: " + panel.display()->modeFlag(0) + " " + panel.display()->lastFlag(0));
    check(panel.display()->text(0, 3).isEmpty() && !panel.display()->text(0, 0).isEmpty(), "LED: no setpoint shown, the measured values are");
    check(!panel.modeKey(0, Mode::CC)->isChecked() && panel.modeKey(0, Mode::CR)->isHidden() && panel.armKey(), "the front in an unknown mode");
    device.commands.clear();
    panel.modeKey(0, Mode::CC)->click();
    auto *question = panel.findChild<QMessageBox *>();
    check(question && device.commands.isEmpty(), "input on: another mode asks first");
    if (question)
      question->button(QMessageBox::Yes)->click();
    check(waitFor([&] { return state().modeKnown() && state().mode() == Mode::CC && state().at(Value::Mode).state == SetState::Confirmed; })
            && panel.modeKey(0, Mode::CC)->isChecked() && panel.knob(0)->isEnabled(),
          "back in CC");
    check(!panel.knob(0)->toolTip().contains("LED") && panel.display()->text(0, 3) == "2.000" && panel.display()->modeFlag(0) == "CC"
            && state().otherMode.isEmpty(),
          "its knob, tooltip, mode and setpoint as before");
    device.mode = "POWER";
    check(waitFor([&] { return state().mode() == Mode::CP; }, 5000) && !panel.knob(0)->isEnabled() && qFuzzyCompare(panel.knob(0)->value(), 20.0),
          "CP chosen on the device: shown, its knob locked");
    check(panel.knob(0)->toolTip().contains("CP") && panel.knob(0)->toolTip().contains("only shows") && panel.display()->text(0, 3) == "20.00",
          "and why: " + panel.knob(0)->toolTip());

    // the input off in an unknown mode: the question names no mode
    device.on = false;
    device.mode = "LED";
    check(waitFor([&] { return !state().output && !state().modeKnown(); }, 5000), "off, LED");
    panel.inputKey(0)->click();
    QMessageBox *on = nullptr;
    for (QMessageBox *box : panel.findChildren<QMessageBox *>())
      if (box->isVisible())
        on = box;
    check(on && on->text().contains("(LED)") && !on->text().contains("CC"), "IN: asks naming LED, not CC: " + (on ? on->text() : QString()));
    if (on)
      on->button(QMessageBox::No)->click();
    device.on = true;
    device.mode = "POWER";
    check(waitFor([&] { return state().output && state().modeKnown() && state().mode() == Mode::CP; }, 5000), "CP again");
  }

  // over SCPI
  {
    ScpiDevice dev;
    ScpiServer scpi;
    dev.setElectronicLoad(load);
    scpi.addDevice(&dev);
    scpi.setOutputControl(true);
    auto ask = [&scpi](const QByteArray &line) { return QString::fromLatin1(scpi.process(line)).trimmed(); };
    ask("FUNC CURR");
    check(ask("SYST:ERR?").startsWith("-221,"), "SCPI: no other mode with the input on");
    check(ask("FUNC?") == "POW", "SCPI: the mode");
    device.mode = "LED";
    check(waitFor([&] { return !state().modeKnown(); }, 5000) && ask("FUNC?").isEmpty() && ask("SYST:ERR?").startsWith("-230,"), "SCPI: an unknown mode is no CURR");
    ask("POW 5");
    check(ask("SYST:ERR?").startsWith("-241,"), "SCPI: no setpoint without its rating");
    ask("CURR 3");
    check(waitFor([&] { return device.set["CURR"] == 3; }) && ask("SYST:ERR?").startsWith("0,"), "SCPI: CURR 3");
  }

  // the emergency off, whatever waits
  load->requestValue(0, Value::Current, 4);
  OutputRegistry::instance().allOff();
  check(waitFor([&] { return !device.on; }, 1500) && waitFor([&] { return !state().output && !ctl.offPending(); }, 4000), "all off, and confirmed");

  // a question not answered: the setting fails, the rest goes on
  device.mode = "CURRENT";
  device.mute = ":SOUR:CURR:LEV:IMM?";
  load->requestValue(0, Value::Current, 6);
  check(waitFor([&] { return state().at(Value::Current).state == SetState::Failed; }, 5000) && state().connected, "no read-back: not set, as far as QtDMM knows");
  device.mute.clear();
  check(waitFor([&] { return state().at(Value::Current).value == 6 && state().at(Value::Current).state == SetState::Confirmed; }, 10000), "read back later");

  // every answer late: none is taken for another's
  check(waitFor([&] { return state().i == 0 && state().p == 0.5; }, 5000), "measured again since it is off");
  device.lateMs = 700;
  bool mixed = false;
  const auto watch = QObject::connect(load, &ElectronicLoad::stateChanged, load, [&]
  {
    const ElectronicLoad::ChannelState s = state();
    mixed = mixed || s.u != 12 || s.i != 0 || s.p != 0.5 || s.at(Value::Voltage).value != 5 || s.at(Value::Resistance).value != 100;
  });
  load->requestValue(0, Value::Current, 7);
  check(waitFor([&] { return state().at(Value::Current).value == 7; }, 12000), "answers 700 ms late: set all the same");
  waitFor([] { return false; }, 4000);
  check(!mixed, "and none taken for another's");
  QObject::disconnect(watch);
  ctl.dmm()->close();
  check(waitFor([&] { return !state().connected; }), "closed: not connected");
}

void testRigol()
{
  for (const auto &[model, amps, watts] : { std::tuple<const char *, double, double>{ "DL3021 *", 40, 200 }, { "DL3021A *", 40, 200 },
                                            { "DL3031 *", 60, 350 }, { "Rigol DL3031A *", 60, 350 } })
  {
    const ScpiLoad::Channel ch = DecoderScpiLoad::loadOf(model).channels.value(0);
    check(ch.iMax == amps && ch.pMax == watts && ch.uMax == 150 && ch.rMin == 0.08 && ch.rMax == 15000, QString("the ratings of ") + model);
  }
  FakeLoad device;
  device.rigol = true;
  device.mode = "CC";
  MeterController ctl;
  configure(ctl, device, "Rigol DL3021A *");
  ElectronicLoad *load = ctl.electronicLoad();
  check(load && load->channel(0).modes == 0xf, "Rigol: all four modes");
  if (!load)
    return;
  auto state = [load] { return load->state(0); };
  check(ctl.dmm()->open() && waitFor([&] { return state().connected && state().modeKnown() && state().at(Value::Power).value == 20; }, 8000),
        "Rigol: connected, the mode from \"CC\"");
  check(device.commands.isEmpty(), "Rigol: nothing set by connecting: " + QString(device.commands.join('|')));

  // each mode by the same words as Siglent's
  for (const auto &[mode, word] : { std::pair<Mode, const char *>{ Mode::CR, "RES" }, { Mode::CP, "POW" }, { Mode::CV, "VOLT" }, { Mode::CC, "CURR" } })
  {
    device.commands.clear();
    check(load->requestMode(0, mode) && waitFor([&] { return state().mode() == mode && state().at(Value::Mode).state == SetState::Confirmed; })
            && device.commands == QByteArrayList { QByteArray(":SOUR:FUNC ") + word },
          QString("Rigol: ") + word + ": " + QString(device.commands.join('|')));
  }
  check(load->requestValue(0, Value::Resistance, 0.01) && waitFor([&] { return device.set["RES"] == 0.08; }), "Rigol: not below 0.08 Ohm");
  check(load->requestValue(0, Value::Power, 500) && waitFor([&] { return device.set["POW"] == 200; }), "Rigol: not above 200 W");

  // not taken: SYST:ERR? says why
  device.refuses = true;
  load->requestValue(0, Value::Current, 30);
  check(waitFor([&] { return state().at(Value::Current).state == SetState::Failed; }, 5000) && state().at(Value::Current).error.contains("out of range"),
        "Rigol: refused, with its reason: " + state().at(Value::Current).error);
  device.refuses = false;

  // run by a list it answers CC all the same; a mode key ends that
  load->requestOutput(0, true);
  check(waitFor([&] { return state().output; }, 4000), "Rigol: on");
  device.run = "LIST";
  check(waitFor([&] { return !state().modeKnown(); }, 5000) && state().otherMode == "LIST" && state().at(Value::Mode).state != SetState::Failed,
        "Rigol: a list runs: no mode, LIST, no error");
  {
    LoadFrontPanel panel(load);
    // ERR here is the current refused above, the list is none
    const QString tip = panel.display()->toolTip();
    check(panel.display()->modeFlag(0) == "LIST" && tip.contains("LIST runs") && !tip.contains("mode was not set"),
          "Rigol: LIST shown, not as an error: " + tip);
  }
  bool known = false;
  const auto watch = QObject::connect(load, &ElectronicLoad::stateChanged, load, [&] { known = known || state().modeKnown(); });
  waitFor([] { return false; }, 2500);
  check(!known, "Rigol: no CC while the list runs");
  QObject::disconnect(watch);
  device.commands.clear();
  check(load->requestMode(0, Mode::CC) && waitFor([&] { return state().modeKnown() && state().at(Value::Mode).state == SetState::Confirmed; }, 4000)
          && device.commands == QByteArrayList({ ":SOUR:FUNC:MODE FIX", ":SOUR:FUNC CURR" }) && device.run == "FIX",
        "Rigol: back from the list: " + QString(device.commands.join('|')));
  device.commands.clear();
  load->requestMode(0, Mode::CV);
  check(waitFor([&] { return state().mode() == Mode::CV; }) && device.commands == QByteArrayList { ":SOUR:FUNC VOLT" }, "Rigol: then the mode alone again");

  // it switches off by itself: over current, then the temperature
  check(state().output && state().fault.isEmpty(), "Rigol: on, nothing tripped");
  device.status = 2 | 8192;
  waitFor([] { return false; }, 1500);
  check(state().output && state().fault.isEmpty(), "Rigol: still on: no fault");
  device.on = false;
  check(waitFor([&] { return !state().output && state().fault == "OCP"; }, 5000), "Rigol: OCP: " + state().fault);
  device.status = 8192;
  check(waitFor([&] { return state().fault == "OTP"; }, 5000), "Rigol: protection without current and power: OTP, " + state().fault);
  {
    // the front: what tripped in place of ERR, and in the question
    LoadFrontPanel panel(load);
    panel.show();
    check(panel.display()->lastFlag(0) == "OTP", "Rigol: OTP shown: " + panel.display()->lastFlag(0));
    panel.inputKey(0)->click();
    auto *question = panel.findChild<QMessageBox *>();
    check(question && question->text().contains("OTP"), "Rigol: on again asks, with what tripped: " + (question ? question->text() : QString()));
    if (question)
      question->button(QMessageBox::No)->click();
  }
  device.status = 16384;
  load->requestOutput(0, true);
  check(state().fault.isEmpty() && waitFor([&] { return state().output; }, 4000), "Rigol: on again, the fault gone");
  load->requestOutput(0, false);
  check(waitFor([&] { return !state().output; }, 4000), "Rigol: off");
  waitFor([] { return false; }, 1500);
  check(state().fault.isEmpty(), "Rigol: switched off by QtDMM is no fault: " + state().fault);
  ctl.dmm()->close();
}

void testDescribed()
{
  auto describe = [](const QString &model, const QString &ratings)
  {
    QString error;
    const auto d = ScpiDescription::fromJson(QString(R"({ "vendor": "Acme", "model": "%1", "interval": 50, "errors": true, "load": {
        "channels": [ { %2 } ], "measure": { "voltage": ":MEAS:VOLT:DC?", "current": ":MEAS:CURR:DC?" },
        "mode": { "set": ":SOUR:FUNC", "cc": "CURR", "cp": "POW" }, "current": ":SOUR:CURR:LEV:IMM", "power": ":SOUR:POW:LEV:IMM",
        "input": { "query": ":SOUR:INP:STAT?", "on": ":SOUR:INP:STAT ON", "off": ":SOUR:INP:STAT OFF" } } })").arg(model, ratings).toUtf8(), &error);
    check(d && ScpiDescription::add(*d, &error), "the description: " + error);
  };
  describe("EL300", R"("iMax": 20, "pMax": 300)");
  describe("Blind", R"("iMax": 20)");
  FakeLoad device;
  MeterController ctl;
  configure(ctl, device, "Acme EL300", "ScpiCustom");
  ElectronicLoad *load = ctl.electronicLoad();
  check(load && load->channel(0).has(Mode::CP) && !load->channel(0).has(Mode::CV) && load->channel(0).pMax == 300, "a load with the file's modes");
  if (!load)
    return;
  auto state = [load] { return load->state(0); };
  check(ctl.dmm()->open() && waitFor([&] { return state().connected && state().at(Value::Power).value == 20; }, 8000), "connected");
  load->requestValue(0, Value::Power, 50);
  load->requestOutput(0, true);
  check(waitFor([&] { return state().at(Value::Power).value == 50 && state().i == 1 && state().p == 12; }, 4000), "50 W set; U times I without a question for the power");
  device.refuses = true;
  load->requestValue(0, Value::Current, 3);
  check(waitFor([&] { return state().at(Value::Current).state == SetState::Failed; }, 4000) && state().at(Value::Current).error.contains("out of range"),
        "refused, with its reason: " + state().at(Value::Current).error);
  load->allOff();
  check(waitFor([&] { return !device.on && !load->offPending(); }, 4000), "off");
  ctl.dmm()->close();

  MeterController blind;
  configure(blind, device, "Acme Blind", "ScpiCustom");
  check(!blind.electronicLoad() && !blind.outputDevice(), "a rating missing: nothing to set");
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testPlan();
  testSiglent();
  testRigol();
  testDescribed();
  if (failed)
    return 1;
  qInfo("All tests of the SCPI loads passed.");
  return 0;
}
