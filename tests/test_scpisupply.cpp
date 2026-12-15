// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SCPI supplies QtDMM knows (DecoderScpiPsu): for every model its
// channels with their ratings, the questions of the first rounds and the
// lines that set something, as in tests/data/scpi_supplies.txt. A supply
// from a device description, simulated on a socket: measured, set, read
// back, refused, switched off, and one that is only measured.
//
// Usage: test_scpisupply <scpi_supplies.txt> [--update]

#include <QCoreApplication>
#include <QFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextStream>

#include <cmath>

#include "core/powersupply.h"
#include "device/decoders/scpi_psu.h"
#include "device/metersetup.h"
#include "device/scpi/scpidescription.h"
#include "service/metercontroller.h"
#include "testutil.h"

static QString line(const QByteArray &sent)
{
  return QString::fromLatin1(sent).trimmed().replace('\n', QLatin1String(" | "));
}

static QString describe(const DecoderScpiPsu::Profile &p)
{
  QString text;
  QTextStream out(&text);
  const QString model = QStringLiteral("%1 %2 *").arg(QLatin1String(p.vendor), QLatin1String(p.model));
  const ScpiSupply cmd = DecoderScpiPsu::supplyOf(model);
  out << "== " << model << '\n';
  for (const ScpiSupply::Channel &ch : cmd.channels)
    out << ch.name << ' ' << ch.uMin << ".." << ch.uMax << " V, " << ch.iMax << " A\n";

  // what is asked, every question answered
  const std::shared_ptr<DmmDecoder> decoder = DmmDecoder::getInstance(FrameFormat::ScpiPsu);
  decoder->setModel(model);
  for (int k = 0; k < 60; ++k)
  {
    const QByteArray sent = decoder->pollRequest();
    out << "ask " << line(sent) << '\n';
    decoder->decode(sent.contains("SYST:ERR?") ? "0,\"No error\"\n" : "1\n", 0);
  }

  // what is set, on the last channel
  auto set = [&](const char *what, const QByteArray &command)
  {
    out << what << ' ' << (command.isEmpty() ? QStringLiteral("-") : line(cmd.onChannel(cmd.channelCount(), command))) << '\n';
  };
  set("voltage", cmd.voltage);
  set("current", cmd.current);
  set("ovp", cmd.ovp);
  set("ocp", cmd.ocp);
  set("on", cmd.outputOn);
  set("off", cmd.outputOff);
  set("output", cmd.outputQuery);
  set("mode", cmd.mode);
  return text;
}

namespace
{
/// Two channels chosen with INST:NSEL; above 20 V it refuses.
class FakeInstrument
{
public:
  FakeInstrument()
  {
    m_server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this]
    {
      QTcpSocket *client = m_server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [this, client]
      {
        while (client->canReadLine())
          for (const QByteArray &part : client->readLine().trimmed().split(';'))
            if (const QByteArray answer = take(part.startsWith(':') ? part.mid(1) : part); !answer.isEmpty())
              client->write(answer + '\n');
      });
    });
  }
  QString port() const { return QString("TCPIP 127.0.0.1:%1").arg(m_server.serverPort()); }

  double volt[2] = { 1, 2 };
  double amps[2] = { 0.5, 0.5 };
  bool on[2] = { false, false };
  QByteArrayList commands;   ///< all but questions and the channel's choice

private:
  QByteArray take(const QByteArray &c)
  {
    if (c.startsWith("INST:NSEL "))
    {
      m_ch = c.mid(10).toInt() - 1;
      return {};
    }
    if (c == "MEAS:VOLT?")
      return QByteArray::number(on[m_ch] ? volt[m_ch] : 0.0);
    if (c == "MEAS:CURR?")
      return on[m_ch] ? "0.1" : "0";
    if (c == "VOLT?")
      return QByteArray::number(volt[m_ch]);
    if (c == "CURR?")
      return QByteArray::number(amps[m_ch]);
    if (c == "OUTP?")
      return on[m_ch] ? "1" : "0";
    if (c == "SYST:ERR?")
      return std::exchange(m_error, "0,\"No error\"");
    commands << QByteArray::number(m_ch + 1) + ' ' + c;
    if (c.startsWith("VOLT "))
    {
      if (c.mid(5).toDouble() > 20)
        m_error = "-222,\"Data out of range\"";
      else
        volt[m_ch] = c.mid(5).toDouble();
    }
    else if (c.startsWith("CURR "))
      amps[m_ch] = c.mid(5).toDouble();
    else if (c.startsWith("OUTP "))
      on[m_ch] = c == "OUTP ON";
    return {};
  }

  QTcpServer m_server;
  int m_ch = 0;
  QByteArray m_error = "0,\"No error\"";
};

void addDescription(const QString &model, const QString &limits, int interval = 50)
{
  QString error;
  const auto d = ScpiDescription::fromJson(QString(R"({ "vendor": "Acme", "model": "%1", "interval": %3, "errors": true, "supply": {
      "select": "INST:NSEL {ch}", "channels": [ { %2 }, { "name": "Aux", %2 } ],
      "measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?" }, "voltage": "VOLT", "current": "CURR",
      "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" } } })").arg(model, limits).arg(interval).toUtf8(), &error);
  check(d && ScpiDescription::add(*d, &error), "the description: " + error);
}

