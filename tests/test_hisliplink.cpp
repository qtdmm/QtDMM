// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// The HiSLIP client (HislipLink) against QtDMM's own HiSLIP server and
// against an instrument with its own ways: small messages, overlapped mode,
// late and interrupted answers, an error, no session, silent, gone, no HiSLIP.
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QtEndian>
#include <atomic>
#include <functional>
#include <memory>

#include "device/instrument/hisliplink.h"
#include "service/hislipserver.h"
#include "testutil.h"

namespace
{
const std::atomic<bool> kNever { false };

/// Runs @p work, which blocks, in a thread while the servers run in this one.
bool inThread(const std::function<void()> &work, int ms = 15000)
{
  const std::unique_ptr<QThread> thread(QThread::create(work));
  thread->start();
  const bool done = waitFor([&] { return thread->isFinished(); }, ms);
  thread->wait();
  return done;
}

// framed here on its own: a mistake in the shared code must not hide
QByteArray frame(quint8 type, quint8 control, quint32 parameter, const QByteArray &payload = {})
{
  QByteArray m("HS");
  m.append(char(type));
  m.append(char(control));
  char b[8];
  qToBigEndian(parameter, b);
  m.append(b, 4);
  qToBigEndian(quint64(payload.size()), b);
  m.append(b, 8);
  return m + payload;
}

struct Got
{
  quint8 type = 0, control = 0;
  quint32 parameter = 0;
  QByteArray payload;
};

/// Does the handshakes itself; what a message brings is up to @c onMessage.
class Awkward : public QObject
{
public:
  Awkward()
  {
    server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&server, &QTcpServer::newConnection, this, [this]
    {
      QTcpSocket *s = server.nextPendingConnection();
      auto in = std::make_shared<QByteArray>();
      QObject::connect(s, &QTcpSocket::readyRead, this, [this, s, in]
      {
        *in += s->readAll();
        while (in->size() >= 16)
        {
          const qsizetype n = qsizetype(qFromBigEndian<quint64>(in->constData() + 8));
          if (in->size() < 16 + n)
            return;
          const Got g { quint8((*in)[2]), quint8((*in)[3]), qFromBigEndian<quint32>(in->constData() + 4), in->mid(16, n) };
          in->remove(0, 16 + n);
          take(s, g);
        }
      });
    });
  }
  void take(QTcpSocket *s, const Got &g)
  {
    switch (g.type)
    {
      case 0:
        sync = s;
        initialize = g;
        if (refuse)
          s->write(frame(2, 4, 0, "Maximum number of clients exceeded"));
        else
          s->write(frame(1, overlap ? 1 : 0, 0x02000007));   // HiSLIP 2.0, session 7
        break;
      case 17:
        async = s;
        sessionOk = g.parameter == 7;
        s->write(frame(18, 0, 0x4142));
        break;
      case 15:
      {
        char b[8];
        qToBigEndian(maxMessage, b);
        s->write(frame(20, 0, 0));   // a service request in between
        s->write(frame(16, 0, 0, QByteArray(b, 8)));
        break;
      }
      case 19:
        s->write(frame(23, 0, 0));
        break;
      case 8:
        ++cleared;
        sync->write(frame(6, 0, 0xFFFFFF02, "old"));   // still on its way
        sync->write(frame(9, keepOverlap ? 1 : 0, 0));
        break;
      case 6:
      case 7:
        data << g;
        if (g.type == 7 && onMessage)
          onMessage(g);
        break;
      default:
        break;
    }
  }
  QTcpServer server;
  QTcpSocket *sync = nullptr, *async = nullptr;
  std::function<void(const Got &)> onMessage;
  Got initialize;
  QList<Got> data;
  quint64 maxMessage = 1 << 20;
  int cleared = 0;
  bool overlap = false, keepOverlap = false, refuse = false, sessionOk = false;
};

struct Said
{
  bool written = false, gone = false;
  QByteArray answer;
  QString error;
};

