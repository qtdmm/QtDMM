// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SCPI function generators QtDMM knows (Rigol DG): for every model its
// channels with their limits and the questions of the first rounds; for one
// with one and one with two channels the lines that set something, each with
// its read-back, taken from a simulated generator on a socket. As in
// tests/data/scpi_generators.txt. A generator from a device description the
// same way: read, set, refused, switched off, and one that is only read.
//
// Usage: test_scpigenerator <scpi_generators.txt> [--update]

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextStream>

#include <cmath>

#include "core/functiongenerator.h"
#include "device/metersetup.h"
#include "device/scpi/scpidescription.h"
#include "service/metercontroller.h"
#include "testutil.h"

using Shape = FunctionGenerator::Shape;
using Value = FunctionGenerator::Value;

namespace
{
/// Keeps every "HEADER value" and answers "HEADER?" with it.
class FakeGenerator
{
public:
  FakeGenerator()
  {
    for (const QByteArray ch : { "1", "2" })
    {
      m_kept["OUTP" + ch] = "OFF";
      m_kept["SOUR" + ch + ":FUNC"] = "SIN";
      m_kept["SOUR" + ch + ":VOLT:UNIT"] = "VPP";
    }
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

  void keep(const QByteArray &header, const QByteArray &value) { m_kept[header] = value; }
  QByteArray kept(const QByteArray &header) const { return m_kept.value(header); }

  QStringList sent;   ///< each command with the question behind it

private:
  QByteArray take(const QByteArray &line)
  {
    if (line == "SYST:ERR?")
      return std::exchange(m_error, "0,\"No error\"");
    if (line.endsWith('?'))
    {
      if (m_set)
        sent.last() += " | " + QString::fromLatin1(line);
      m_set = false;
      return m_kept.value(line.chopped(1), "1.0");
    }
    // a switching off repeated until it is confirmed counts once
    m_set = !(line.endsWith(" OFF") && sent.join('\n').contains(QString::fromLatin1(line)));
    if (m_set)
      sent << QString::fromLatin1(line);
    const qsizetype space = line.indexOf(' ');
    if (line.startsWith("VOLT ") && line.mid(space + 1).toDouble() > 8)
    {
      m_error = "-222,\"Data out of range\"";
      return {};
    }
    m_kept[line.left(space)] = line.mid(space + 1);
    return {};
  }

  QTcpServer m_server;
  QHash<QByteArray, QByteArray> m_kept;
  QByteArray m_error = "0,\"No error\"";
  bool m_set = false;   ///< the last line was a command
};

MeterSetup setup(const QString &model, const QString &port)
{
  return MeterSetup::fromKeys({ { "DMM/model", "Rigol " + model }, { "DMM/data-format", "RigolDG" }, { "Port settings/device", port } });
}

QString describe(const QString &model)
{
  QString text;
  QTextStream out(&text);
  out << "== " << model << '\n';
  MeterController ctl;
  ctl.configure(setup(model, "none"));
  const FunctionGenerator *gen = ctl.functionGenerator();
  check(gen != nullptr, model + ": a generator");
  for (int ch = 0; gen && ch < gen->channelCount(); ++ch)
  {
    const FunctionGenerator::ChannelInfo i = gen->channel(ch);
    out << i.name << ' ' << i.fMin << " Hz ..";
    for (const Shape s : i.shapes)
      out << ' ' << FunctionGenerator::shapeName(s) << ' ' << i.fMax[size_t(s)];
    out << " arbitrary " << i.fMax[size_t(Shape::Arbitrary)] << " (" << i.arbitrary.join(',') << "), " << i.ampMin << ".." << i.ampMax << " Vpp, offset "
        << i.offsetMax << " V, digits " << i.fDigits << ' ' << i.ampDecimals << ' ' << i.offsetDecimals << ' ' << i.percentDecimals << '\n';
  }
  const std::shared_ptr<DmmDecoder> decoder = DmmDecoder::getInstance(FrameFormat::RigolDG);
  decoder->setModel("Rigol " + model);
  for (int k = 0; k < 40; ++k)
  {
    out << "ask " << QString::fromLatin1(decoder->pollRequest()).trimmed() << '\n';
    decoder->decode("1\n", 0);
  }
  return text;
}

/// Sets everything on the last channel of @p model.
QString setAll(const QString &model)
{
  FakeGenerator device;
  MeterController ctl;
  ctl.configure(setup(model, device.port()));
  FunctionGenerator *gen = ctl.functionGenerator();
  check(gen && ctl.dmm()->open(), model + ": it opens");
  if (!gen)
    return {};
  const int ch = gen->channelCount() - 1;
  const auto now = [&] { return gen->state(ch); };
  check(waitFor([&] { return now().connected && now().get(Value::Offset) == 1.0; }, 10000), model + ": connected, read");
  check(device.sent.isEmpty(), model + ": nothing set by connecting: " + device.sent.join(", "));
  const auto shape = [&](Shape s, const QString &name = QString())
  {
    check(gen->requestShape(ch, s, name) && waitFor([&] { return now().shape == s && now().setState == FunctionGenerator::SetState::Confirmed; }, 4000),
          model + ": shape " + FunctionGenerator::shapeName(s));
  };
  const auto value = [&](Value v, double to)
  {
    check(gen->requestValue(ch, v, to) && waitFor([&] { return now().get(v) == to; }, 4000), QString("%1: value %2").arg(model).arg(int(v)));
  };
  value(Value::Offset, -0.25);
  value(Value::Frequency, 1234.5678);
  value(Value::Amplitude, 2.5);
  shape(Shape::Square);
  shape(Shape::Ramp);
  value(Value::Symmetry, 12.5);
  shape(Shape::Pulse);
  value(Value::Duty, 40);
  shape(Shape::Sine);
  gen->requestOutput(ch, true);
  check(waitFor([&] { return now().output; }, 4000), model + ": on");
  gen->allOff();
  check(waitFor([&] { return !now().output && !gen->offPending(); }, 4000), model + ": off");
  ctl.dmm()->close();
  return "set " + device.sent.join("\nset ") + '\n';
}
/// VRMS set on the device: its number is no Vpp, and is not taken for one.
void testUnit()
{
  FakeGenerator device;
  device.keep("SOUR1:VOLT:UNIT", "VRMS");
  device.keep("SOUR1:VOLT", "5.0");
  MeterController ctl;
  ctl.configure(setup("DG811 *", device.port()));
  FunctionGenerator *gen = ctl.functionGenerator();
  check(gen && ctl.dmm()->open(), "VRMS: it opens");
  if (!gen)
    return;
  const auto amplitude = [&] { return gen->state(0).get(Value::Amplitude); };
  check(waitFor([&] { return gen->state(0).connected && gen->state(0).get(Value::Offset) == 1.0; }, 10000), "VRMS: connected, read");
  check(std::isnan(amplitude()) && device.sent.isEmpty(), "VRMS: no amplitude in Vpp, nothing set by connecting");
  check(gen->requestValue(0, Value::Amplitude, 2) && waitFor([&] { return amplitude() == 2; }, 4000), "VRMS: 2 Vpp set");
  check(device.kept("SOUR1:VOLT:UNIT") == "VPP" && device.sent.size() == 2 && device.sent.first().startsWith("SOUR1:VOLT:UNIT VPP"),
        "the unit before the amplitude: " + device.sent.join(", "));
  device.keep("SOUR1:VOLT:UNIT", "DBM");
  check(waitFor([&] { return std::isnan(amplitude()); }, 12000), "DBM set on the device: the amplitude is gone");
  ctl.dmm()->close();
}
/// One from a device description: no duty cycle, above 8 Vpp it refuses.
void testDescribed()
{
  const auto add = [](const QString &model, const QString &limits)
  {
    QString error;
    const auto d = ScpiDescription::fromJson(QString(R"({ "vendor": "Acme", "model": "%1", "interval": 50, "errors": true, "generator": {
        "channels": [ { "name": "Main", "fMax": { "sine": 1e6, "ramp": 1e4, "pulse": 1e5 }%2 } ], "shapes": { "ramp": "TRI" },
        "shape": "FUNC", "frequency": "FREQ", "amplitude": "VOLT", "amplitudeUnit": "VOLT:UNIT", "offset": "VOLT:OFFS",
        "symmetry": "FUNC:SYMM", "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" } } })").arg(model, limits).toUtf8(), &error);
    check(d && ScpiDescription::add(*d, &error), "the description: " + error);
  };
  add("Gen", R"(, "ampMax": 10, "offsetMax": 5)");
  add("Blind", R"(, "ampMax": 10)");
  const auto keys = [](const QString &model, const QString &port)
  { return MeterSetup::fromKeys({ { "DMM/model", "Acme " + model }, { "DMM/data-format", "ScpiCustom" }, { "Port settings/device", port } }); };