void testDescribed()
{
  using Value = PowerSupply::Value;
  addDescription("Duo", R"("uMax": 30, "iMax": 3)");
  addDescription("Blind", R"("uMax": 30)");

  FakeInstrument device;
  MeterController ctl;
  ctl.configure(MeterSetup::fromKeys({ { "DMM/model", "Acme Duo" }, { "DMM/data-format", "ScpiCustom" }, { "Port settings/device", device.port() } }));
  PowerSupply *psu = ctl.powerSupply();
  check(psu && psu->channelCount() == 2 && psu->channel(1).name == "Aux" && psu->channel(0).uMax == 30 && psu->confirmOutputOn(),
        "a supply with the file's channels, asking before an output goes on");
  if (!psu)
    return;
  check(!(psu->channel(0).caps & (PowerSupply::Protection | PowerSupply::Regulation)), "no OVP, no CV/CC: not offered");
  check(ctl.dmm()->open(), "it opens");
  check(waitFor([&] { return psu->state(1).connected && psu->state(1).at(Value::Voltage).value == 2 && !std::isnan(psu->state(1).u); }, 8000),
        "connected, the setpoint of Aux read");
  check(device.commands.isEmpty(), "nothing set by connecting: " + QString(device.commands.join('|')));

  check(psu->requestValue(1, Value::Voltage, 12) && waitFor([&] { return psu->state(1).at(Value::Voltage).value == 12; }, 3000)
          && device.volt[1] == 12 && device.volt[0] == 1,
        "12 V on Aux, read back; CH1 as it was");
  check(psu->requestValue(0, Value::Current, 99) && waitFor([&] { return psu->state(0).at(Value::Current).value == 3; }, 3000), "not above iMax");
  psu->requestOutput(1, true);
  check(waitFor([&] { return psu->state(1).output && psu->state(1).u == 12; }, 3000) && !device.on[0], "Aux on, 12 V measured");
  psu->requestValue(1, Value::Voltage, 25);
  check(waitFor([&] { return psu->state(1).at(Value::Voltage).state == PowerSupply::SetState::Failed; }, 4000)
          && psu->state(1).at(Value::Voltage).error.contains("out of range") && device.volt[1] == 12,
        "25 V refused: " + psu->state(1).at(Value::Voltage).error);
  psu->allOff();
  check(waitFor([&] { return !device.on[1] && !psu->state(1).output; }, 1500), "all off");

  ctl.dmm()->close();

  // the slowest one allowed: the repeated "off" leaves room for its read-back
  addDescription("Slow", R"("uMax": 30, "iMax": 3)", 300);
  device.on[0] = device.on[1] = true;
  MeterController slow;
  slow.configure(MeterSetup::fromKeys({ { "DMM/model", "Acme Slow" }, { "DMM/data-format", "ScpiCustom" }, { "Port settings/device", device.port() } }));
  PowerSupply *late = slow.powerSupply();
  check(late && slow.dmm()->open() && waitFor([&] { return late->state(0).output && late->state(1).output; }, 10000), "300 ms: both on");
  if (late)
    late->allOff();
  check(late && waitFor([&] { return !device.on[0] && !device.on[1]; }, 1000), "both off at once");
  check(late && waitFor([&] { return !late->offPending(); }, 4000), "and confirmed");
  slow.dmm()->close();

  // no limit for the current: the values, no way to set
  MeterController blind;
  device.commands.clear();
  blind.configure(MeterSetup::fromKeys({ { "DMM/model", "Acme Blind" }, { "DMM/data-format", "ScpiCustom" }, { "Port settings/device", device.port() } }));
  check(blind.powerSupply() == nullptr, "without iMax: no supply to set");
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  const QStringList args = app.arguments();
  if (args.size() < 2)
    return 2;
  QString now;
  for (const DecoderScpiPsu::Profile &p : DecoderScpiPsu::profiles())
    now += describe(p);

  // the question of a read-back names its channel
  {
    const ScpiSupply hmp = DecoderScpiPsu::supplyOf("HMP4040");
    const ScpiSupply one = DecoderScpiPsu::supplyOf("DP711");
    const bool many = hmp.channelAsked(" :inst:nsel 3;:VOLT?\n", "VOLT?") == 3 && hmp.channelAsked(":INST:NSEL 3;:CURR?", "VOLT?") == 0;
    const bool single = one.channelAsked(":SOUR:VOLT?", "SOUR:VOLT?") == 1;
    if (!many || !single)
    {
      qWarning("FAILED: the channel of a question");
      return 1;
    }
  }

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
  testDescribed();
  if (failed)
    return 1;
  qInfo("All %d SCPI supplies as before.", int(DecoderScpiPsu::profiles().size()));
  return 0;
}
