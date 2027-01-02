// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArrayList>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

/// A Rigol DP712 behind a raw SCPI socket on localhost.
/// One channel (or several alike). `delay`: ms before each answer; `silent`: hears nothing.
class FakeSupply : public QObject
{
public:
  FakeSupply()
  {
    server.listen(QHostAddress::LocalHost, 0);
    connect(&server, &QTcpServer::newConnection, this, [this]
    {
      client = server.nextPendingConnection();
      buffer.clear();
      connect(client, &QTcpSocket::readyRead, this, [this] { buffer += client->readAll(); next(); });
    });
  }
  void drop()
  {
    if (client)
      client->abort();
    client = nullptr;
  }

  QTcpServer server;
  QPointer<QTcpSocket> client;
  bool output = false;
  bool silent = false;
  int  delay = 0;
  QByteArray mute;        ///< questions it never answers ("SOUR:VOLT?,SOUR:CURR?")
  double volts = 1;
  int  settings = 0;      ///< voltages set
  QByteArrayList outputs; ///< the commands that switch
  QByteArrayList lines;   ///< all it heard

private:
  // line after line, as a device does: what comes meanwhile waits
  void next()
  {
    if (busy)
      return;
    const qsizetype end = buffer.indexOf('\n');
    if (end < 0)
      return;
    const QByteArray line = buffer.left(end).trimmed().toUpper();
    buffer.remove(0, end + 1);
    lines << line;
    // ":INST:NSEL 2;:OUTP?" of a DP832: every channel answers the same
    const QByteArray last = line.mid(line.lastIndexOf(';') + 1);
    const QByteArray answer = silent ? QByteArray() : run(last.startsWith(':') ? last.mid(1) : last);
    if (answer.isEmpty())
      return next();
    busy = true;
    QTimer::singleShot(delay, this, [this, answer]
    {
      busy = false;
      if (client)
        client->write(answer + '\n');
      next();
    });
  }
  QByteArray run(const QByteArray &line)
  {
    if (line == "OUTP ON" || line == "OUTP OFF")
    {
      output = line.endsWith("ON");
      outputs << line;
      return {};
    }
    if (line.startsWith("SOUR:VOLT "))
    {
      volts = line.mid(10).toDouble();
      ++settings;
      return {};
    }
    if (!line.endsWith('?') || mute.split(',').contains(line))
      return {};
    return line == "OUTP?" ? QByteArray(output ? "ON" : "OFF") : line == "OUTP:MODE?" ? QByteArray("CV")
           : line == "SOUR:VOLT?" ? QByteArray::number(volts, 'f', 3) : QByteArray("1.000");
  }
  QByteArray buffer;
  bool busy = false;
};
