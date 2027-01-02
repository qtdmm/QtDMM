// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScpiServer: the command interpreter (process()) on program messages the
// way lxi-tools, sigrok's scpi-dmm and hand-written scripts send them, then
// the same over a real TCP connection on localhost, and MdnsResponder's
// answer to a DNS-SD question round-tripped through MdnsMessage::parse.

#include <QRegularExpression>
#include <QtCore>
#include <QtNetwork>
#include <QtTest>
#include <memory>
#include <vector>

#include "service/mdnsbrowser.h"
#include "service/mdnsresponder.h"
#include "logic/simloadnode.h"
#include "logic/simrelaynode.h"
#include "service/scpiserver.h"
#include "core/functiongenerator.h"
#include "core/powersupply.h"
#include "core/projectfolder.h"
#include "recording/resulttable.h"
#include "testutil.h"

namespace
{
/// Two channels; answers at once, later (delayMs) or never.
class TestSupply : public PowerSupply
{
public:
  TestSupply() { channelsChanged(); }
  int channelCount() const override { return 2; }
  ChannelInfo channel(int ch) const override
  {
    ChannelInfo info;
    info.name = QString("CH%1").arg(ch + 1);
    info.uMax = 30;
    info.iMax = 3;
    info.caps = SetVoltage | SetCurrent | MeasureCurrent;
    return info;
  }
  int delayMs = 0;    ///< 0: at once
  bool never = false;
  QList<QString> sent;

protected:
  void sendValue(int ch, Value v, double value) override
  {
    sent << QString("%1%2=%3").arg(v == Value::Voltage ? "U" : "I").arg(ch + 1).arg(value);
    answer([=, this] { confirmValue(ch, v, value); });
  }
  void sendOutput(int ch, bool on) override
  {
    sent << QString("O%1=%2").arg(ch + 1).arg(on);
    answer([=, this] { confirmOutput(ch, on); });
  }

private:
  void answer(const std::function<void()> &f)
  {
    if (never)
      return;
    if (delayMs == 0)
      f();
    else
      QTimer::singleShot(delayMs, this, f);
  }
};
/// One channel with the default limits (sine to 25 MHz, square to 5 MHz,
/// 3 Vpp, offset ±3 V) and one shape of its own; answers at once.
class TestGenerator : public FunctionGenerator
{
public:
  TestGenerator() { channelsChanged(); }
  int channelCount() const override { return 1; }
  ChannelInfo channel(int) const override
  {
    ChannelInfo info;
    info.name = "CH1";
    info.arbitrary = { "Cardiac" };
    return info;
  }
  QList<QString> sent;

protected:
  void sendShape(int ch, Shape shape, const QString &arbitrary) override
  {
    sent << "F=" + (shape == Shape::Arbitrary ? arbitrary : shapeName(shape));
    confirmShape(ch, shape, arbitrary);
  }
  void sendValue(int ch, Value v, double value) override
  {
    sent << QString("V%1=%2").arg(int(v)).arg(value);
    confirmValue(ch, v, value);
  }
  void sendOutput(int ch, bool on) override
  {
    sent << QString("O=%1").arg(on);
    confirmOutput(ch, on);
  }
};
} // namespace

static QString ask(ScpiServer &s, const char *msg)
{
  return QString::fromUtf8(s.process(msg)).trimmed();
}

