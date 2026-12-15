// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// Another QtDMM as a device: MeterConnection with the QtDMMRemote decoder
// reads a ScpiServer on localhost - the catalog first, then all values with
// one READ?, units and modes from the catalog.
#include <QCoreApplication>
#include <QDateTime>
#include <QTcpServer>
#include <QTest>

#include "device/meterconnection.h"
#include "service/scpiserver.h"
#include "testutil.h"

namespace
{
ScpiServer::Reading reading(double v, const QString &unit, const QString &port)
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

struct Got
{
  double dval = 0;
  QString val, unit, special;
};
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  ScpiServer server;
  ScpiDevice meter;
  server.addDevice(&meter);
  meter.setModel("UNI-T UT61E");
  meter.setConnected(true);
  QStringList pressed;
  ScpiDevice::Sources sources;
  sources.keys = [] { return QStringList { "range", "hold", "own:zero" }; };
  sources.pressKey = [&pressed](const QString &key) { pressed << key; return key != "range"; };
  meter.setSources(sources);
  check(server.start(QHostAddress::LocalHost, 0), "the other QtDMM's server listens");
  const quint16 port = server.port();
  check(port != 0, "on a port");

  // the other meter: AC volts and a frequency, refreshed so they never go stale
  auto refresh = [&meter]
  {
    meter.setReading(0, reading(0.123456, "V", "voltage.ac"));
    meter.setReading(1, reading(50, "Hz", "frequency"));
  };
  refresh();
  QTimer keep;
  QObject::connect(&keep, &QTimer::timeout, refresh);
  keep.start(200);

  MeterConnection dmm(nullptr);
  DmmDecoder::DMMInfo info;
  info.vendor = "QtDMM";
  info.model = "Remote instance";
  info.protocol = FrameFormat::QtDMMRemote;
  dmm.setDmmInfo(info);
  dmm.setFormat(FrameFormat::QtDMMRemote);
  dmm.setDevice(QString("TCPIP 127.0.0.1:%1").arg(port));
  QMap<int, Got> got;
  QObject::connect(&dmm, &MeterConnection::value,
                   [&got](double dval, const QString &val, const QString &unit, const QString &special, const QString &, bool, bool, int id)
                   { got[id] = { dval, val, unit, special }; });
  QString refused;
  QObject::connect(&dmm, &MeterConnection::error, [&refused](const QString &text) { if (text.contains("key")) refused = text; });
  dmm.open(false);

  check(waitFor([&] { return got.size() == 2 && got[0].unit == "mV" && got[1].unit == "Hz"; }, 8000),
        QString("both values with their units: %1 values, %2 / %3").arg(got.size()).arg(got.value(0).unit, got.value(1).unit));
  check(got[0].special == "AC" && std::abs(got[0].dval - 0.123456) < 1e-9 && got[0].val == "123.456",
        QString("voltage.ac: %1 %2 %3").arg(got[0].val, got[0].unit, got[0].special));
  check(got[1].dval == 50.0, "the frequency");

  // the keys of the other QtDMM's meter: told after connecting, pressed there
  check(waitFor([&] { return dmm.keys() == QStringList({ "range", "hold", "own:zero" }); }, 8000), "its meter's keys: " + dmm.keys().join(' '));
  check(dmm.sendKey("hold") && waitFor([&] { return pressed == QStringList("hold"); }, 4000), "HOLD pressed there");
  check(refused.isEmpty(), "taken: no message");
  check(dmm.sendKey("range") && waitFor([&] { return refused.contains("not sent"); }, 4000), "RANGE not taken there: told, " + refused);
  check(dmm.ownKeys().size() == 1 && dmm.ownKeys()[0].label == "ZERO", "a key of the other meter alone: its label");
  check(dmm.sendKey("own:zero") && waitFor([&] { return pressed.contains("own:zero"); }, 4000), "and pressed there");
  check(!dmm.sendKey("peak"), "a key it has not: not sent");
  got.clear();
  check(waitFor([&] { return got.contains(1); }, 4000), "the readings go on");

  // a third value appears at the other QtDMM: the catalog brings it along
  meter.setReading(2, reading(1.5e3, "Ohm", "resistance"));
  QObject::connect(&keep, &QTimer::timeout, [&meter] { meter.setReading(2, reading(1.5e3, "Ohm", "resistance")); });
  check(waitFor([&] { return got.contains(2) && got[2].unit == "kOhm"; }, 8000),
        "a third value: " + got.value(2).val + " " + got.value(2).unit);

  // twelve values, as an OWON VDS has them: READ? and the catalog are longer lines
  for (int id = 3; id < 12; ++id)
    meter.setReading(id, reading(1.0 + id, "V", "voltage.sub" + QString::number(id)));
  QObject::connect(&keep, &QTimer::timeout, [&meter]
                   {
                     for (int id = 3; id < 12; ++id)
                       meter.setReading(id, reading(1.0 + id, "V", "voltage.sub" + QString::number(id)));
                   });
  check(waitFor([&] { return got.contains(11) && got[11].dval == 12.0 && got[11].unit == "V"; }, 8000),
        QString("twelve values in long lines: %1 values").arg(got.size()));
  dmm.close();
  return failed == 0 ? 0 : 1;
}