Said ask(HislipLink &link, const QByteArray &question)
{
  Said s;
  s.written = link.write(question, kNever);
  if (s.written)
    s.answer = link.read(&s.gone, kNever);
  s.error = link.error();
  return s;
}

void ownServer()
{
  ScpiEndpoint ep;
  QByteArrayList lines;
  ep.process = [&lines](const QByteArray &line) -> QByteArray
  {
    lines << line.trimmed();
    if (line.trimmed() == "*IDN?")
      return "QtDMM,Test,0,1\n";
    if (line.trimmed() == "BIG?")
      return QByteArray(200000, 'x') + '\n';
    return {};
  };
  ep.statusByte = [](quintptr) { return quint8(0); };
  int cleared = 0;
  ep.deviceClear = [&cleared] { ++cleared; };
  HislipServer server(ep);
  check(server.start(QHostAddress::LocalHost, 0), "own server starts");
  Said idn, big, none, after;
  bool command = false;
  const bool done = inThread([&, port = server.port()]
  {
    HislipLink link("127.0.0.1", port, "hislip0", 300);
    idn = ask(link, "*IDN?");
    command = link.write("CONF:VOLT " + QByteArray(100000, '1'), kNever);
    big = ask(link, "BIG?");
    none = ask(link, "NOTHING?");
    link.noAnswer();
    after = ask(link, "*IDN?");
  });
  check(done && idn.answer == "QtDMM,Test,0,1\n", "own server: *IDN? " + QString::fromLatin1(idn.answer) + idn.error);
  check(command && lines.value(1).size() == 100010, "a command of 100 kB");
  check(big.answer.size() == 200001, QString("an answer of 200 kB: %1").arg(big.answer.size()));
  check(none.written && none.answer.isEmpty() && !none.gone && cleared == 1, "no answer: not gone, device clear");
  check(after.answer == "QtDMM,Test,0,1\n", "the next question has its answer");
  check(waitFor([&] { return server.sessionCount() == 0; }), "the session is closed");
}

void messages()
{
  Awkward a;
  a.maxMessage = 26;   // 10 bytes of text
  a.onMessage = [&a](const Got &g)
  {
    if (g.payload.contains("C?"))
      a.sync->write(frame(6, 0, g.parameter, "1.2") + frame(6, 0, g.parameter, "3\n") + frame(7, 0, g.parameter, "4\n"));
    else if (g.payload.contains("D?"))   // the late answer of the question before, then its own
      a.sync->write(frame(7, 0, g.parameter - 2, "late\n") + frame(7, 0, g.parameter, "mine\n"));
    else if (g.payload.contains("E?"))
      a.sync->write(frame(6, 0, g.parameter, "half") + frame(13, 0, g.parameter) + frame(7, 0, g.parameter, "whole\n"));
    else if (g.payload.contains("F?"))
      a.sync->write(frame(3, 1, 0, "Unrecognized"));
    else if (g.payload.contains("G?"))
      a.sync->write(frame(7, 0, 0xFFFFFFFF, "anybody\n"));
  };
  Said c, d, e, f, g, none;
  qint64 took = 0;
  inThread([&]
  {
    HislipLink link("127.0.0.1", a.server.serverPort(), "hislip0", 300);
    c = ask(link, "MEASURE:VOLTAGE:DC?");
    d = ask(link, "D?");
    e = ask(link, "E?");
    QElapsedTimer t;
    t.start();
    f = ask(link, "F?");
    took = t.elapsed();
    link.noAnswer();
    g = ask(link, "G?");
    none = ask(link, "H?");
  });
  check(a.initialize.payload == "hislip0" && a.initialize.parameter >> 16 == 0x0100 && a.sessionOk, "Initialize: name, version, session");
  check(c.answer == "1.23\n4\n", "an answer in pieces, with a line end inside: " + QString::fromLatin1(c.answer));
  check(a.data.size() >= 4 && a.data[0].type == 6 && a.data[0].payload == "MEASURE:VO" && a.data[1].type == 7
          && a.data[1].payload == "LTAGE:DC?\n",
        "a message in the pieces the instrument takes");
  check(a.data[0].parameter == 0xFFFFFF00 && a.data[1].parameter == 0xFFFFFF02 && a.data[2].parameter == 0xFFFFFF04, "MessageIDs");
  check(a.data[0].control == 0 && a.data[2].control == 1, "RMT-delivered after an answer read to its end");
  check(d.answer == "mine\n", "the late answer is dropped: " + QString::fromLatin1(d.answer));
  check(e.answer == "whole\n", "interrupted: what came before is dropped: " + QString::fromLatin1(e.answer));
  check(f.answer.isEmpty() && !f.gone && took < 250 && a.cleared == 1, "an Error message: no answer, at once");
  check(a.data[5].parameter == 0xFFFFFF00 && a.data[5].control == 0 && g.answer == "anybody\n",
        "after the device clear: counted anew, the old answer dropped: " + QString::fromLatin1(g.answer));
  check(none.answer.isEmpty() && !none.gone, "no answer");
}