static ScpiServer::Reading reading(double v, const QString &unit, const QString &port = "voltage.dc")
{
  ScpiServer::Reading r;
  r.value = v;
  r.unit = unit;
  r.port = PortKey::fromString(port);
  r.range = "AUTO";
  r.valid = true;
  r.msecs = QDateTime::currentMSecsSinceEpoch();
  return r;
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  ScpiServer s;
  ScpiDevice sDev;
  s.addDevice(&sDev);
  sDev.setModel("UNI-T UT61E");

  // --- 1. common commands ---
  check(ask(s, "*IDN?") == QString("QtDMM,QtDMM,0,%1").arg(APP_VERSION), "*IDN? " + ask(s, "*IDN?"));
  check(ask(s, "*idn?") == ask(s, "*IDN?"), "case does not matter");
  check(ask(s, "*OPC?") == "1" && ask(s, "*TST?") == "0", "*OPC? *TST?");
  check(s.process("*CLS").isEmpty(), "a command without query answers nothing");
  check(ask(s, "SYST:ERR?") == "0,\"No error\"", "error queue empty");

  // --- 2. readings ---
  check(ask(s, "READ?") == "9.91E+37", "READ? without meter: NaN " + ask(s, "READ?"));
  check(ask(s, "SYSTem:ERRor?").startsWith("-230,"), "... and -230 stale in the queue");
  check(ask(s, "SYST:ERR?").startsWith("-230,"), "(one per query)");
  check(ask(s, "SYST:ERR?") == "0,\"No error\"", "queue drained");

  sDev.setConnected(true);
  sDev.setReading(0, reading(1.2345, "V"));
  check(ask(s, "READ?") == "+1.234500E+00", "READ? " + ask(s, "READ?"));
  check(ask(s, "FETC?") == "+1.234500E+00" && ask(s, "MEAS?") == "+1.234500E+00"
        && ask(s, "MEASure:VOLTage:DC?") == "+1.234500E+00" && ask(s, "SENS:DATA?") == "+1.234500E+00"
        && ask(s, "VAL1?") == "+1.234500E+00", "FETCh? MEASure? MEAS:VOLT:DC? SENS:DATA? VAL1?");
  check(ask(s, "UNIT?") == "\"V\"", "UNIT? " + ask(s, "UNIT?"));
  check(ask(s, "CONF?") == "\"VOLT:DC AUTO\"", "CONF? " + ask(s, "CONF?"));
  check(ask(s, "READ2?") == "9.91E+37", "second value not there yet");
  sDev.setReading(1, reading(0.05, "A", "current.ac"));
  check(ask(s, "READ2?") == "+5.000000E-02" && ask(s, "VAL2?") == "+5.000000E-02", "READ2? VAL2?");
  check(ask(s, "UNIT2?") == "\"A\"" && ask(s, "CONF2?") == "\"CURR:AC AUTO\"", "UNIT2? CONF2?");
  s.process("*CLS");
  check(ask(s, "READ3?").isEmpty() && ask(s, "SYST:ERR?").startsWith("-114,"), "READ3? is out of range");
  s.process("*CLS");

  ScpiServer::Reading ol = reading(qQNaN(), "Ohm", "resistance");   // an overload has no value
  ol.overload = true;
  sDev.setReading(0, ol);
  check(ask(s, "READ?") == "9.9E+37", "overload is +INF " + ask(s, "READ?"));
  ol.value = -qQNaN();   // "-OL": the adapter keeps the sign on the NaN
  sDev.setReading(0, ol);
  check(ask(s, "READ?") == "-9.9E+37" && ask(s, "MEAS:RES?") == "-9.9E+37", "-OL is -INF " + ask(s, "READ?"));
  ol.value = qQNaN();
  sDev.setReading(0, ol);
  check(ask(s, "CONF?") == "\"RES AUTO\"", "resistance");
  check(ask(s, "STAT:QUES?") == "1", "questionable: overload bit " + ask(s, "STAT:QUES?"));
  ScpiServer::Reading old = reading(3.3, "V");
  old.msecs -= ScpiServer::kStaleMs + 1;
  sDev.setReading(0, old);
  check(ask(s, "READ?") == "9.91E+37" && ask(s, "STAT:QUES:COND?") == "8", "a stale reading is NaN, bit 3");
  old.overload = true;
  old.hold = true;
  sDev.setReading(0, old);
  check(ask(s, "STAT:QUES?") == "8", "a stale reading's overload and hold are gone " + ask(s, "STAT:QUES?"));
  sDev.setConnected(false);   // the link lost, QtDMM reconnects
  check(ask(s, "STAT:QUES?") == "12" && ask(s, "INP?") == "0", "lost: bit 2, INP? 0 " + ask(s, "STAT:QUES?"));
  sDev.setConnected(true);
  s.process("*CLS");
  sDev.setReading(0, reading(-2.5e-3, "V"));
  check(ask(s, "READ?") == "-2.500000E-03", "negative, small");

  // --- 2b. channels: a channel list picks the values, several answer in
  //         its order; the meter's values (setChannelCount) are the channels,
  //         1 and 2 always; a broken list is -104, a channel it has not -222 ---
  {
    ScpiServer c;
    ScpiDevice cDev;
    c.addDevice(&cDev);
    cDev.setConnected(true);
    cDev.setChannelCount(3);
    cDev.setReading(0, reading(800, "ppm", "carbon_dioxide"));
    cDev.setReading(1, reading(22.5, "°C", "temperature"));
    check(ask(c, "READ? (@1)") == "+8.000000E+02" && ask(c, "FETC? (@2)") == "+2.250000E+01",
          "channels: (@1) (@2) " + ask(c, "FETC? (@2)"));
    check(ask(c, "FETC? (@3)") == "9.91E+37" && ask(c, "SYST:ERR?").startsWith("-230,"),
          "channels: 3 there, no reading yet");
    cDev.setReading(2, reading(45, "%", "relative_humidity"));
    check(ask(c, "FETC? (@1:3)") == "+8.000000E+02,+2.250000E+01,+4.500000E+01", "channels: (@1:3) " + ask(c, "FETC? (@1:3)"));
    check(ask(c, "READ? (@3,1)") == "+4.500000E+01,+8.000000E+02", "channels: (@3,1) in the list's order");
    check(ask(c, "MEAS:VOLT:DC? (@2)") == "+2.250000E+01" && ask(c, "READ3?") == "+4.500000E+01", "channels: MEAS: and READ3?");
    check(ask(c, "READ2? (@1)") == "+8.000000E+02", "channels: the list before the suffix");
    // a meter that writes "°C" (the UNI-T iENV ones) answers "C" like the others
    check(ask(c, "UNIT? (@1:3)") == "\"ppm\",\"C\",\"%\"" && ask(c, "CONF? (@2)") == "\"TEMP AUTO\"",
          "channels: UNIT? CONF? " + ask(c, "UNIT? (@1:3)"));
    check(ask(c, "QTDMM:CHAN:CAT?") == "1,\"carbon_dioxide\",\"ppm\",2,\"temperature\",\"C\",3,\"relative_humidity\",\"%\"",
          "channels: the catalog " + ask(c, "QTDMM:CHAN:CAT?"));
    // an "x in 1" device: its functions with their channels; none: empty
    check(ask(c, "QTDMM:FUNC:CAT?").isEmpty(), "functions: none for a device with one");
    cDev.setFunctions({ { "psu", "Power supply", { 1, 2 } }, { "dmm", "Multimeter", { 3 } } });
    check(ask(c, "QTDMM:FUNCtion:CATalog?") == "\"psu\",\"Power supply\",\"1,2\",\"dmm\",\"Multimeter\",\"3\"",
          "functions: the catalog " + ask(c, "QTDMM:FUNC:CAT?"));
    cDev.setFunctions({});
    check(ScpiServer::unit("°C") == "C" && ScpiServer::unit("C") == "C" && ScpiServer::unit("°F") == "F"
            && ScpiServer::unit("dF") == "F" && ScpiServer::unit("Ω") == "Ohm" && ScpiServer::unit("Ohm") == "Ohm"
            && ScpiServer::unit("V") == "V",
          "units: one ASCII spelling each");
    c.process("*CLS");
    check(ask(c, "READ? (@4)").isEmpty() && ask(c, "SYST:ERR?").startsWith("-222,"), "channels: (@4) the meter has not");
    // a huge range is refused before it is written out (R14-01)
    for (const char *huge : { "READ? (@1:999999999)", "READ? (@1:2147483647)", "READ? (@0:2)", "READ? (@1:99999999999)" })
    {
      c.process("*CLS");
      check(ask(c, huge).isEmpty() && ask(c, "SYST:ERR?").startsWith("-222,"), QString("channels: %1 is -222").arg(huge));
    }
    for (const char *bad : { "READ? (@", "READ? (@)", "READ? (@3:1)", "READ? (@a)", "READ? (@1,)" })
    {
      c.process("*CLS");
      check(ask(c, bad).isEmpty() && ask(c, "SYST:ERR?").startsWith("-104,"), QString("channels: %1 is -104").arg(bad));
    }
    ScpiServer one;
    ScpiDevice oneDev;
    one.addDevice(&oneDev);
    oneDev.setChannelCount(1);
    check(oneDev.channelCount() == 2 && ask(one, "QTDMM:CHAN:CAT?") == "1,\"\",\"\",2,\"\",\"\"",
          "channels: 1 and 2 always (READ2? as before) " + ask(one, "QTDMM:CHAN:CAT?"));
    oneDev.setReading(4, reading(1, "V"));
    check(oneDev.channelCount() == 5, "channels: a value that comes is a channel");
  }

  // --- 3. several commands in one message, the prefix rule ---
  check(ask(s, "*IDN?;READ?;UNIT?") == QString("QtDMM,QtDMM,0,%1;-2.500000E-03;\"V\"").arg(APP_VERSION),
        "three queries, one line " + ask(s, "*IDN?;READ?;UNIT?"));
  check(ask(s, "SYST:ERR?;VERS?") == "0,\"No error\";1999.0", "second unit continues at SYST: " + ask(s, "SYST:ERR?;VERS?"));
  check(ask(s, ":SYST:ERR?;:READ?") == "0,\"No error\";-2.500000E-03", "absolute headers");
  check(s.process("*RST;*CLS").isEmpty(), "two commands, no query, no answer");
  check(ask(s, "FOO?").isEmpty() && ask(s, "SYST:ERR?").startsWith("-113,"), "unknown header -> -113");
  check(s.process("READ").isEmpty() && ask(s, "SYST:ERR?").startsWith("-100,"), "READ without ? -> -100");
  check(s.process("").isEmpty() && s.process("   ").isEmpty(), "empty message");

  // --- 4. recorder and connection through signals ---
  int starts = 0, stops = 0;
  QList<bool> connects;
  QObject::connect(&sDev, &ScpiDevice::startRecording, [&] { ++starts; });
  QObject::connect(&sDev, &ScpiDevice::stopRecording, [&] { ++stops; });
  QObject::connect(&sDev, &ScpiDevice::connectRequested, [&](bool on) { connects << on; });
  s.process("INIT");
  s.process("INITiate:IMMediate");
  s.process("ABOR");
  check(starts == 2 && stops == 1, "INIT/ABOR");
  sDev.setRecording(true);
  check(ask(s, "STAT:OPER?") == "16", "operation: measuring while recording");
  s.process("INP OFF");
  s.process("INPut:STATe 1");
  s.process("INP");
  check(connects == QList<bool>({false, true}) && ask(s, "SYST:ERR?").startsWith("-109,"), "INPut ON/OFF, missing parameter");
  check(ask(s, "INP?") == "1", "INP? reports connected");
  s.process("*CLS");

  // screen dump as a definite-length block
  check(ask(s, "HCOP:SDUM:DATA?").isEmpty() && ask(s, "SYST:ERR?").startsWith("-240,"), "no screenshot source -> -240");
  s.setScreenshotSource([](const QByteArray &format) { return QByteArray("<") + format + ">"; });
  check(s.process("HCOPy:SDUMp:DATA?") == "#15<PNG>\n", "block: " + QString::fromUtf8(s.process("HCOP:SDUM:DATA?")));
  check(s.process("DISP:DATA?") == "#15<PNG>\n", "DISPlay:DATA? alias");
  s.process("HCOP:SDUM:DATA:FORM BMP");
  check(ask(s, "HCOP:SDUM:DATA:FORM?") == "BMP" && s.process("HCOP:SDUM:DATA?") == "#15<BMP>\n", "format switch");
  s.process("HCOP:SDUM:DATA:FORM GIF");
  check(ask(s, "SYST:ERR?").startsWith("-224,") && ask(s, "HCOP:SDUM:DATA:FORM?") == "BMP", "unknown format rejected");
  check(ScpiServer::block(QByteArray(1234, 'x')).startsWith("#41234x"), "block header for 1234 bytes");
  s.setScreenshotSource([](const QByteArray &) { return QByteArray(100000, char(0xAB)); });
  const QByteArray big = s.process("*OPC?;HCOP:SDUM:DATA?");
  check(big.size() == 2 + 8 + 100000 + 1 && big.startsWith("1;#6100000") && quint8(big[10]) == 0xAB, "binary survives, mixed with text");
  s.setScreenshotSource(nullptr);

  // error queue overflow
  for (int i = 0; i < 25; ++i)
    s.process("NOPE");
  check(ask(s, "SYST:ERR:COUN?") == "20", "queue holds 20");
  QString last;
  for (int i = 0; i < 20; ++i)
    last = ask(s, "SYST:ERR?");
  check(last.startsWith("-350,"), "last entry is the overflow " + last);

  // device clear (VXI-11, HiSLIP) leaves the error queue alone, only *CLS empties it
  s.process("NOPE");
  {
    const ScpiEndpoint ep = s.endpoint();
    if (ep.deviceClear)
      ep.deviceClear();
  }
  check(ask(s, "*STB?") == "4" && ask(s, "SYST:ERR?").startsWith("-113,"), "device clear keeps the error queue");
  {
    // each client its own error queue: one client's mistake is not another's error
    ask(s, "*CLS");
    s.setClient(1);
    ask(s, "FOO?");
    s.setClient(2);
    const bool otherClean = ask(s, "*STB?") == "0" && ask(s, "SYST:ERR?") == "0,\"No error\"";
    s.setClient(1);
    const bool ownError = ask(s, "*STB?") == "4" && ask(s, "SYST:ERR?").startsWith("-113,");
    ask(s, "FOO?");
    s.clientGone(1);
    s.setClient(1);
    const bool goneDropped = ask(s, "SYST:ERR?") == "0,\"No error\"";
    s.setClient(0);
    check(otherClean && ownError && goneDropped && ask(s, "SYST:ERR?") == "0,\"No error\"",
          "error queue per client, dropped when it goes");
  }

  // --- 4b. QtDMM's own commands and CALCulate ---
  {
    ScpiServer q;
    ScpiDevice qDev;
    q.addDevice(&qDev);
    // nothing to ask yet: empty answers, no crash
    check(ask(q, "CALC:AVER:COUN?") == "0" && ask(q, "CALC:AVER:MIN?") == "9.91E+37", "min/max without source");
    check(ask(q, "QTDMM:REC?") == "IDLE,0.000,0,\"\"" && ask(q, "QTDMM:ALAR?") == "0", "recording, alarms without source");
    check(ask(q, "QTDMM:KEY:CAT?") == "\"\"", "keys without source");

    ScpiServer::Sources src;
    src.stats = [] { return ScpiServer::Stats{ 3, 0.1, 2.5, 1.2 }; };
    src.recording = []
    {
      ScpiServer::RecordingState r;
      r.mode = ScpiServer::RecordingState::Record;
      r.seconds = 42.25;
      r.count = 170;
      r.unit = "V";
      return r;
    };
    // per channel: channel 2 min 10, max 20; channel 3 empty; cleared channels counted
    src.channelStats = [](int channel)
    {
      return channel == 1 ? ScpiServer::Stats{ 4, 0.2, 2.0, 1.0 }
             : channel == 2 ? ScpiServer::Stats{ 2, 10, 20, 15 } : ScpiServer::Stats();
    };
    QList<int> cleared;
    src.clearChannelStats = [&cleared](int channel) { cleared << channel; };
    int asked = 0;
    QList<int> askedChannels;
    src.recordingData = [&asked, &askedChannels](int n, int channel)
    {
      asked = n;
      askedChannels << channel;
      if (channel == 2)
        return QList<ScpiServer::Point>{ { 0.25, 22.5, false } };
      if (channel == 3)
        return QList<ScpiServer::Point>();
      return QList<ScpiServer::Point>{ { 0, 1.5, false }, { 0.5, std::nan(""), false }, { 1, std::nan(""), true } };
    };
    QList<ScpiServer::AlarmState> alarms = { { "Over \"5\"", ScpiServer::AlarmState::Raised },
                                             { "Low", ScpiServer::AlarmState::Off } };
    src.alarms = [&alarms] { return alarms; };
    QStringList pressed;
    src.keys = [] { return QStringList{ "range", "hold" }; };
    src.pressKey = [&pressed](const QString &k) { pressed << k; return k != "range"; };
    qDev.setSources(src);
    qDev.setChannelCount(3);
    int clears = 0, acks = 0;
    QStringList marks;
    QObject::connect(&qDev, &ScpiDevice::resetMinMaxRequested, [&] { ++clears; });
    QObject::connect(&qDev, &ScpiDevice::acknowledgeAlarmsRequested, [&] { ++acks; });
    QObject::connect(&qDev, &ScpiDevice::markRequested, [&](const QString &t, const QString &n)
                     { marks << (n.isEmpty() ? t : t + '/' + n); });

    check(ask(q, "CALC:AVER:MIN?;MAX?;AVER?;COUN?") == "+1.000000E-01;+2.500000E+00;+1.200000E+00;3",
          "CALCulate:AVERage " + ask(q, "CALC:AVER:MIN?;MAX?;AVER?;COUN?"));
    q.process("CALCulate:AVERage:CLEar");
    check(clears == 1, "CALC:AVER:CLEar resets min/max");
    q.process("CALC:AVER:CLE?");
    check(ask(q, "SYST:ERR?").startsWith("-100,"), "CLEar is no query");
    // a value's memory of its own: a channel list or CALCulate2
    check(ask(q, "CALC:AVER:MAX? (@2)") == "+2.000000E+01" && ask(q, "CALC2:AVER:MIN?") == "+1.000000E+01",
          "CALC per channel " + ask(q, "CALC:AVER:MAX? (@2)"));
    check(ask(q, "CALC:AVER:MAX? (@1:3)") == "+2.000000E+00,+2.000000E+01,9.91E+37",
          "CALC (@1:3): channel 1's own memory, an empty one NaN " + ask(q, "CALC:AVER:MAX? (@1:3)"));
    check(ask(q, "CALC:AVER:COUN? (@1,2)") == "4,2", "COUNt per channel " + ask(q, "CALC:AVER:COUN? (@1,2)"));
    check(ask(q, "CALC:AVER:MAX? (@5)").isEmpty() && ask(q, "SYST:ERR?").startsWith("-222,"), "CALC (@5): no such channel");
    q.process("CALC:AVER:CLE (@2,3)");
    check(cleared == QList<int>({ 2, 3 }) && clears == 1, "CLEar (@2,3) clears those two only");
    q.process("CALC2:AVER:CLE");
    check(cleared == QList<int>({ 2, 3, 2 }) && clears == 1, "CALC2:AVER:CLEar");

    check(ask(q, "QTDMM:RECord?") == "REC,42.250,170,\"V\"", "QTDMM:RECord? " + ask(q, "QTDMM:REC?"));
    const QByteArray data = q.process("QTDMM:REC:DATA? 500");
    const QByteArray csv = "seconds,value\n0.000,+1.500000E+00\n0.500,nan\n1.000,9.9E+37\n";
    check(asked == 500 && data == ScpiServer::block(csv) + '\n', "RECord:DATA? block " + QString::fromUtf8(data));
    q.process("QTDMM:REC:DATA?");
    check(asked == 100, "100 readings by default");
    q.process("QTDMM:REC:DATA? 99999");
    check(asked == ScpiServer::kMaxDataPoints, "at most 10000");
    q.process("QTDMM:REC:DATA? MAX");
    check(asked == ScpiServer::kMaxDataPoints, "MAX");
    check(q.process("QTDMM:REC:DATA? 0").isEmpty() && ask(q, "SYST:ERR?").startsWith("-222,"), "0 readings: out of range");
    check(q.process("QTDMM:REC:DATA? lots").isEmpty() && ask(q, "SYST:ERR?").startsWith("-104,"), "not a number");
    // per channel: one is the same CSV, several add the channel in front
    askedChannels.clear();
    check(q.process("QTDMM:REC:DATA? 20,(@2)") == ScpiServer::block("seconds,value\n0.250,+2.250000E+01\n") + '\n'
          && asked == 20 && askedChannels == QList<int>({ 2 }), "RECord:DATA? (@2)");
    check(q.process("QTDMM:REC:DATA? (@1:3)")
            == ScpiServer::block("channel,seconds,value\n1,0.000,+1.500000E+00\n1,0.500,nan\n1,1.000,9.9E+37\n"
                                 "2,0.250,+2.250000E+01\n") + '\n' && asked == 100,
          "RECord:DATA? (@1:3), 100 each by default");
    check(q.process("QTDMM:REC:DATA? MAX, (@2)").size() > 0 && asked == ScpiServer::kMaxDataPoints, "MAX with a channel");
    check(q.process("QTDMM:REC:DATA? 10,(@7)").isEmpty() && ask(q, "SYST:ERR?").startsWith("-222,"),
          "RECord:DATA? (@7): no such channel");

    check(ask(q, "QTDMM:ALARm?") == "1" && ask(q, "QTDMM:ALAR:LIST?") == "\"Over \"\"5\"\"\",RAIS,\"Low\",OFF",
          "alarms " + ask(q, "QTDMM:ALAR:LIST?"));
    check(ask(q, "STAT:OPER?") == "512", "operation bit 9 while an alarm is raised " + ask(q, "STAT:OPER?"));
    alarms[0].level = ScpiServer::AlarmState::Acknowledged;
    check(ask(q, "QTDMM:ALAR?") == "1" && ask(q, "STAT:OPER?") == "512", "acknowledged counts as raised");
    q.process("QTDMM:ALARm:ACKnowledge");
    check(acks == 1, "ALARm:ACKnowledge");

    q.process("QTDMM:MARK \"Load on\"");
    q.process("QTDMM:MARK");
    check(marks == QStringList({ "Load on", "SCPI" }), "MARK with and without text");
    marks.clear();
    q.process("QTDMM:MARK 'a;b'");
    q.process("QTDMM:MARK \"x;y\";:QTDMM:MARK 'it''s \"z\"'");
    check(marks == QStringList({ "a;b", "x;y", "it's \"z\"" }) && ask(q, "SYST:ERR?") == "0,\"No error\"",
          "a ; in single or double quotes stays in the string " + marks.join('|'));
    marks.clear();
    q.process("QTDMM:MARK \"Load on\",\"R1 changed, 10 k\"");
    q.process("QTDMM:MARK 'a,b'");
    check(marks == QStringList({ "Load on/R1 changed, 10 k", "a,b" }), "MARK with a text, a comma in quotes " + marks.join('|'));

    // the newest photo of the open project: its path and time, the file in a block
    {
      QTemporaryDir project;
      ProjectFolder::set({});
      check(ask(q, "QTDMM:PHOTo:LAST?") == "\"\",\"\"", "PHOTo:LAST? without a project");
      ProjectFolder::set(project.path());
      check(ask(q, "QTDMM:PHOTo:LAST?") == "\"\",\"\"", "PHOTo:LAST? without a photo");
      q.process("QTDMM:PHOTo:DATA?");
      check(ask(q, "SYST:ERR?").startsWith("-230,"), "PHOTo:DATA? without a photo: -230");
      QDir(project.path()).mkpath("photos");
      auto put = [&](const QString &name, const QByteArray &data)
      {
        QFile f(QDir(project.path()).filePath(name));
        check(f.open(QIODevice::WriteOnly) && f.write(data) == data.size(), "photo written " + name);
      };
      put("photos/photo_2026-11-22_14-03-12.jpg", "first");
      put("photos/photo_2026-11-22_14-03-12_2.jpg", "second of that second");
      put("photos/photo_2026-11-22_09-00-00.png", "older");
      put("photos/notes.txt", "no photo");
      put("photo_2026-11-21_08-00-00.jpg", "older, in the project itself");
      const QString newest = QDir::toNativeSeparators(QDir(project.path()).filePath("photos/photo_2026-11-22_14-03-12_2.jpg"));
      check(ask(q, "QTDMM:PHOTo:LAST?") == "\"" + newest + "\",\"2026-11-22T14:03:12\"",
            "PHOTo:LAST? the newest by its name, _2 after the first " + ask(q, "QTDMM:PHOTo:LAST?"));
      check(q.process("QTDMM:PHOTo:DATA?") == ScpiServer::block("second of that second") + '\n', "PHOTo:DATA? its file in a block");
      q.process("QTDMM:PHOTo:LAST");
      check(ask(q, "SYST:ERR?").startsWith("-100,"), "PHOTo:LAST without ? is no command");
      ProjectFolder::set({});
    }

    check(ask(q, "QTDMM:KEY:CATalog?") == "\"RANGE\",\"HOLD\"", "KEY:CATalog?");
    q.process("QTDMM:KEY \"HOLD\"");
    q.process("QTDMM:KEY hold");
    check(pressed == QStringList({ "hold", "hold" }) && ask(q, "SYST:ERR?") == "0,\"No error\"", "KEY quoted or not");
    q.process("QTDMM:KEY \"PEAK\"");
    check(ask(q, "SYST:ERR?").startsWith("-224,"), "a key the meter does not have");
    q.process("QTDMM:KEY RANGE");
    check(ask(q, "SYST:ERR?").startsWith("-240,"), "a key not sent");
    q.process("QTDMM:KEY");
    check(ask(q, "SYST:ERR?").startsWith("-109,"), "KEY without key");

    q.process("QTDMM:INSTances?");
    check(ask(q, "SYST:ERR?").startsWith("-113,"), "QTDMM:INSTances? is gone");
    q.process("QTDMM:NOPE?");
    check(ask(q, "SYST:ERR?").startsWith("-113,"), "unknown QTDMM header");

    src.keys = [] { return QStringList(); };
    qDev.setSources(src);
    q.process("QTDMM:KEY HOLD");
    check(ask(q, "SYST:ERR?").startsWith("-241,"), "a meter without keys");
  }

  // --- 5. over TCP ---
  // a port the system picks: a fixed one (and the next) may be in use on the
  // build machine - a client's ephemeral port, another job
  const bool listening = s.start(QHostAddress::LocalHost, 0);
  check(listening, "listens on localhost " + s.errorString());
  ScpiServer second;
  ScpiDevice secondDev;
  second.addDevice(&secondDev);
  check(second.start(QHostAddress::LocalHost, s.port()) && second.port() > s.port() && second.port() < s.port() + 10,
        QString("second instance moves to a later port: %1 after %2 (%3)").arg(second.port()).arg(s.port()).arg(second.errorString()));
  second.stop();
  {
    QTcpSocket c;
    c.connectToHost(QHostAddress::LocalHost, s.port());
    check(c.waitForConnected(2000), "client connects");
    c.write("*IDN?\r\nREAD?\n");
    // server and client share this thread: let the event loop run
    QByteArray got;
    for (int i = 0; i < 50 && !got.contains("E-03\n"); ++i)
    {
      QTest::qWait(20);
      got += c.readAll();
    }
    check(got == QString("QtDMM,QtDMM,0,%1\n-2.500000E-03\n").arg(APP_VERSION).toUtf8(),
          "answers over the socket: " + QString::fromUtf8(got));
    c.write("*CLS");   // no terminator: nothing happens
    c.waitForBytesWritten(500);
    QTest::qWait(100);
    check(s.clientCount() == 1, "one client");
    c.disconnectFromHost();
    if (c.state() != QAbstractSocket::UnconnectedState)
      c.waitForDisconnected(1000);
    QTest::qWait(100);
    check(s.clientCount() == 0, "client gone");
  }
  s.stop();

  // QTDMM:REC:SAVE waits for its file, the other clients go on: a short save
  // begun first answers when it is done, not when a longer one after it is
  {
    ScpiServer saver;
    ScpiDevice saverDev;
    ScpiServer::Sources src;
    src.saveRecording = [](const QString &name, bool, const std::function<void(const QString &)> &done)
    {
      QTimer::singleShot(name == "long" ? 1500 : 100, [done, name]
                         { done(name == "taken" ? QStringLiteral("-257,File name error; written already") : QString()); });
    };
    saverDev.setSources(src);
    saver.addDevice(&saverDev);
    check(saver.start(QHostAddress::LocalHost, 0), "saver listens");
    QTcpSocket first, second;
    first.connectToHost(QHostAddress::LocalHost, saver.port());
    second.connectToHost(QHostAddress::LocalHost, saver.port());
    check(first.waitForConnected(2000) && second.waitForConnected(2000), "two clients");
    QElapsedTimer t;
    t.start();
    first.write("QTDMM:REC:SAVE short\n*OPC?\n");
    first.flush();
    QTest::qWait(20);
    second.write("QTDMM:REC:SAVE long\n*OPC?\n");
    second.flush();
    QByteArray a, b;
    qint64 firstAt = -1, secondAt = -1;
    while ((firstAt < 0 || secondAt < 0) && t.elapsed() < 5000)
    {
      QTest::qWait(10);
      a += first.readAll();
      b += second.readAll();
      if (firstAt < 0 && a.contains('\n'))
        firstAt = t.elapsed();
      if (secondAt < 0 && b.contains('\n'))
        secondAt = t.elapsed();
    }
    check(firstAt >= 0 && firstAt < 1000 && secondAt >= 1400,
          QString("the short save answers at once: after %1 ms, the long one after %2 ms").arg(firstAt).arg(secondAt));
    // its error is this client's, in the queue before the next line runs
    first.write("QTDMM:REC:SAVE taken\nSYST:ERR?\n");
    first.flush();
    QByteArray err;
    for (int i = 0; i < 100 && !err.contains('\n'); ++i)
    {
      QTest::qWait(10);
      err += first.readAll();
    }
    check(err.startsWith("-257,"), "the error of a save, to its client: " + QString::fromUtf8(err));
    second.write("SYST:ERR?\n");
    second.flush();
    QByteArray none;
    for (int i = 0; i < 100 && !none.contains('\n'); ++i)
    {
      QTest::qWait(10);
      none += second.readAll();
    }
    check(none.startsWith("0,"), "not the other client's: " + QString::fromUtf8(none));
    saver.stop();
  }

  // --- 6. mDNS responder: the answer to a browse ---
  MdnsResponder responder;
  // The answer is built without touching the network. start() is only needed
  // because the service and host names come from it - and it would announce
  // this test run to the whole network, so it stays off unless
  // QTDMM_TEST_MDNS is set (and it is never set in CI).
  QMap<QString, QString> txt;
  txt["model"] = "UNI-T UT61E";
  const bool live = qEnvironmentVariableIsSet("QTDMM_TEST_MDNS")
                    ? responder.start("_scpi-raw._tcp", "QtDMM test", 5025, txt)
                    : responder.prepare("_scpi-raw._tcp", "QtDMM test", 5025, txt);
  if (live)
  {
    const QByteArray q = MdnsMessage::query("_scpi-raw._tcp.local");
    const QByteArray a = responder.answer(q, QHostAddress("192.168.1.20"));
    const QList<MdnsMessage::Record> records = MdnsMessage::parse(a);
    check(records.size() == 4, QString("PTR, SRV, TXT, A (%1)").arg(records.size()));
    MdnsBrowser browser;
    // the browser only assembles what it asked for
    browser.browse("_scpi-raw._tcp.local", 10);
    browser.handlePacket(a);
    browser.stop();
    check(browser.services().size() == 1, "the browser sees one service");
    if (!browser.services().isEmpty())
    {
      const MdnsBrowser::Service svc = browser.services().first();
      check(svc.instance == "QtDMM test" && svc.port == 5025 && svc.host == responder.hostName().toLower()
            && svc.address == QHostAddress("192.168.1.20") && svc.txt.value("model") == "UNI-T UT61E",
            "instance, port, host, address, txt: " + svc.instance + " " + svc.host);
    }
    check(responder.answer(MdnsMessage::query("_other._tcp.local"), QHostAddress("192.168.1.20")).isEmpty(),
          "no answer for another service");
    const QList<MdnsMessage::Record> enumeration =
      MdnsMessage::parse(responder.answer(MdnsMessage::query("_services._dns-sd._udp.local"), QHostAddress("192.168.1.20")));
    check(enumeration.size() == 1 && enumeration.first().target == "_scpi-raw._tcp.local", "service enumeration");
    // the goodbye carries ttl 0
    const QList<MdnsMessage::Record> bye = MdnsMessage::parse(responder.answer(q, QHostAddress("192.168.1.20"), 0));
    check(bye.size() == 4 && bye.first().ttl == 0, "goodbye packet");
    responder.stop();
  }
  else
    qInfo() << "no multicast interface, responder not exercised";
  if (!qEnvironmentVariableIsSet("QTDMM_TEST_MDNS"))
    qInfo() << "mDNS announcement not sent (set QTDMM_TEST_MDNS to announce on the network)";

  // --- INSTrument: several meters on one server, the commands go to the chosen one ---
  {
    ScpiServer m;
    check(ask(m, "INST:CAT?") == "\"\"" && ask(m, "INST:NSEL?") == "0", "INST: no meter");
    check(ask(m, "*IDN?").startsWith("QtDMM,QtDMM,"), "*IDN? without a meter: fixed");
    ScpiDevice a, b, c;
    a.setName("UT61E bench");
    b.setName("SmartShunt");
    c.setName("smartshunt");
    a.setModel("UNI-T UT61E");
    b.setModel("Victron SmartShunt");
    a.setConnected(true);
    b.setConnected(true);
    a.setReading(0, reading(1.5, "V"));
    b.setReading(0, reading(12.8, "V"));
    b.setReading(1, reading(-2.5, "A", "current.dc"));
    m.addDevice(&a);
    m.addDevice(&b);
    m.addDevice(&c);
    check(ask(m, "INST:CAT?") == "\"UT61E_BENCH\",\"SMARTSHUNT\",\"SMARTSHUNT_2\"",
          "INST:CAT? upper case, '_', a second name with _2: " + ask(m, "INST:CAT?"));
    check(ask(m, "INST:CAT:FULL?") == "\"UT61E_BENCH\",1,\"SMARTSHUNT\",2,\"SMARTSHUNT_2\",3", "INST:CAT:FULL?");
    check(ask(m, "INST?") == "UT61E_BENCH" && ask(m, "INST:NSEL?") == "1" && ask(m, "READ?") == "+1.500000E+00",
          "the first meter at first");
    m.process("INST:SEL SmartShunt");
    check(ask(m, "INST:SEL?") == "SMARTSHUNT" && ask(m, "READ?") == "+1.280000E+01" && ask(m, "READ2?") == "-2.500000E+00"
            && ask(m, "*IDN?").startsWith("QtDMM,QtDMM,"),
          "INST:SEL: READ? and READ2? of the SmartShunt, *IDN? stays QtDMM");
    m.process("INST:NSEL 1");
    check(ask(m, "INST?") == "UT61E_BENCH" && ask(m, "READ2?") == "9.91E+37", "INST:NSEL 1: back, its own second value");
    m.process("INSTrument \"smartshunt_2\"");
    check(ask(m, "INST:NSEL?") == "3", "INSTrument with a quoted name, any case");
    m.process("*CLS");
    m.process("INST:SEL NOSUCH");
    check(ask(m, "SYST:ERR?").startsWith("-224,") && ask(m, "INST:NSEL?") == "0", "unknown name: -224, none chosen");
    m.process("INST:NSEL 3;:INST:SEL NOSUCH;:CALC:AVER:CLE");
    check(ask(m, "SYST:ERR?").startsWith("-224,") && ask(m, "SYST:ERR?").startsWith("-241,"),
          "a command after a failed choice goes nowhere: -241");
    m.process("QTDMM:OUTP:ALL:OFF");
    check(ask(m, "SYST:ERR?").startsWith("0,"), "the emergency off works with none chosen");
    m.process("INST:NSEL 3");
    m.process("INST:NSEL 4");
    check(ask(m, "SYST:ERR?").startsWith("-224,"), "INST:NSEL beyond: -224");
    m.process("INST:SEL");
    check(ask(m, "SYST:ERR?").startsWith("-109,"), "INST:SEL without a name: -109");
    // requests go to the chosen meter
    int connA = 0, connB = 0;
    QObject::connect(&a, &ScpiDevice::connectRequested, [&] { ++connA; });
    QObject::connect(&b, &ScpiDevice::connectRequested, [&] { ++connB; });
    m.process("INST:NSEL 2;:INP OFF");
    check(connA == 0 && connB == 1, "INPut OFF goes to the chosen meter");
    // the chosen one goes: none, until INSTrument chooses again; another
    // one goes: the choice stays. A name stays with its meter
    m.removeDevice(&b);
    m.process("*CLS");
    m.process("INP OFF");
    check(ask(m, "INST?") == "\"\"" && ask(m, "READ?") == "9.91E+37" && ask(m, "SYST:ERR?").startsWith("-241,")
            && connA == 0,
          "the chosen meter removed: none");
    m.process("INST:NSEL 2");
    {
      ScpiDevice gone;
      gone.setName("gone");
      m.addDevice(&gone);
    }
    check(ask(m, "INST:CAT?") == "\"UT61E_BENCH\",\"SMARTSHUNT_2\"" && ask(m, "INST?") == "SMARTSHUNT_2",
          "a destroyed meter leaves the catalog, the choice stays: " + ask(m, "INST:CAT?"));
  }

  // --- SOURce / OUTPut: a power supply's setpoints and outputs ---
  {
    ScpiServer p;
    ScpiDevice meter, psu;
    meter.setName("meter");
    psu.setName("psu");
    TestSupply supply;
    supply.setConfirmTimeout(300);
    psu.setPowerSupply(&supply);
    p.addDevice(&meter);
    p.addDevice(&psu);
    check(p.process("VOLT 5").isEmpty() && ask(p, "SYST:ERR?").startsWith("-241,"), "a meter has no supply");
    p.process("INST:SEL PSU");
    check(p.process("SOUR:VOLT 5").isEmpty() && ask(p, "SYST:ERR?").startsWith("-203,") && supply.sent.isEmpty(),
          "off in the settings: a setpoint is refused");
    p.process("OUTP ON");
    check(ask(p, "SYST:ERR?").startsWith("-203,") && supply.sent.isEmpty(), "... and so is OUTP ON");
    p.process("OUTP OFF");
    check(ask(p, "SYST:ERR?").startsWith("0,") && supply.sent == QList<QString>{ "O1=0" }, "OUTP OFF always works");
    supply.sent.clear();

    p.lockRemote();
    check(p.remoteLocked(), "locked also while nothing is allowed: alarms go by it too");
    p.setOutputControl(true);
    p.process("VOLT 5");
    const QString setError = ask(p, "SYST:ERR?");
    p.process("OUTP ON");
    check(p.remoteLocked() && setError.contains("emergency off") && ask(p, "SYST:ERR?").startsWith("-203,") && supply.sent.isEmpty(),
          "locked by the emergency off: neither set nor on");
    p.setOutputControl(true);   // the settings applied again
    check(p.remoteLocked(), "... also after the settings are applied");
    p.process("OUTP OFF");
    check(ask(p, "SYST:ERR?").startsWith("0,") && supply.sent == QList<QString>{ "O1=0" }, "... off works");
    supply.sent.clear();
    p.unlockRemote();
    // switched off by an alarm: not on again from here until a person did
    supply.holdOff(0, "Alarm Hot \"A\"");
    supply.sent.clear();
    p.process("OUTP ON");
    const QString heldError = ask(p, "SYST:ERR?");
    check(heldError.startsWith("-203,") && heldError.contains("Alarm Hot") && supply.sent.isEmpty(), "held off by an alarm: " + heldError);
    // as the Python package reads it (_ERROR in qtdmm/__init__.py): quotes inside are doubled
    static const QRegularExpression whole(R"re(^-?\d+,"(?:[^"]|"")*"$)re");
    check(whole.match(heldError).hasMatch() && heldError.contains("\"\"A\"\""), "... one SCPI string: " + heldError);
    // an answer is one line, whatever the name holds
    supply.holdOff(0, "Hot\nplate\t1");
    supply.sent.clear();
    p.process("OUTP ON");
    const QString brokenName = ask(p, "SYST:ERR?");
    check(brokenName.contains("\"\"Hot plate 1\"\"") && !brokenName.contains('\n') && whole.match(brokenName).hasMatch(),
          "a line break in the alarm's name: " + brokenName);
    p.process("VOLT 5.25");
    check(supply.sent == QList<QString>{ "U1=5.25" } && ask(p, "SYST:ERR?").startsWith("0,"), "... a setpoint is taken");
    check(supply.requestOutput(0, true) && supply.heldOffBy(0).isEmpty(), "... a person may");
    supply.requestOutput(0, false);
    supply.sent.clear();
    p.process("SOUR:VOLT 5.5;CURR 0.25;:OUTP ON");
    check(supply.sent == QList<QString>{ "U1=5.5", "I1=0.25", "O1=1" }, "SOUR:VOLT;CURR;:OUTP ON " + supply.sent.join(' '));
    check(ask(p, "SOUR:VOLT?") == "+5.500000E+00" && ask(p, "CURR?") == "+2.500000E-01" && ask(p, "OUTP?") == "1",
          "the queries answer what was read back");
    check(ask(p, "*OPC?") == "1" && ask(p, "SYST:ERR?").startsWith("0,"), "*OPC? confirmed");
    supply.sent.clear();
    p.process("SOURce2:VOLTage:LEVel:IMMediate:AMPLitude 12;:OUTPut2:STATe 1");
    check(supply.sent == QList<QString>{ "U2=12", "O2=1" }, "channel 2 by suffix, long forms " + supply.sent.join(' '));
    p.process("SOUR3:VOLT 1");
    check(ask(p, "SYST:ERR?").startsWith("-114,"), "channel 3 does not exist");
    p.process("VOLT 31");
    check(ask(p, "SYST:ERR?").startsWith("-222,"), "beyond the device's limit: refused, not clamped");
    PowerSupply::ChannelSettings limited = supply.settings(0);
    limited.uMax = 10;
    supply.setSettings(0, limited);
    p.process("VOLT 12");
    check(ask(p, "SYST:ERR?").startsWith("-222,"), "the channel's own limit holds too");
    supply.sent.clear();
    p.process("VOLT MAX;CURR MIN");
    check(supply.sent == QList<QString>{ "U1=10", "I1=0" }, "MAX / MIN " + supply.sent.join(' '));
    check(ask(p, "VOLT? MAX") == "+1.000000E+01" && ask(p, "VOLT? MIN") == "+0.000000E+00",
          "VOLT? MAX / MIN: the limits, not the setpoint " + ask(p, "VOLT? MAX"));
    check(ask(p, "VOLT? foo").isEmpty() && ask(p, "SYST:ERR?").startsWith("-224,"), "VOLT? foo refused");
    p.process("VOLT abc");
    check(ask(p, "SYST:ERR?").startsWith("-224,"), "not a number");
    p.process("SOUR:VOLT:FOO 1");
    check(ask(p, "SYST:ERR?").startsWith("-113,"), "an unknown node");

    // *OPC? waits for the read-back
    supply.delayMs = 100;
    p.process("VOLT 3;OUTP OFF");
    QElapsedTimer t;
    t.start();
    check(ask(p, "*OPC?") == "1" && t.elapsed() >= 80 && ask(p, "VOLT?") == "+3.000000E+00" && ask(p, "OUTP?") == "0",
          QString("*OPC? waited %1 ms for the answer").arg(t.elapsed()));
    supply.never = true;
    p.process("VOLT 4");
    t.restart();
    check(ask(p, "*OPC?") == "1" && t.elapsed() >= 250 && ask(p, "SYST:ERR?").startsWith("-240,"),
          QString("no answer: *OPC? gives up after the timeout (%1 ms), -240 queued").arg(t.elapsed()));
    supply.never = false;
    supply.delayMs = 0;

    // QTDMM:OUTPut:ALL:OFF: the emergency off, even with control off
    p.process("OUTP ON;OUTP2 ON");
    p.setOutputControl(false);
    int allOff = 0;
    p.setAllOff([&] { ++allOff; supply.allOff(); });
    p.process("QTDMM:OUTP:ALL:OFF");
    check(allOff == 1 && ask(p, "OUTP?") == "0" && ask(p, "OUTP2?") == "0" && ask(p, "SYST:ERR?").startsWith("0,"),
          "QTDMM:OUTPut:ALL:OFF");
    // *OPC? after it waits for the confirmation, also of a device not chosen
    p.setOutputControl(true);
    p.process("OUTP ON");
    supply.delayMs = 150;
    p.process("INST:SEL METER");
    p.process("QTDMM:OUTP:ALL:OFF");
    t.restart();
    check(ask(p, "*OPC?") == "1" && t.elapsed() >= 120 && !supply.offPending() && ask(p, "SYST:ERR?").startsWith("0,"),
          QString("*OPC? after ALL:OFF waited %1 ms").arg(t.elapsed()));
    t.restart();
    check(ask(p, "*OPC?") == "1" && t.elapsed() < 100, "... once only");
    supply.delayMs = 0;
    p.process("INST:SEL PSU");
    p.process("OUTP ON");
    supply.never = true;
    p.process("QTDMM:OUTP:ALL:OFF");
    const QString opc = ask(p, "*OPC?"), notOff = ask(p, "SYST:ERR?");
    check(opc == "1" && notOff.startsWith("-240,"), "... a silent device is an error " + notOff);
    p.process("*CLS");
    supply.never = false;
    supply.allOff();
    p.setOutputControl(false);
  }

  // --- SOURce / OUTPut: a function generator ---
  {
    ScpiServer g;
    ScpiDevice dev;
    TestGenerator gen;
    dev.setFunctionGenerator(&gen);
    g.addDevice(&dev);
    g.process("FREQ 1000");
    check(ask(g, "SYST:ERR?").startsWith("-203,") && gen.sent.isEmpty(), "off in the settings: refused");
    g.setOutputControl(true);
    g.process("FUNC SQU;:FREQ 1 kHz;:VOLT 2;:VOLT:OFFS -0.5;:OUTP ON");
    check(gen.sent == QList<QString>{ "F=square", "V0=1000", "V1=2", "V2=-0.5", "O=1" }, "FUNC FREQ VOLT OFFS OUTP " + gen.sent.join(' '));
    check(ask(g, "FUNC?") == "SQU" && ask(g, "FREQ?") == "+1.000000E+03" && ask(g, "VOLT?") == "+2.000000E+00"
            && ask(g, "SOUR:VOLT:LEV:IMM:OFFS?") == "-5.000000E-01" && ask(g, "OUTP?") == "1" && ask(g, "*OPC?") == "1",
          "the queries answer what was read back");
    check(ask(g, "SYST:ERR?").startsWith("0,"), "no error so far " + ask(g, "SYST:ERR?"));
    gen.sent.clear();
    g.process("SOUR1:FUNC:SHAP SINusoid;:SOUR:FREQ:CW 2.5MHZ;:FUNC cardiac");
    check(gen.sent == QList<QString>{ "F=sine", "V0=2.5e+06", "F=Cardiac" } && ask(g, "FUNC?") == "\"Cardiac\"",
          "long forms, MHz, a shape of the device " + gen.sent.join(' '));
    g.process("FUNC SINE;:FREQ 30E6");
    check(ask(g, "SYST:ERR?").startsWith("-222,"), "a sine goes to 25 MHz only");
    g.process("FUNC TRIangle");
    check(ask(g, "SYST:ERR?").startsWith("-224,"), "a shape it has not");
    g.process("VOLT 2.9;VOLT:OFFS 2");
    check(ask(g, "SYST:ERR?").startsWith("-222,"), "the offset leaves room for the amplitude");
    g.process("CURR 1");
    check(ask(g, "SYST:ERR?").startsWith("-113,"), "a generator has no current");
    check(ask(g, "FREQ? MAX") == "+2.500000E+07", "FREQ? MAX: the limit of the shape " + ask(g, "FREQ? MAX"));
    g.process("SOUR2:FREQ 1");
    check(ask(g, "SYST:ERR?").startsWith("-114,"), "one channel only");
    g.setOutputControl(false);
    g.process("QTDMM:OUTP:ALL:OFF");
    check(ask(g, "OUTP?") == "0" && ask(g, "SYST:ERR?").startsWith("0,"), "the emergency off reaches it, control off");
  }

  // --- a relay card: ROUTe and OUTPut ---
  {
    ScpiServer r;
    ScpiDevice dev;
    SimRelayNode node;
    RelayCard *card = node.relayCard();
    r.process("ROUT:CLOS (@1)");
    check(ask(r, "SYST:ERR?").startsWith("-241,"), "relays: none there");
    dev.setRelayCard(card);
    r.addDevice(&dev);
    r.process("ROUT:CLOS (@1)");
    check(ask(r, "SYST:ERR?").startsWith("-203,") && !card->outputOn(0), "relays: off in the settings, refused");
    r.process("ROUT:OPEN (@1)");
    check(ask(r, "SYST:ERR?").startsWith("0,"), "relays: open is always allowed");
    r.setOutputControl(true);
    r.process("ROUTe:CLOSe (@1,3:4)");
    check(card->outputOn(0) && !card->outputOn(1) && card->outputOn(2) && card->outputOn(3) && ask(r, "*OPC?") == "1"
            && ask(r, "SYST:ERR?").startsWith("0,"), "relays: a list closed");
    check(ask(r, "ROUT:CLOS? (@1:4)") == "1,0,1,1" && ask(r, "ROUT:OPEN? (@1:2)") == "0,1" && ask(r, "OUTP3?") == "1", "relays: read");
    r.process("OUTP2 ON;:ROUT:OPEN (@1)");
    check(ask(r, "ROUT:CLOS? (@1:4)") == "0,1,1,1", "relays: OUTPut2 and OPEN");
    for (const auto &[line, error] : { std::pair<const char *, const char *>{ "ROUT:CLOS", "-109," }, { "ROUT:CLOS (@5)", "-222," },
                                       { "ROUT:CLOS 1", "-104," }, { "ROUT:CLOS (@2,2)", "-224," }, { "ROUT:SCAN (@1)", "-113," },
                                       { "ROUT:CLOS:ALL", "-113," }, { "OUTP5 ON", "-114," }, { "VOLT 1", "-241," } })
    {
      r.process(line);
      const QString said = ask(r, "SYST:ERR?");
      check(said.startsWith(QLatin1String(error)), QString("relays: %1 refused: %2").arg(line, said));
    }
    check(ask(r, "ROUT:CLOS? (@1:4)") == "0,1,1,1", "relays: nothing switched by what was refused");
    // the emergency off leaves the exempted one, ROUTe:OPEN:ALL does not
    card->setSettings(2, { {}, "Fan", true });
    r.process("QTDMM:OUTP:ALL:OFF");
    check(ask(r, "ROUT:CLOS? (@1:4)") == "0,0,1,0" && ask(r, "*OPC?") == "1", "relays: the emergency off, the fan stays");
    r.process("ROUT:OPEN:ALL");
    check(ask(r, "ROUT:CLOS? (@1:4)") == "0,0,0,0" && ask(r, "SYST:ERR?").startsWith("0,"), "relays: OPEN:ALL is all of them");
  }

  // --- an electronic load: FUNCtion, its setpoints, SOURce:INPut / OUTPut ---
  {
    ScpiServer l;
    ScpiDevice dev;
    SimLoadNode node;
    ElectronicLoad *load = node.electronicLoad();
    dev.setElectronicLoad(load);
    l.addDevice(&dev);
    l.process("FUNC VOLT");
    check(ask(l, "SYST:ERR?").startsWith("-203,") && node.mode() == ElectronicLoad::Mode::CC,
          "load: off in the settings, the mode refused");
    l.setOutputControl(true);
    l.process("FUNC VOLT;:VOLT 10.5;:SOUR:INP ON");
    check(node.mode() == ElectronicLoad::Mode::CV && node.setpoint(ElectronicLoad::Mode::CV) == 10.5 && node.input(),
          "load: FUNC VOLT, VOLT 10.5, SOUR:INP ON");
    check(ask(l, "FUNC?") == "VOLT" && ask(l, "VOLT?") == "+1.050000E+01" && ask(l, "SOUR:INP:STAT?") == "1"
            && ask(l, "OUTP?") == "1" && ask(l, "*OPC?") == "1" && ask(l, "SYST:ERR?").startsWith("0,"),
          "load: the queries answer what was read back");
    l.process("SOURce1:FUNCtion RESistance;:RESistance:LEVel:IMMediate 47OHM;:POW 20W;:CURR 2A");
    check(node.mode() == ElectronicLoad::Mode::CR && node.setpoint(ElectronicLoad::Mode::CR) == 47
            && node.setpoint(ElectronicLoad::Mode::CP) == 20 && node.setpoint(ElectronicLoad::Mode::CC) == 2
            && ask(l, "SYST:ERR?").startsWith("0,"),
          "load: long forms, units, the setpoints of other modes");
    l.process("CURR 500mA");
    check(node.setpoint(ElectronicLoad::Mode::CC) == 0.5, "load: CURR 500mA (S3)");
    l.process("RES 0.2 kOhm;:POW 1500 mW;:VOLT 12");
    check(node.setpoint(ElectronicLoad::Mode::CR) == 200 && node.setpoint(ElectronicLoad::Mode::CP) == 1.5
            && node.setpoint(ElectronicLoad::Mode::CV) == 12 && ask(l, "SYST:ERR?").startsWith("0,"),
          "load: kOhm, mW, no unit (S3)");
    l.process("RES 1MOHM");
    check(ask(l, "SYST:ERR?").startsWith("-222,"), "load: MOHM is mega, beyond its range");
    l.process("CURR 5 mV");
    check(ask(l, "SYST:ERR?").startsWith("-224,"), "load: volts are no current");
    // the value MEASure names (S1): U, I, P
    {
      auto value = [](double v, Quantity q, const char *unit)
      {
        ScpiDevice::Reading r;
        r.valid = true;
        r.value = v;
        r.port.quantity = q;
        r.unit = unit;
        r.msecs = QDateTime::currentMSecsSinceEpoch();
        return r;
      };
      dev.setConnected(true);
      dev.setReading(0, value(11.75, Quantity::Voltage, "V"));
      dev.setReading(1, value(0.5, Quantity::Current, "A"));
      dev.setReading(2, value(5.875, Quantity::Power, "W"));
      check(ask(l, "MEAS:VOLT?") == "+1.175000E+01" && ask(l, "MEAS:CURR?") == "+5.000000E-01"
              && ask(l, "MEAS:POW:DC?") == "+5.875000E+00",
            "load: MEAS:VOLT?, CURR?, POW? each its own: " + ask(l, "MEAS:CURR?"));
      check(ask(l, "READ?") == "+1.175000E+01" && ask(l, "MEAS:CURR? (@3)") == "+5.875000E+00"
              && ask(l, "MEAS:TEMP?") == "+1.175000E+01",
            "load: READ? the first, a channel list as it says, what it does not measure the first");
    }
    // its name as My devices shows it (S2)
    dev.setName("Electronic load 1");
    l.process("INST:SEL \"electronic LOAD 1\"");
    check(ask(l, "INST?") == "ELECTRONIC_LOAD_1" && ask(l, "SYST:ERR?").startsWith("0,"), "load: chosen by its name as shown");
    l.process("INST ELECTRONIC_LOAD_1");
    check(ask(l, "SYST:ERR?").startsWith("0,"), "load: by its SCPI name");
    // set by a node: refused with its name (P3)
    {
      const int owner = 0;
      load->claimExternal(0, &owner, "Ramp");
      l.process("CURR 1");
      const QString value = ask(l, "SYST:ERR?");
      l.process("FUNC POW");
      check(value.startsWith("-240,") && value.contains("Ramp") && ask(l, "SYST:ERR?").contains("Ramp"),
            "load: set by a node, the error names it " + value);
      load->releaseExternal(0, &owner);
    }
    l.process("RES 47;:POW 20;:CURR 2");
    check(ask(l, "RES? MIN") == "+5.000000E-02" && ask(l, "CURR? MAX") == "+4.000000E+01", "load: MIN and MAX");
    l.process("CURR 41");
    check(ask(l, "SYST:ERR?").startsWith("-222,"), "load: beyond its rating refused");
    l.process("FUNC LED");
    check(ask(l, "SYST:ERR?").startsWith("-224,"), "load: a mode it does not know");
    l.process("SOUR2:CURR 1");
    check(ask(l, "SYST:ERR?").startsWith("-114,"), "load: one channel only");
    l.process("OUTP OFF");
    check(!node.input(), "load: OUTP OFF switches the input");
    // a real load drawing: another mode only with the input off (L2)
    {
      ScpiServer rl;
      ScpiDevice rd;
      struct Asking : ElectronicLoad
      {
        Asking() { channelsChanged(); }
        int channelCount() const override { return 1; }
        ChannelInfo channel(int) const override { return ChannelInfo(); }
        bool confirmOutputOn() const override { return true; }
        void sendValue(int ch, Value v, double value) override { confirmValue(ch, v, value); }
        void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
      } real;
      rd.setElectronicLoad(&real);
      rl.addDevice(&rd);
      rl.setOutputControl(true);
      rl.process("SOUR:INP ON;:FUNC VOLT");
      check(ask(rl, "SYST:ERR?").startsWith("-221,") && real.state(0).mode() == ElectronicLoad::Mode::CC,
            "real load, input on: the mode refused");
      rl.process("SOUR:INP OFF;:FUNC VOLT");
      check(ask(rl, "SYST:ERR?").startsWith("0,") && real.state(0).mode() == ElectronicLoad::Mode::CV,
            "input off: the mode changes");
    }
    l.process("SOUR:INP ON");
    l.setOutputControl(false);
    l.process("QTDMM:OUTP:ALL:OFF");
    check(!node.input() && ask(l, "SYST:ERR?").startsWith("0,"), "load: the emergency off reaches it, control off");
  }

  // --- remote control: what a client switched on goes off when it goes ---
  {
    ScpiServer r;
    ScpiDevice psu;
    TestSupply supply;
    psu.setPowerSupply(&supply);
    r.addDevice(&psu);
    r.setOutputControl(true);
    QList<int> counts;
    int offs = 0;
    QObject::connect(&r, &ScpiServer::remoteClientsChanged, [&](int n) { counts << n; });
    QObject::connect(&r, &ScpiServer::remoteOutputsOff, [&](int n) { offs += n; });
    const ScpiEndpoint ep = r.endpoint();
    ep.run("OUTP ON;OUTP2 ON", 11);
    ep.run("VOLT 3", 12);   // only a setpoint: counted, nothing to switch off
    check(r.remoteClients() == 2 && counts == QList<int>{ 1, 2 }, "two clients control outputs");
    ep.run("OUTP2 OFF", 11);   // switched off by itself: not its any more
    ep.gone(11);
    check(!supply.state(0).output && offs == 1 && r.remoteClients() == 1, "client 11 went: its output CH1 is off");
    ep.run("OUTP2 ON;:QTDMM:REM:HOLD ON", 13);
    check(ask(r, "QTDMM:REM:HOLD?") == "0", "HOLD is per connection (process() has none)");
    ep.gone(13);
    check(supply.state(1).output && offs == 1, "HOLD ON: client 13's output stays on");
    ep.gone(12);
    check(r.remoteClients() == 0 && counts.last() == 0, "all gone");
    // QtDMM quits: what clients switched on goes off, held outputs stay,
    // and nothing goes on any more (R26-03)
    supply.allOff();
    ep.run("OUTP ON", 14);
    ep.run("OUTP2 ON;:QTDMM:REM:HOLD ON", 15);
    r.releaseOutputs();
    check(!supply.state(0).output && supply.state(1).output && r.remoteClients() == 0, "quitting: off, the held one stays");
    ep.run("OUTP ON", 14);
    check(!supply.state(0).output, "quitting: nothing on any more");
    r.setOutputControl(true);
    offs = 0;
    r.process("QTDMM:REM:HOLD ON");
    check(ask(r, "SYST:ERR?").startsWith("-221,"), "HOLD without a connection");

    // the raw socket: a script that drops its connection
    check(r.start(QHostAddress::LocalHost, 0) || r.start(QHostAddress::LocalHost, 5199), "listening");
    supply.allOff();
    QTcpSocket c;
    c.connectToHost(QHostAddress::LocalHost, r.port());
    check(c.waitForConnected(2000), "connected");
    c.write("OUTP ON\n");
    c.flush();
    QElapsedTimer t;
    t.start();
    while (!supply.state(0).output && t.elapsed() < 2000)
      QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    check(supply.state(0).output && r.remoteClients() == 1, "over TCP: on, one script");
    c.abort();
    t.restart();
    while (supply.state(0).output && t.elapsed() < 2000)
      QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    check(!supply.state(0).output && r.remoteClients() == 0, "the connection dropped: off again");
    r.stop();
  }

  // the scripts' own way in: a local listener, tokens that allow outputs
  {
    ScpiServer r;
    ScpiDevice psu;
    TestSupply supply;
    psu.setPowerSupply(&supply);
    r.addDevice(&psu);
    // outputs off in the settings, the public server off too
    const ScpiEndpoint ep = r.endpoint();
    const QString allowed = r.addToken(true);
    const QString setOnly = r.addToken(false);
    // the error queue of the client that sent it
    auto error = [&ep](quintptr client) { return QString::fromLatin1(ep.run("SYST:ERR?", client).value(0)); };
    ep.run("QTDMM:REM:TOK \"wrong\"", 21);
    check(error(21).startsWith("-224,"), "token: an unknown one is refused");
    ep.run("QTDMM:REM:TOK \"" + allowed.toUtf8() + "\";:OUTP ON", 21);
    check(supply.state(0).output && error(21).startsWith("0,"), "token: its client may switch outputs");
    ep.run("OUTP2 ON", 22);
    check(!supply.state(1).output && error(22).startsWith("-203,"), "token: another client may not");
    ep.run("QTDMM:REM:TOK \"" + setOnly.toUtf8() + "\";:OUTP2 ON", 23);
    check(!supply.state(1).output && error(23).startsWith("-203,"), "token: one without outputs may not");
    r.removeToken(allowed);
    ep.run("OUTP2 ON", 21);
    check(!supply.state(1).output && error(21).startsWith("-203,"), "token: removed, no more");
    // on in the settings: for other clients only, a token's own answer holds
    r.setOutputControl(true);
    ep.run("OUTP2 ON", 23);
    check(!supply.state(1).output && error(23).startsWith("-203,"),
          "token: one without outputs may not, even with the setting on");
    ep.run("OUTP2 ON", 24);
    check(supply.state(1).output, "token: a client without one follows the setting");
    r.setOutputControl(false);
    ep.gone(21);
    supply.allOff();

    check(r.localPort() == 0 && r.startLocal() && r.localPort() != 0 && !r.isListening(),
          "local: listening on its own, the public server stays off");
    const QString token = r.addToken(true);
    QTcpSocket c;
    c.connectToHost(QHostAddress::LocalHost, r.localPort());
    check(c.waitForConnected(2000), "local: connected");
    c.write("QTDMM:REM:TOK \"" + token.toUtf8() + "\";:OUTP ON\n");
    c.flush();
    check(waitFor([&] { return supply.state(0).output; }), "local: a script with its token switches on");
    check(r.clientCount() == 0, "local: not counted as a client of the public server");
    {
      // something else on the scripts' way in, without a token: no outputs,
      // whatever the setting, and no scripts started
      r.setOutputControl(true);
      r.setScriptControl(true);
      QTcpSocket stranger;
      stranger.connectToHost(QHostAddress::LocalHost, r.localPort());
      check(stranger.waitForConnected(2000), "local: a stranger connected");
      stranger.write("OUTP2 ON;:QTDMM:SCR:RUN \"x\";:SYST:ERR?;:SYST:ERR?\n");
      stranger.flush();
      QByteArray answer;
      waitFor([&] { answer += stranger.readAll(); return answer.count('\n') >= 1; }, 3000);
      check(!supply.state(1).output && answer.startsWith("-203,") && !answer.contains("No error"),
            "local: no token, no outputs and no script start: " + QString::fromUtf8(answer));
      // nor anything else but its errors and who this is
      stranger.write("QTDMM:RES:COL \"U[V]\";*IDN?;:SYST:ERR?\n");
      stranger.flush();
      answer.clear();
      waitFor([&] { answer += stranger.readAll(); return answer.count('\n') >= 1; }, 3000);
      check(answer.startsWith("QtDMM,") && answer.contains(";-203,"), "local: no token, only *IDN? " + QString::fromUtf8(answer));
      r.setOutputControl(false);
      r.setScriptControl(false);
    }
    {
      // a web page posts to the port: disconnected at the request line, the
      // body never runs - also when that line is longer than our buffer
      check(r.start(QHostAddress::LocalHost, 0), "http: the server listens");
      r.setOutputControl(true);
      for (const QByteArray &target : { QByteArray("/"), "/?" + QByteArray(200000, 'x') })
      {
        QTcpSocket page;
        page.connectToHost(QHostAddress::LocalHost, r.port());
        check(page.waitForConnected(2000), "http: connected");
        page.write("POST " + target + " HTTP/1.1\r\nHost: localhost\r\nContent-Type: text/plain\r\n\r\n"
                   "OUTP2 ON\nQTDMM:REM:HOLD ON\n");
        page.flush();
        check(waitFor([&] { return page.state() == QAbstractSocket::UnconnectedState; }, 3000) && !supply.state(1).output,
              QString("http: a POST of %1 bytes disconnected, nothing switched").arg(target.size()));
      }
      {
        // no more than 32 clients; the first ones stay (R25-03)
        std::vector<std::unique_ptr<QTcpSocket>> many;
        for (int i = 0; i < 40; ++i)
        {
          many.push_back(std::make_unique<QTcpSocket>());
          many.back()->connectToHost(QHostAddress::LocalHost, r.port());
          many.back()->waitForConnected(2000);
        }
        check(waitFor([&] { return many.back()->state() == QAbstractSocket::UnconnectedState; }, 3000) && r.clientCount() == 32
                && many.front()->state() == QAbstractSocket::ConnectedState,
              QString("clients: %1 kept").arg(r.clientCount()));
        // questions on and on, all answered in their order though the window gets its turn
        QTcpSocket &first = *many.front();
        const int asked = 20000;
        first.write(QByteArray("*IDN?\n").repeated(asked) + "*OPC?\n");
        QByteArray all;
        check(waitFor([&] { all += first.readAll(); return all.endsWith("\n1\n"); }, 20000) && all.count('\n') == asked + 1,
              QString("clients: %1 answers to %2 questions").arg(all.count('\n')).arg(asked + 1));
      }
      check(waitFor([&] { return r.clientCount() == 0; }, 3000), "clients: all gone");
      {
        // large answers: one message stops at the limit, a client that does
        // not read gets them once it does (R25-02)
        int dumps = 0;
        r.setScreenshotSource([&dumps](const QByteArray &) { ++dumps; return QByteArray(1 << 20, 'x'); });
        const QByteArray many = r.process(QByteArray("HCOP:SDUM:DATA?;:").repeated(100) + "SYST:ERR?");
        check(many.size() < (20 << 20) && r.process("SYST:ERR?").startsWith("-223,"), QString("answers: stopped at %1 bytes").arg(many.size()));
        dumps = 0;
        QTcpSocket slow;
        slow.setReadBufferSize(1 << 16);
        slow.connectToHost(QHostAddress::LocalHost, r.port());
        slow.waitForConnected(2000);
        slow.write(QByteArray("HCOP:SDUM:DATA?\n").repeated(60));
        slow.flush();
        waitFor([] { return false; }, 1000);
        check(dumps > 0 && dumps < 60, QString("answers: %1 of 60 made while nobody reads").arg(dumps));
        qint64 got = 0;
        slow.setReadBufferSize(0);
        check(waitFor([&] { got += slow.readAll().size(); return got >= qint64(60) << 20; }, 20000) && dumps == 60, "answers: the rest when it reads");
        r.setScreenshotSource({});
      }
      check(r.process("READ? (@1,1)").isEmpty() && r.process("SYST:ERR?").startsWith("-224,"), "channels: one twice is refused");
      {
        // sent and gone at once, with more than the window's turn takes: all
        // of it runs, the last line too, its questions do not (R25-12)
        int offs = 0, dumps = 0;
        r.setAllOff([&offs] { ++offs; QThread::msleep(2); });
        r.setScreenshotSource([&dumps](const QByteArray &) { ++dumps; QThread::msleep(2); return QByteArray("x"); });
        {
          QTcpSocket brief;
          brief.connectToHost(QHostAddress::LocalHost, r.port());
          brief.waitForConnected(2000);
          brief.write(QByteArray("QTDMM:OUTP:ALL:OFF\n").repeated(300) + QByteArray("HCOP:SDUM:DATA?\n").repeated(300)
                      + "QTDMM:OUTP:ALL:OFF\n");
          while (brief.bytesToWrite() > 0 && brief.waitForBytesWritten(1000))
            ;
          brief.disconnectFromHost();
        }
        check(waitFor([&] { return r.clientCount() == 0 && offs > 0; }, 10000) && offs == 301 && dumps < 300,
              QString("gone at once: %1 of 301 commands run, %2 questions").arg(offs).arg(dumps));
        // and a page that closes right after its POST runs nothing
        offs = 0;
        {
          QTcpSocket page;
          page.connectToHost(QHostAddress::LocalHost, r.port());
          page.waitForConnected(2000);
          page.write("POST / HTTP/1.1\r\n\r\nQTDMM:OUTP:ALL:OFF\n");
          while (page.bytesToWrite() > 0 && page.waitForBytesWritten(1000))
            ;
          page.disconnectFromHost();
        }
        waitFor([] { return false; }, 300);
        check(offs == 0 && r.clientCount() == 0, "gone at once: a POST runs nothing");
        r.setAllOff({});
        r.setScreenshotSource({});
      }
      QTcpSocket plain;
      plain.connectToHost(QHostAddress::LocalHost, r.port());
      plain.waitForConnected(2000);
      plain.write("QTDMM:RES:NAME \"GET / HTTP/1.1\";NAME?\n");
      plain.flush();
      QByteArray answer;
      waitFor([&] { answer += plain.readAll(); return answer.contains('\n'); }, 3000);
      check(plain.state() == QAbstractSocket::ConnectedState, "http: the words in a text are no request");
      r.setOutputControl(false);
    }
    r.stop();   // the public server stops: the script stays
    QCoreApplication::processEvents();
    check(c.state() == QAbstractSocket::ConnectedState && supply.state(0).output, "local: stays when the server stops");
    r.stopLocal();
    check(waitFor([&] { return !supply.state(0).output; }), "local: closed, its outputs off");
    check(r.localPort() == 0, "local: not listening");
  }

  // QTDMM:RESult: the table a script sends back
  {
    ScpiServer r;
    check(ask(r, "QTDMM:RES:COUN?").isEmpty() && ask(r, "SYST:ERR?").startsWith("-221,"), "results: refused without a table");
    ResultTable table;
    r.setResultTable(&table);
    int resets = 0, rows = 0, kept = 0;
    QObject::connect(&table, &ResultTable::reset, [&] { ++resets; });
    QObject::connect(&table, &ResultTable::rowAdded, [&] { ++rows; });
    QObject::connect(&table, &ResultTable::aboutToReset, [&] { kept += table.rowCount(); });
    check(r.process("QTDMM:RES:ROW 1,2").isEmpty() && ask(r, "SYST:ERR?").startsWith("-221,"), "results: no row without columns");
    r.process("QTDMM:RES:COL \"U[V],I [ mA ]\";:QTDMM:RES:NAME \"Diode 1\"");
    check(table.columns() == QStringList{ "U", "I" } && table.units() == QStringList{ "V", "mA" } && resets == 1,
          "results: columns with units " + table.columns().join('|') + ' ' + table.units().join('|'));
    check(ask(r, "QTDMM:RES:COL?") == "\"U[V]\",\"I[mA]\"" && ask(r, "QTDMM:RES:NAME?") == "\"Diode 1\"",
          "results: COL? NAME? " + ask(r, "QTDMM:RES:COL?"));
    r.process("QTDMM:RES:ROW 0.6,1.2e-3");
    r.process("QTDMM:RESult:ROW 0.65, 12");
    check(ask(r, "QTDMM:RES:COUN?") == "2" && rows == 2 && table.row(1) == QList<double>{ 0.65, 12 }, "results: two rows");
    r.process("QTDMM:RES:ROW 1");
    check(ask(r, "SYST:ERR?").startsWith("-109,"), "results: a row too short");
    r.process("QTDMM:RES:ROW 1,2,3");
    check(ask(r, "SYST:ERR?").startsWith("-108,"), "results: a row too long");
    r.process("QTDMM:RES:ROW 1,x");
    check(ask(r, "SYST:ERR?").startsWith("-104,") && table.rowCount() == 2, "results: not a number");
    check(table.toCsv() == "U [V],I [mA]\n0.6,0.0012\n0.65,12\n", "results: CSV " + QString::fromUtf8(table.toCsv()));
    r.process("QTDMM:RES:CLE");
    check(table.rowCount() == 0 && table.columns().size() == 2 && kept == 2, "results: CLEar keeps the columns");
    r.process("QTDMM:RES:COL \"a\",\"b\",\"c\"");
    check(table.columns() == QStringList{ "a", "b", "c" } && table.units() == QStringList{ "", "", "" },
          "results: columns as separate strings");
    r.process("QTDMM:RES:NAME \"Bode\";:QTDMM:RES:AXIS:X:LOG ON;:QTDMM:RES:AXIS:Y:LOG 1");
    check(table.logX() && table.logY() && ask(r, "QTDMM:RES:AXIS:X:LOG?") == "1" && ask(r, "SYST:ERR?").startsWith("0,"),
          "results: AXIS:X:LOG ON, AXIS:Y:LOG 1");
    r.process("QTDMM:RES:AXIS:Z:LOG ON");
    check(ask(r, "SYST:ERR?").startsWith("-113,"), "results: no Z axis");
    r.process("QTDMM:RES:AXIS:X:LOG maybe");
    check(ask(r, "SYST:ERR?").startsWith("-224,") && table.logX(), "results: AXIS:X:LOG maybe refused");
    r.process("QTDMM:RES:COL \"a\",\"b\",\"c\"");
    check(!table.logX() && !table.logY() && table.name().isEmpty() && ask(r, "QTDMM:RES:AXIS:Y:LOG?") == "0",
          "results: new columns, no name and linear axes of the last table");
    // a table that goes is kept in the open project
    QTemporaryDir project;
    ProjectFolder::set(project.path());
    QObject::connect(&table, &ResultTable::aboutToReset, &table, &ResultTable::saveToProject);   // as ServiceHost
    r.process("QTDMM:RES:NAME \"run/1\";:QTDMM:RES:ROW 1,2,3");
    r.process("QTDMM:RES:ROW 4,5,6;:QTDMM:RES:CLE;:QTDMM:RES:ROW 7,8,9;:QTDMM:RES:CLE");
    const QDir analysis(ProjectFolder::dirFor(project.path(), ProjectFolder::Analysis));
    QFile first(analysis.filePath("run_1.csv"));
    check(first.open(QIODevice::ReadOnly) && first.readAll() == "a,b,c\n1,2,3\n4,5,6\n"
            && QFileInfo::exists(analysis.filePath("run_1 2.csv")),
          "results: kept in the project " + analysis.entryList(QDir::Files).join('|'));
    check(table.saveToProject().isEmpty(), "results: an empty table is not kept");
    ProjectFolder::set(QString());
  }

  if (failed)
    qWarning() << failed << "check(s) failed";
  else
    qInfo() << "all checks passed";
  return failed ? 1 : 0;
}
