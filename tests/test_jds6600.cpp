// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Juntek JDS6600 (DecoderJDS6600, Jds6600Generator): registers read and
// written as libsigrok has them, with a simulated generator on a serial port
// over the network that answers every setting with ":ok" and takes no line while it is busy.

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>

#include "core/functiongenerator.h"
#include "device/decoders/jds6600.h"
#include "device/metersetup.h"
#include "service/metercontroller.h"
#include "outputready.h"
#include "testutil.h"

using Shape = FunctionGenerator::Shape;
using Value = FunctionGenerator::Value;

namespace
{
class FakeJds
{
public:
  FakeJds()
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client]
      {
        while (client->canReadLine())
        {
          // the first line has the port's settings (RFC 2217) before it
          const QByteArray line = client->readLine().trimmed();
          if (const QByteArray answer = take(line.mid(line.indexOf(':'))); !answer.isEmpty())
            client->write(answer + "\r\n");
        }
      });
    });
  }
  QString port() const { return QString("RFC2217 127.0.0.1:%1").arg(m_server.serverPort()); }

  QHash<int, QByteArray> reg { { 0, "60" }, { 20, "0,0" }, { 21, "0" }, { 22, "1" }, { 23, "100000,0" }, { 24, "200000,0" }, { 25, "5000" }, { 26, "2500" },
                               { 27, "1000" }, { 28, "900" }, { 29, "500" }, { 30, "500" } };
  QByteArrayList sent;      ///< the settings
  int tooEarly = 0;         ///< lines right behind a setting
  bool deaf = false;        ///< takes no setting
  bool silentOutputs = false;

private:
  QByteArray take(const QByteArray &line)
  {
    static const QRegularExpression re("^:([rw])(\\d\\d)=([0-9,]+)\\.$");
    const QRegularExpressionMatch m = re.match(QString::fromLatin1(line));
    if (!m.hasMatch())
      return {};
    if (m_busy.isValid() && m_busy.elapsed() < 20)
    {
      ++tooEarly;
      return {};
    }
    const int n = m.captured(2).toInt();
    if (m.captured(1) == "r")
      return n == 20 && silentOutputs ? QByteArray() : ":r" + m.captured(2).toLatin1() + '=' + reg.value(n) + '.';
    sent << line;
    m_busy.start();
    if (!deaf)
      reg[n] = m.captured(3).toLatin1();
    return ":ok";
  }

  QTcpServer m_server;
  QElapsedTimer m_busy;
};

MeterSetup setup(const FakeJds &device)
{
  return MeterSetup::fromKeys({ { "DMM/model", "Juntek JDS6600 *" }, { "DMM/data-format", "JDS6600" }, { "Port settings/device", device.port() } });
}

void testAnswers()
{
  using Jds = DecoderJDS6600;
  const auto out = Jds::answer(":r20=1,0.");
  check(out && out->reg == 20 && out->values == QList<double>({ 1, 0 }), "the outputs");
  check(!Jds::answer(":ok") && !Jds::answer(":w20=1,0.") && !Jds::answer(":r20="), "no answers");
  check(Jds::hertz(*Jds::answer(":r23=123456,0.")) == 1234.56 && std::isnan(Jds::hertz(*Jds::answer(":r23=1,7."))), "centi-hertz; an unknown scale is none");
  const auto decoder = DmmDecoder::getInstance(FrameFormat::JDS6600);
  const QByteArray both = ":ok\r\n:r25=5000.\r\n";
  check(!decoder->checkFormat(both.constData(), 4) && decoder->checkFormat(both.constData(), size_t(both.size() - 1)), "\":ok\" is no frame of its own");
  const auto r = decoder->decode(both, 0);
  check(r && r->main().id == 1 && r->main().dval == 5, "the amplitude behind it");
}

