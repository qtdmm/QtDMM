// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// InstrumentDevice over a raw SCPI socket (TcpRawLink) against a small
// instrument on localhost: answers, an answer in pieces, a command, a
// question without answer and a late answer, the connection closed, an
// address nobody listens on.
#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <atomic>
#ifdef Q_OS_LINUX
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "device/instrument/instrumentdevice.h"
#include "device/instrument/tcprawlink.h"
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

#ifdef Q_OS_LINUX
/// Linux only: the FreeBSD kernel handles a full queue differently (no retry within 3 s).
/// A listener on 127.0.0.1 whose accept queue is full (backlog 0 plus open
/// clients): a further SYN is dropped, the kernel sends it again after ~1 s.
quint16 fullListener(QList<int> &fds)
{
  const int l = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  ::bind(l, reinterpret_cast<sockaddr *>(&a), sizeof a);
  ::listen(l, 0);
  socklen_t len = sizeof a;
  ::getsockname(l, reinterpret_cast<sockaddr *>(&a), &len);
  fds << l;
  for (int i = 0; i < 4; ++i)
  {
    const int c = ::socket(AF_INET, SOCK_STREAM, 0);
    ::fcntl(c, F_SETFL, O_NONBLOCK);
    ::connect(c, reinterpret_cast<sockaddr *>(&a), sizeof a);
    fds << c;
  }
  waitFor([] { return false; }, 200);
  return ntohs(a.sin_port);
}
#endif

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

  // a command behind silent questions: the wait ends, the queued question
  // is dropped, the command goes first (an urgent Off, R26-18)
  {
    const qsizetype before = fake.received.size();
    device.write("FOO?\n");
    waitFor([&] { return fake.received.size() > before; }, 1000);
    device.write("FOO?\n");
    QElapsedTimer t;
    t.start();
    device.write("OUTP OFF\n");
    check(waitFor([&] { return fake.received.contains("OUTP OFF"); }, 2000) && t.elapsed() < 600,
          QString("a command behind silent questions: written at once, after %1 ms").arg(t.elapsed()));
    check(fake.received.mid(before).count("FOO?") == 1, "... the queued question dropped");
    waitFor([] { return false; }, 1200);
    check(answerOf(device, "*IDN?\n") == "ACME,SCOPE1,42,1.0\n", "... then answers are their own again");
  }

  // the instrument closes the connection
  fake.client->disconnectFromHost();
  device.write("*IDN?\n");
  check(waitFor([&] { return gone; }, 4000), "the connection closed: finished()");
  check(!device.isOpen() && !device.errorString().isEmpty(), "closed, with the reason: " + device.errorString());

  // closed by the instrument between two questions: known at once
  {
    InstrumentDevice idle(entry);
    bool idleGone = false;
    QObject::connect(&idle, &InstrumentDevice::finished, [&idleGone] { idleGone = true; });
    check(idle.open(QIODevice::ReadWrite) && answerOf(idle, "*IDN?\n").startsWith("ACME"), "a second connection");
    fake.client->disconnectFromHost();
    check(waitFor([&] { return idleGone; }, 1000) && !idle.isOpen() && !idle.errorString().isEmpty(),
          "closed while nothing was asked: finished() at once, " + idle.errorString());
  }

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

