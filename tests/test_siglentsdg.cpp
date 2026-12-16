// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Siglent SDG function generators (DecoderSiglentSDG, SiglentSdgGenerator):
// answers as the programming guide has them, the data sheets' limits, and a
// simulated generator on a socket: read, set, limited, switched off.

#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>

#include "core/functiongenerator.h"
#include "device/decoders/siglent_sdg.h"
#include "device/metersetup.h"
#include "service/metercontroller.h"
#include "testutil.h"

using Shape = FunctionGenerator::Shape;
using Value = FunctionGenerator::Value;

namespace
{
/// Two channels; above 10 MHz it takes no more than 10 Vpp, as an SDG1062X.
class FakeSdg
{
public:
  FakeSdg()
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client]
      {
        while (client->canReadLine())
          if (const QByteArray answer = take(client->readLine().trimmed()); !answer.isEmpty())
            client->write(answer + '\n');
      });
    });
  }
  QString port() const { return QString("TCPIP 127.0.0.1:%1").arg(m_server.serverPort()); }

  struct Channel
  {
    QByteArray shape = "SINE", load = "HZ";
    double frequency = 1000, amplitude = 4, offset = 0, duty = 50, symmetry = 50;
    bool   on = false;
  };
  Channel ch[2];
  QByteArrayList sent;

private:
  QByteArray take(const QByteArray &line)
  {
    const int n = line.mid(1, 1).toInt();
    if (n < 1 || n > 2 || line.mid(2, 1) != ":")
      return {};
    Channel &c = ch[n - 1];
    const QByteArray rest = line.mid(3);
    const QByteArray head = line.left(3);
    if (rest == "OUTP?")
      return head + "OUTP " + (c.on ? "ON" : "OFF") + ",LOAD," + c.load + ",PLRT,NOR";
    if (rest == "BSWV?" || rest == "BASIC_WAVE?")
    {
      QByteArray a = head + "BSWV WVTP," + c.shape;
      if (c.shape != "DC")
        a += ",FRQ," + QByteArray::number(c.frequency, 'g', 12) + "HZ,PERI,0.001S,AMP," + QByteArray::number(c.amplitude) + "V,AMPVRMS,1.4Vrms";
      a += ",OFST," + QByteArray::number(c.offset) + 'V';
      if (c.shape == "PULSE")
        a += ",DUTY," + QByteArray::number(c.duty);
      if (c.shape == "RAMP")
        a += ",SYM," + QByteArray::number(c.symmetry);
      return a;
    }
    sent << line;
    if (rest.startsWith("OUTP "))
      c.on = rest == "OUTP ON";
    const QByteArray key = rest.mid(5).split(',').value(0), value = rest.split(',').value(1);
    if (key == "WVTP")
      c.shape = value;
    else if (key == "FRQ")
      c.frequency = value.toDouble();
    else if (key == "AMP")
      c.amplitude = value.toDouble();
    else if (key == "OFST")
      c.offset = value.toDouble();
    else if (key == "DUTY")
      c.duty = value.toDouble();
    else if (key == "SYM")
      c.symmetry = value.toDouble();
    if (c.frequency > 10e6)
      c.amplitude = qMin(c.amplitude, 10.0);
    return {};
  }

  QTcpServer m_server;
};

void testAnswers()
{
  using Sdg = DecoderSiglentSDG;
  const auto w = Sdg::wave("C2:BSWV WVTP,RAMP,FRQ,1.5E+03HZ,PERI,0.01S,AMP,2V,AMPVRMS,1.15473Vrms,OFST,-0.5V,PHSE,0,SYM,30");
  check(w && w->channel == 2 && w->type == "RAMP" && w->frequency == 1500 && w->amplitude == 2 && w->offset == -0.5 && w->symmetry == 30 && std::isnan(w->duty),
        "a ramp's settings");
  const auto grouped = Sdg::wave("C1:BSWV WVTP,SINE,FRQ,1,000HZ,AMP,2V");
  check(grouped && std::isnan(grouped->frequency), "1,000HZ is not taken for 1 Hz");
  check(!Sdg::wave("C1:OUTP ON,LOAD,HZ,PLRT,NOR") && !Sdg::wave("1.000"), "no wave");
  const auto o = Sdg::output("C1:OUTP ON,LOAD,HZ,PLRT,NOR");
  check(o && o->channel == 1 && o->on && std::isinf(o->load), "on, high-Z");
  const auto off = Sdg::output("C2:OUTP OFF,LOAD,50,PLRT,NOR");
  check(off && off->channel == 2 && !off->on && off->load == 50, "off, 50 Ohm");

  // the data sheets
  check(Sdg::channelInfo("SDG1032X *").fMax[0] == 30e6 && Sdg::channelInfo("SDG1032X Plus *").fMax[size_t(Shape::Ramp)] == 2e6
          && Sdg::channelInfo("Siglent SDG6052X *").fMax[size_t(Shape::Pulse)] == 150e6, "the models' frequencies");
  check(Sdg::maxAmplitude("SDG1062X *", Shape::Sine, 10e6) == 20 && Sdg::maxAmplitude("SDG1062X *", Shape::Sine, 11e6) == 10
          && Sdg::maxAmplitude("SDG1062X Plus *", Shape::Sine, 20e6) == 20 && Sdg::maxAmplitude("SDG6052X *", Shape::Sine, 400e6) == 1.28
          && Sdg::maxAmplitude("SDG6022X *", Shape::Sine, std::nan("")) == 1.28, "the amplitude by the frequency");

  // noise and DC: no number, but an answer
  const auto decoder = DmmDecoder::getInstance(FrameFormat::SiglentSDG);
  const auto dc = decoder->decode("C2:BSWV WVTP,DC,OFST,1V\n", 0);
  check(dc && dc->channels.size() == 2 && dc->main().id == 2 && dc->main().noValue && dc->channels[1].noValue, "a DC has neither frequency nor amplitude");
  const auto sine = decoder->decode("C2:BSWV WVTP,SINE,FRQ,2000000HZ,AMP,0.5V,OFST,0V\n", 0);
  check(sine && sine->main().val == "2" && sine->main().unit == "MHz" && sine->channels[1].id == 3 && sine->channels[1].dval == 0.5
          && sine->channels[1].special == "Vpp", "CH2: 2 MHz, 0.5 Vpp");
}