void sessions()
{
  {
    Awkward a;
    a.overlap = a.keepOverlap = true;
    quint32 own = 0xFFFFFF00;
    a.onMessage = [&](const Got &) { a.sync->write(frame(7, 0, own, "x\n")); own += 2; };
    QList<Said> all;
    inThread([&]
    {
      HislipLink link("127.0.0.1", a.server.serverPort(), "hislip0", 200);
      link.write("*CLS", kNever);   // a message without answer: the numbers drift apart
      link.read(&all.emplace_back().gone, kNever);
      link.write("*RST", kNever);
      for (int i = 0; i < 3; ++i)
        all << ask(link, "Q?");
    });
    check(a.cleared == 1, "overlapped mode: the synchronized one is asked for");
    check(all.size() == 4 && all[1].answer == "x\n" && all[2].answer == "x\n" && all[3].answer == "x\n",
          "an instrument that insists on it: its own numbers are taken");
  }
  {
    Awkward a;
    a.refuse = true;
    Said s;
    inThread([&] { HislipLink link("127.0.0.1", a.server.serverPort(), "hislip0", 200); s = ask(link, "*IDN?"); });
    check(!s.written && s.error.contains("Maximum number"), "refused: " + s.error);
  }
  {
    Awkward a;
    a.onMessage = [&a](const Got &) { a.sync->abort(); };
    Said s, again;
    inThread([&]
    {
      HislipLink link("127.0.0.1", a.server.serverPort(), "hislip0", 200);
      s = ask(link, "*IDN?");
      again = ask(link, "*IDN?");
    });
    check(s.written && s.gone && !again.written, "the connection closed: gone, " + s.error);
  }
  {
    // close() must not wait for an answer
    Awkward a;
    std::atomic<bool> stop { false };
    QTimer::singleShot(500, qApp, [&stop] { stop.store(true); });
    bool gone = true;
    qint64 took = 0;
    inThread([&]
    {
      HislipLink link("127.0.0.1", a.server.serverPort(), "hislip0", 3000);
      link.write("*IDN?", stop);
      QElapsedTimer t;
      t.start();
      link.read(&gone, stop);
      took = t.elapsed();
    });
    check(!gone && took < 1200, QString("stopped while waiting: %1 ms").arg(took));
  }
  {
    QTcpServer web;
    web.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&web, &QTcpServer::newConnection, &web, [&web]
    { web.nextPendingConnection()->write("HTTP/1.1 400 Bad Request\r\n\r\n"); });
    Said s;
    inThread([&] { HislipLink link("127.0.0.1", web.serverPort(), "hislip0", 200); s = ask(link, "*IDN?"); });
    check(!s.written && s.error.contains("does not speak HiSLIP"), "another service there: " + s.error);
  }
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  ownServer();
  messages();
  sessions();
  if (failed == 0)
    qInfo() << "All HiSLIP client tests passed.";
  return failed == 0 ? 0 : 1;
}