  FakeGenerator device;
  device.keep("FUNC", "SIN");
  device.keep("OUTP", "0");
  device.keep("VOLT:UNIT", "VPP");
  device.keep("FREQ", "+1.5E+03");
  MeterController ctl;
  ctl.configure(keys("Gen", device.port()));
  FunctionGenerator *gen = ctl.functionGenerator();
  check(gen && gen->channelCount() == 1 && gen->channel(0).name == "Main" && gen->channel(0).shapes == QList<Shape>({ Shape::Sine, Shape::Ramp, Shape::Pulse }),
        "a generator with the file's channel and shapes");
  if (!gen)
    return;
  const auto now = [&] { return gen->state(0); };
  check(ctl.dmm()->open() && waitFor([&] { return now().connected && now().get(Value::Frequency) == 1500 && now().get(Value::Offset) == 1; }, 8000),
        "connected, its settings read");
  check(device.sent.isEmpty(), "nothing set by connecting: " + device.sent.join(", "));
  check(gen->requestShape(0, Shape::Ramp) && waitFor([&] { return now().shape == Shape::Ramp; }, 3000) && device.kept("FUNC") == "TRI", "its own name for the ramp");
  check(gen->maximum(0, Value::Frequency) == 1e4 && gen->takes(0, Value::Symmetry), "the ramp's limit, its symmetry");
  check(gen->requestShape(0, Shape::Pulse) && waitFor([&] { return now().shape == Shape::Pulse; }, 3000), "a pulse");
  check(!gen->takes(0, Value::Duty) && !gen->requestValue(0, Value::Duty, 30), "without a command for the duty cycle none is offered");
  check(!gen->requestShape(0, Shape::Square), "no square in the file: not sent");
  check(gen->requestValue(0, Value::Offset, 0) && waitFor([&] { return now().get(Value::Offset) == 0; }, 3000), "the offset");
  check(gen->requestValue(0, Value::Amplitude, 9) && waitFor([&] { return now().setState == FunctionGenerator::SetState::Failed; }, 4000)
          && now().error.contains("out of range"), "9 Vpp refused: " + now().error);
  gen->requestOutput(0, true);
  check(waitFor([&] { return now().output; }, 3000), "on");
  gen->allOff();
  check(waitFor([&] { return device.kept("OUTP") == "OFF" && !gen->offPending(); }, 3000), "all off, confirmed");
  ctl.dmm()->close();