void testGenerator()
{
  FakeJds device;
  MeterController ctl;
  ctl.configure(setup(device));
  FunctionGenerator *gen = ctl.functionGenerator();
  check(gen && gen->channelCount() == 2 && gen->maxFrequency(0, Shape::Sine) == 15e6, "a generator; 15 MHz until it tells its model");
  if (!gen)
    return;
  const auto now = [&](int ch) { return gen->state(ch); };
  check(ctl.dmm()->open() && waitFor([&] { return gen->maxFrequency(0, Shape::Sine) == 60e6 && !std::isnan(now(1).get(Value::Duty)) && outputReady(gen) && outputReady(gen, 1); }, 10000), "connected, a 60 MHz one");
  check(device.sent.isEmpty(), "nothing set by connecting");
  check(now(0).get(Value::Frequency) == 1000 && now(0).get(Value::Amplitude) == 5 && now(0).get(Value::Offset) == 0 && now(1).get(Value::Offset) == -1
          && now(1).shape == Shape::Square && now(1).get(Value::Duty) == 50, "its settings");
  check(gen->maxFrequency(0, Shape::Ramp) == 15e6, "15 MHz for the triangle");

  const auto set = [&](int ch, Value v, double to, const QByteArray &line)
  {
    check(gen->requestValue(ch, v, to) && waitFor([&] { return now(ch).get(v) == to; }, 2400) && device.sent.value(device.sent.size() - 1) == line,
          QString("CH%1 value %2 to %3: ").arg(ch + 1).arg(int(v)).arg(to) + device.sent.join(' '));
  };
  const auto shape = [&](Shape s, const QByteArray &line)
  {
    check(gen->requestShape(0, s) && waitFor([&] { return now(0).shape == s; }, 2400) && device.sent.last() == line, "shape " + FunctionGenerator::shapeName(s));
  };
  set(0, Value::Frequency, 1234.56, ":w23=123456,0.");
  set(1, Value::Frequency, 25e3, ":w24=2500000,0.");
  set(0, Value::Amplitude, 2.5, ":w25=2500.");
  set(0, Value::Offset, -1.25, ":w27=875.");
  set(1, Value::Offset, 2, ":w28=1200.");
  shape(Shape::Ramp, ":w21=3.");
  check(!gen->takes(0, Value::Symmetry), "no symmetry");
  shape(Shape::Square, ":w21=1.");
  shape(Shape::Pulse, ":w21=2.");
  set(0, Value::Duty, 12.5, ":w29=125.");

  // the outputs: one command for both, each keeps the other as it is
  gen->requestOutput(0, true);
  gen->requestOutput(1, true);
  check(waitFor([&] { return now(0).output && now(1).output; }, 2400) && device.reg[20] == "1,1", "both on, one right after the other");
  gen->requestOutput(0, false);
  check(waitFor([&] { return !now(0).output; }, 2400) && device.reg[20] == "0,1" && now(1).output, "CH1 off, CH2 stays on");
  // off is not undone by the next command for the other channel
  gen->requestOutput(1, false);
  gen->requestOutput(0, true);
  check(waitFor([&] { return now(0).output && !now(1).output; }, 2400) && device.reg[20] == "1,0", "CH2 off, CH1 on at once: " + device.reg[20]);

  const auto before = device.sent.size();
  gen->allOff();
  check(waitFor([&] { return device.reg[20] == "0,0" && !gen->offPending(); }, 2400), "all off, confirmed");
  check(device.sent.mid(before) == QByteArrayList({ ":w20=0,0." }), "in one line: " + device.sent.mid(before).join(' '));
  check(device.tooEarly == 0, QString("%1 lines while the device was busy").arg(device.tooEarly));

  // it keeps its value: that shows
  device.deaf = true;
  gen->requestValue(0, Value::Amplitude, 7);
  QElapsedTimer t;
  t.start();
  check(waitFor([&] { return t.elapsed() > 1500 && now(0).setState != FunctionGenerator::SetState::Pending; }, 3000) && now(0).get(Value::Amplitude) == 2.5,
        "not taken: the old amplitude");
  ctl.dmm()->close();
}

void testUnknownOutputs()
{
  // the outputs are never told: on would guess the other one
  FakeJds device;
  device.silentOutputs = true;
  device.reg[20] = "0,1";
  MeterController ctl;
  ctl.configure(setup(device));
  FunctionGenerator *gen = ctl.functionGenerator();
  check(gen && ctl.dmm()->open() && waitFor([&] { return gen->reading(0) == OutputDevice::Reading::Silent && gen->state(0).get(Value::Frequency) == 1000; }, 15000),
        "connected, the outputs not told");
  if (!gen)
    return;
  check(!gen->requestOutput(0, true), "not for a script or an alarm");
  check(gen->requestOutput(0, true, true), "a person may ask");
  check(gen->state(0).setState == FunctionGenerator::SetState::Failed && device.sent.isEmpty(), "not switched on: " + gen->state(0).error);
  gen->allOff();
  check(waitFor([&] { return device.reg[20] == "0,0"; }, 2400), "but off goes, for both");
  ctl.dmm()->close();
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  testAnswers();
  testGenerator();
  testUnknownOutputs();
  if (failed)
    return 1;
  qInfo("All tests of the JDS6600 passed.");
  return 0;
}