#ifdef Q_OS_LINUX
  // a slow handshake (the SYN sent again after ~1 s) still connects (R23-07)
  {
    QList<int> fds;
    const quint16 port = fullListener(fds);
    QList<int> accepted;
    QTimer drain;
    QObject::connect(&drain, &QTimer::timeout, [&fds, &accepted]
    {
      for (int i = 1; i < fds.size(); ++i)
        if (fds[i] >= 0)
        {
          ::close(fds[i]);
          fds[i] = -1;
        }
      ::fcntl(fds[0], F_SETFL, O_NONBLOCK);
      for (int c; (c = ::accept(fds[0], nullptr, nullptr)) >= 0;)
        accepted << c;
    });
    QTimer::singleShot(300, &drain, [&drain] { drain.start(50); });
    std::atomic<bool> stop{false};
    TcpRawLink link("127.0.0.1", port, 1000);
    bool ok = false;
    QThread *thread = QThread::create([&] { ok = link.write("*IDN?", stop); });
    thread->start();
    waitFor([thread] { return thread->isFinished(); }, 5000);
    thread->wait();
    delete thread;
    check(ok, "a connection that needs ~1 s is made: " + link.error());
    drain.stop();
    for (int fd : fds + accepted)
      if (fd >= 0)
        ::close(fd);
  }
  // polled: a slow instrument, its question given up: that answer is not the
  // next question's (R36-13)
  {
    QTcpServer server;
    server.listen(QHostAddress::LocalHost, 0);
    QByteArrayList heard;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]
    {
      QTcpSocket *s = server.nextPendingConnection();
      QObject::connect(s, &QTcpSocket::readyRead, s, [s, &heard]
      {
        while (s->canReadLine())
        {
          const QByteArray line = s->readLine().trimmed();
          heard << line;
          if (line.endsWith('?'))
            QTimer::singleShot(400, s, [s, line] { s->write("answer to " + line + '\n'); });
        }
      });
    });
    InstrumentDevice device(QString("TCPIP 127.0.0.1:%1").arg(server.serverPort()));
    device.setPolled(true);
    device.open(QIODevice::ReadWrite);
    device.write("A?\n");
    check(waitFor([&] { return heard.size() == 1; }), "polled: the first question goes");
    device.write("B?\n");
    device.write("C?\n");
    check(waitFor([&] { return device.bytesAvailable() > 0; }, 3000) && device.readAll() == "answer to C?\n" && heard == QByteArrayList({ "A?", "C?" }),
          "polled: only the last one's answer, one given up before it went is not asked: " + heard.join(' '));
    heard.clear();
    device.write("D?\n");
    waitFor([] { return false; }, 200);
    device.write("D?\n");
    check(waitFor([&] { return device.bytesAvailable() > 0; }, 3000) && device.readAll() == "answer to D?\n", "polled: asked again");
    waitFor([] { return false; }, 600);
    check(device.bytesAvailable() == 0 && heard == QByteArrayList { "D?" }, "polled: one answer, asked once: " + heard.join(' '));
    device.write("D?\n");
    check(waitFor([&] { return device.bytesAvailable() > 0; }, 3000) && device.readAll() == "answer to D?\n", "polled: the same later is a new one");
    heard.clear();
    device.write("E?\n");
    waitFor([] { return false; }, 100);
    device.write("SET 1\nE?\n");
    check(waitFor([&] { return device.bytesAvailable() > 0; }, 3000) && device.readAll() == "answer to E?\n" && heard.contains("SET 1"),
          "polled: a command goes, and its read-back is answered: " + heard.join(' '));
  }
  // a command in the middle of a question, of an instrument that answers one
  // line after the other and takes its time: the answer of the question cut
  // short is not the next one's, also when a second command follows (R36-14)
  {
    QTcpServer server;
    server.listen(QHostAddress::LocalHost, 0);
    QByteArrayList waiting, heard;
    QPointer<QTcpSocket> client;
    QTimer work;
    work.setSingleShot(true);
    auto next = [&]
    {
      while (!work.isActive() && !waiting.isEmpty())
      {
        heard << waiting.first();
        if (waiting.first().endsWith('?'))
          work.start(600);
        else
          waiting.removeFirst();
      }
    };
    QObject::connect(&work, &QTimer::timeout, &server, [&]
    {
      if (client)
        client->write("answer to " + waiting.takeFirst() + '\n');
      next();
    });
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]
    {
      client = server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, client, [&]
      {
        while (client->canReadLine())
          waiting << client->readLine().trimmed();
        next();
      });
    });
    InstrumentDevice device(QString("TCPIP 127.0.0.1:%1").arg(server.serverPort()));
    device.setPolled(true);
    device.open(QIODevice::ReadWrite);
    for (int commands : { 1, 2 })
    {
      const QString what = QString("%1 command(s) in a question: ").arg(commands);
      heard.clear();
      device.write("A?\n");
      check(waitFor([&] { return heard.contains("A?"); }), what + "asked");
      QElapsedTimer t;
      t.start();
      device.write("SET 1\nB?\n");
      if (commands == 2)
      {
        // A?'s answer is there, B?'s not yet
        waitFor([] { return false; }, 800);
        t.start();
        device.write("OFF\nB?\n");
      }
      check(waitFor([&] { return heard.contains(commands == 2 ? "OFF" : "SET 1"); }) && t.elapsed() < 900, what + QString("goes after %1 ms").arg(t.elapsed()));
      check(waitFor([&] { return device.bytesAvailable() > 0; }, 4000) && device.readAll() == "answer to B?\n", what + "its read-back");
      for (const QByteArray q : { "C?", "D?", "E?" })
      {
        device.write(q + '\n');
        QByteArray got;
        check(waitFor([&] { got += device.readAll(); return got.endsWith('\n'); }, 3000) && got == "answer to " + q + '\n', what + q + " gets " + got);
      }
    }
  }
  // an instrument that never ends its answer: given up, no endless memory (R25-08)
  {
    QTcpServer endless;
    endless.listen(QHostAddress::LocalHost, 0);
    QTimer pour;
    QObject::connect(&endless, &QTcpServer::newConnection, &endless, [&]
    {
      QTcpSocket *s = endless.nextPendingConnection();
      QObject::connect(&pour, &QTimer::timeout, s, [s] { s->write(QByteArray(200000, 'x')); });
      pour.start(10);
    });
    std::atomic<bool> stop{false};
    TcpRawLink link("127.0.0.1", endless.serverPort(), 1000);
    bool gone = false;
    QByteArray answer;
    QThread *thread = QThread::create([&] { if (link.write("*IDN?", stop)) answer = link.read(&gone, stop); });
    thread->start();
    check(waitFor([thread] { return thread->isFinished(); }, 5000) && gone && answer.isEmpty(),
          "an answer without an end: the connection given up: " + link.error());
    stop = true;
    thread->wait();
    delete thread;
  }
  // close() while connecting does not wait for the connection (R23-02)
  {
    QList<int> fds;
    const quint16 port = fullListener(fds);
    InstrumentDevice slow(QString("TCPIP 127.0.0.1:%1").arg(port));
    slow.open(QIODevice::ReadWrite);
    slow.write("*IDN?\n");
    waitFor([] { return false; }, 300);
    QElapsedTimer t;
    t.start();
    slow.close();
    check(t.elapsed() < 500, QString("close() while connecting: %1 ms").arg(t.elapsed()));
    for (int fd : fds)
      ::close(fd);
  }
  // a second question while the first still connects: dropped, no crash (R23-08)
  {
    QList<int> fds;
    const quint16 port = fullListener(fds);
    InstrumentDevice twice(QString("TCPIP 127.0.0.1:%1").arg(port));
    bool twiceGone = false;
    QObject::connect(&twice, &InstrumentDevice::finished, [&twiceGone] { twiceGone = true; });
    twice.open(QIODevice::ReadWrite);
    twice.write("*IDN?\n");
    waitFor([] { return false; }, 200);
    twice.write("MEAS?\n");
    waitFor([] { return false; }, 500);
    check(!twiceGone && twice.isOpen(), "two questions while connecting: still open");
    twice.close();
    for (int fd : fds)
      ::close(fd);
  }
  // a command while the first connection is made: written after it, and
  // the questions after it are answered (R26-20)
  {
    QList<int> fds;
    const quint16 port = fullListener(fds);
    QList<int> accepted;
    QByteArray got;
    QTimer drain;
    QObject::connect(&drain, &QTimer::timeout, [&]
    {
      for (int i = 1; i < fds.size(); ++i)
        if (fds[i] >= 0)
        {
          ::close(fds[i]);
          fds[i] = -1;
        }
      ::fcntl(fds[0], F_SETFL, O_NONBLOCK);
      for (int c; (c = ::accept(fds[0], nullptr, nullptr)) >= 0;)
      {
        ::fcntl(c, F_SETFL, O_NONBLOCK);
        accepted << c;
      }
      // the instrument: "1" to every question
      for (int c : accepted)
        for (char buf[256]; ;)
        {
          const ssize_t n = ::read(c, buf, sizeof buf);
          if (n <= 0)
            break;
          const QByteArray in(buf, n);
          got += in;
          for (qsizetype q = in.count("?\n"); q > 0; --q)
            (void)!::write(c, "1\n", 2);
        }
    });
    QTimer::singleShot(300, &drain, [&drain] { drain.start(20); });
    InstrumentDevice later(QString("TCPIP 127.0.0.1:%1").arg(port));
    later.open(QIODevice::ReadWrite);
    later.write("MEAS?\n");
    waitFor([] { return false; }, 300);
    later.write("OUTP OFF\n");
    check(waitFor([&] { return got.contains("OUTP OFF\n"); }, 5000), "a command while connecting: written after it");
    int answered = 0;
    for (int i = 0; i < 5; ++i)
      answered += answerOf(later, "MEAS?\n", 1500) == "1\n";
    check(answered == 5, QString("... the questions after it answered: %1 of 5").arg(answered));
    later.close();
    drain.stop();
    for (int fd : fds + accepted)
      if (fd >= 0)
        ::close(fd);
  }
#endif

  if (failed == 0)
    qInfo() << "All instrument network tests passed.";
  return failed == 0 ? 0 : 1;
}