  MeterController blind;
  blind.configure(keys("Blind", device.port()));
  check(!blind.functionGenerator(), "without offsetMax: no generator to set");
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  const QStringList args = app.arguments();
  if (args.size() < 2)
    return 2;
  QString now;
  for (const char *model : { "DG811 *", "DG812 *", "DG821 *", "DG822 *", "DG831 *", "DG832 *", "DG952 *", "DG972 *", "DG992 *", "DG1022Z *",
                             "DG1032Z *", "DG1062Z *" })
  {
    now += describe(model);
    if (qstrcmp(model, "DG811 *") == 0 || qstrcmp(model, "DG1022Z *") == 0)
      now += setAll(model);
  }
  testUnit();
  testDescribed();
  if (failed)
    return 1;

  QFile file(args.at(1));
  if (args.contains(QLatin1String("--update")))
    return file.open(QIODevice::WriteOnly) && file.write(now.toUtf8()) > 0 ? 0 : 2;
  if (!file.open(QIODevice::ReadOnly))
  {
    qWarning("cannot read %s", qPrintable(file.fileName()));
    return 2;
  }
  const QStringList want = QString::fromUtf8(file.readAll()).split('\n');
  const QStringList have = now.split('\n');
  QString model;
  for (int k = 0; k < qMax(want.size(), have.size()); ++k)
  {
    if (want.value(k).startsWith(QLatin1String("== ")))
      model = want.value(k).mid(3);
    if (want.value(k) == have.value(k))
      continue;
    qWarning("FAILED: %s, line %d: \"%s\" instead of \"%s\"", qPrintable(model), k + 1, qPrintable(have.value(k)), qPrintable(want.value(k)));
    return 1;
  }
  qInfo("All SCPI generators as before.");
  return 0;
}