void testGenerator()
{
  FakeSdg device;
  device.ch[1].load = "50";
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Siglent SDG1062X *" }, { "DMM/data-format", "SiglentSDG" }, { "Port settings/device", device.port() } }));
  FunctionGenerator *gen = ctl.functionGenerator();
  check(gen && gen->channelCount() == 2 && gen->channel(0).ampMax <= 10, "a generator with two channels; careful until the load is known");
  if (!gen)
    return;
  const auto now = [&](int ch) { return gen->state(ch); };
  check(ctl.dmm()->open() && waitFor([&] { return now(0).connected && now(0).get(Value::Amplitude) == 4 && now(1).get(Value::Frequency) == 1000; }, 8000),
        "connected, both channels read");
  check(device.sent.isEmpty(), "nothing set by connecting: " + device.sent.join(" | "));
  check(gen->maximum(0, Value::Amplitude) == 20 && gen->maximum(1, Value::Amplitude) == 10 && gen->maximum(1, Value::Offset) == 3,
        "20 Vpp into high-Z, 10 Vpp and 5 V with the peaks into 50 Ohm");

  const auto set = [&](int ch, Value v, double to)
  {
    check(gen->requestValue(ch, v, to) && waitFor([&] { return now(ch).get(v) == to; }, 4000), QString("CH%1: value %2 to %3").arg(ch + 1).arg(int(v)).arg(to));
  };
  const auto shape = [&](Shape s)
  { check(gen->requestShape(0, s) && waitFor([&] { return now(0).shape == s; }, 4000), "shape " + FunctionGenerator::shapeName(s)); };
  set(0, Value::Amplitude, 18);
  set(0, Value::Offset, -0.5);
  shape(Shape::Ramp);
  set(0, Value::Symmetry, 12.5);
  shape(Shape::Pulse);
  set(0, Value::Duty, 30);
  shape(Shape::Square);
  // the old value of the plan's answer is not shown in between
  bool back = false;
  const auto watch = QObject::connect(gen, &FunctionGenerator::stateChanged, gen, [&](int ch)
  { back |= ch == 0 && now(0).setState != FunctionGenerator::SetState::Pending && now(0).get(Value::Frequency) != 20e6; });
  set(0, Value::Frequency, 20e6);
  QObject::disconnect(watch);
  check(!back, "the old frequency does not come back while the new one is on its way");
  check(now(0).get(Value::Amplitude) == 10 && gen->maximum(0, Value::Amplitude) == 10, "above 10 MHz the generator limits the amplitude, and it shows");
  check(device.sent.contains("C1:BSWV FRQ,20000000.000000") && device.sent.contains("C1:BSWV WVTP,SQUARE"), "as sent: " + device.sent.join(" | "));
  check(device.ch[1].frequency == 1000 && device.ch[1].shape == "SINE", "CH2 as it was");

  gen->requestOutput(1, true);
  check(waitFor([&] { return now(1).output && device.ch[1].on; }, 4000) && !device.ch[0].on, "CH2 on");
  device.ch[0].shape = "NOISE";
  check(waitFor([&] { return now(0).shape == Shape::Arbitrary && now(0).arbitrary == "NOISE"; }, 4000), "a shape chosen on the device");
  gen->allOff();
  check(waitFor([&] { return !device.ch[1].on && !gen->offPending(); }, 4000), "all off, confirmed");
  ctl.dmm()->close();
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  testAnswers();
  testGenerator();
  if (failed)
    return 1;
  qInfo("All tests of the Siglent SDG passed.");
  return 0;
}
