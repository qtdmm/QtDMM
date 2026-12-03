// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// InstrumentDevice over a raw SCPI socket (TcpRawLink) against a small
// instrument on localhost: answers, an answer in pieces, a command, a
// question without answer and a late answer, the connection closed, an
// address nobody listens on.
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include "device/instrument/instrumentdevice.h"
#include "device/transport.h"
#include "testutil.h"

namespace
{
/// The instrument: answers *IDN? and MEAS? (in two pieces), stays silent on
/// FOO?, answers LATE? after 1.5 s; remembers what it was sent.
class FakeInstrument : public QObject
{
public:
  FakeInstrument()
  {
    server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&server, &QTcpServer::newConnection, this, [this]
    {
      client = server.nextPendingConnection();
      ++connections;
      QObject::connect(client, &QTcpSocket::readyRead, this, [this]
      {
        buffer += client->readAll();
        for (qsizetype end; (end = buffer.indexOf('\n')) >= 0; buffer.remove(0, end + 1))
        {
          const QByteArray line = buffer.left(end);
          received << line;
          if (line == "*IDN?")
            client->write("ACME,SCOPE1,42,1.0\n");
          else if (line == "MEAS?")
          {
            client->write("1.23");
            client->flush();
            QTimer::singleShot(150, client, [c = client] { c->write("4E-3\n"); });
          }
          else if (line == "LATE?")
            QTimer::singleShot(1500, client, [c = client] { c->write("late\n"); });
        }
      });
    });
  }
  QTcpServer server;
  QTcpSocket *client = nullptr;
  QByteArray buffer;
  QByteArrayList received;
  int connections = 0;
};

QByteArray answerOf(InstrumentDevice &device, const char *question, int ms = 2000)
{
  device.write(question);
  QByteArray got;
  waitFor([&] { got += device.readAll(); return got.endsWith('\n'); }, ms);
  return got;
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  FakeInstrument fake;
  const QString entry = QString("TCPIP 127.0.0.1:%1").arg(fake.server.serverPort());
  check(Transport::str2portType(entry.section(' ', 0, 0)) == Transport::PortType::Instrument, "TCPIP: an instrument");
  InstrumentDevice device(entry);
  bool gone = false;
  QObject::connect(&device, &InstrumentDevice::finished, [&gone] { gone = true; });
  check(device.open(QIODevice::ReadWrite), "opens: " + device.errorString());

  check(answerOf(device, "*IDN?\n") == "ACME,SCOPE1,42,1.0\n", "*IDN? answered");
  check(fake.connections == 1, "connected at the first message");
  check(answerOf(device, "MEAS?\n") == "1.234E-3\n", "an answer in two pieces comes whole");

  // a command: written, no answer awaited; the question after it is answered
  device.write("SYST:REM\n");
  check(answerOf(device, "*IDN?\n") == "ACME,SCOPE1,42,1.0\n", "a command, then a question");
  check(fake.received.contains("SYST:REM"), "the command arrived");

  // no answer: nothing comes, still open; the next question has its own
  device.write("FOO?\n");
  waitFor([] { return false; }, 1300);
  check(device.bytesAvailable() == 0 && device.isOpen() && !gone, "no answer: nothing read, still open");
  check(answerOf(device, "*IDN?\n") == "ACME,SCOPE1,42,1.0\n", "after a silent question: the next answer is its own");

  // a late answer must not answer the next question
  device.write("LATE?\n");
  waitFor([] { return false; }, 1700);   // the timeout, then the late answer comes
  const QByteArray next = answerOf(device, "*IDN?\n");
  check(next == "ACME,SCOPE1,42,1.0\n", "a late answer is dropped, not taken for the next: " + next);

  // the instrument closes the connection
  fake.client->disconnectFromHost();
  device.write("*IDN?\n");
  check(waitFor([&] { return gone; }, 4000), "the connection closed: finished()");
  check(!device.isOpen() && !device.errorString().isEmpty(), "closed, with the reason: " + device.errorString());

  // nobody listens there
  QTcpServer probe;
  probe.listen(QHostAddress::LocalHost, 0);
  const quint16 closedPort = probe.serverPort();
  probe.close();
  InstrumentDevice nobody(QString("TCPIP0::127.0.0.1::%1::SOCKET").arg(closedPort));
  bool nobodyGone = false;
  QObject::connect(&nobody, &InstrumentDevice::finished, [&nobodyGone] { nobodyGone = true; });
  check(nobody.open(QIODevice::ReadWrite), "opens without a connection yet");
  nobody.write("*IDN?\n");
  check(waitFor([&] { return nobodyGone; }, 5000) && nobody.errorString().contains(QString::number(closedPort)),
        "nobody there: finished(), the address in the reason: " + nobody.errorString());

  if (failed == 0)
    qInfo() << "All instrument network tests passed.";
  return failed == 0 ? 0 : 1;
}
