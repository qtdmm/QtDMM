// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Rigol DG: the amplitude goes out in Vpp whatever unit is chosen on the
// generator, taken from a simulated one on a socket.

#include <QCoreApplication>
#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>

#include <cmath>

#include "core/functiongenerator.h"
#include "device/metersetup.h"
#include "service/metercontroller.h"
#include "testutil.h"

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
    m_kept[line.left(space)] = line.mid(space + 1);
    return {};
  }

  QTcpServer m_server;
  QHash<QByteArray, QByteArray> m_kept;
  bool m_set = false;   ///< the last line was a command
};

MeterSetup setup(const QString &model, const QString &port)
{
  return MeterSetup::fromKeys({ { "DMM/model", "Rigol " + model }, { "DMM/data-format", "RigolDG" }, { "Port settings/device", port } });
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
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  testUnit();
  return failed ? 1 : 0;
}
