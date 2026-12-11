// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// The VXI-11 client (Vxi11Link) against QtDMM's own VXI-11 server and
// against an instrument with its own ways: small blocks, a block taken in
// part, an answer in pieces, no answer, locked, silent, gone.
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>

#include "device/instrument/vxi11link.h"
#include "service/oncrpc.h"
#include "service/rpcclient.h"
#include "service/vxi11server.h"
#include "service/xdr.h"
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

/// The instrument's core channel.
class Awkward : public RpcService
{
public:
  quint32 program() const override { return 395183; }
  quint32 version() const override { return 1; }
  RpcStatus call(quint32 proc, XdrReader &a, XdrWriter &r, quint64) override
  {
    if (silentOn == proc)
      return RpcStatus::NoReply;
    switch (proc)
    {
      case 10:
        a.u32();
        a.u32();
        a.u32();
        device = a.opaque();
        r.i32(createError);
        r.i32(77);
        r.u32(0);
        r.u32(maxReceive);
        ++created;
        return RpcStatus::Success;
      case 11:
      {
        lidOk = lidOk && a.i32() == 77;
        a.u32();
        a.u32();
        const bool end = a.u32() & 8;
        const QByteArray block = a.opaque();
        const qsizetype taken = takeHalf && block.size() > 1 ? block.size() / 2 : block.size();
        largest = qMax(largest, block.size());
        message += block.left(taken);
        if (end && taken == block.size())
          messages << std::exchange(message, {});
        r.i32(0);
        r.u32(quint32(taken));
        return RpcStatus::Success;
      }
      case 12:
        lidOk = lidOk && a.i32() == 77;
        if (pieces.isEmpty())
        {
          r.i32(15);
          r.u32(0);
          r.opaque({});
          return RpcStatus::Success;
        }
        r.i32(0);
        r.u32(pieces.size() == 1 ? 4 : 0);   // 0: more to come
        r.opaque(pieces.takeFirst());
        return RpcStatus::Success;
      case 15:
        lidOk = lidOk && a.i32() == 77;
        ++cleared;
        r.i32(clearError);
        return RpcStatus::Success;
      case 23:
        lidOk = lidOk && a.i32() == 77;
        ++destroyed;
        r.i32(0);
        return RpcStatus::Success;
      default:
        return RpcStatus::ProcUnavail;
    }
  }
  QByteArray device, message;
  QByteArrayList messages, pieces;
  qsizetype largest = 0;
  quint32 maxReceive = 1024, silentOn = 0;
  qint32 createError = 0, clearError = 0;
  int created = 0, cleared = 0, destroyed = 0;
  bool takeHalf = false, lidOk = true;
};

struct AwkwardHost
{
  AwkwardHost()
  {
    coreCalls.addService(&core);
    coreServer.listen(QHostAddress::LocalHost, 0);
    mapper.registerProgram(395183, 1, coreServer.port());
    mapperCalls.addService(&mapper);
    mapperServer.listen(QHostAddress::LocalHost, 0);
  }
  Awkward core;
  RpcDispatcher coreCalls, mapperCalls;
  Portmapper mapper;
  TcpRpcServer coreServer { &coreCalls }, mapperServer { &mapperCalls };
};

struct Said
{
  bool written = false, gone = false;
  QByteArray answer;
  QString error;
};

Said ask(Vxi11Link &link, const QByteArray &question)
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
  Vxi11Server server(ep);
  server.setRpcbind({}, 1);
  const bool started = server.start(QHostAddress::LocalHost, Vxi11Server::RpcbindMode::Own, 0, 0, 0);
  check(started, "own server starts: " + server.error());

  Said idn, big, none, after;
  bool command = false;
  const bool done = inThread([&, port = server.portmapperPort()]
  {
    Vxi11Link link("127.0.0.1", "inst0", 300, port);
    idn = ask(link, "*IDN?");
    command = link.write("CONF:VOLT", kNever);
    big = ask(link, "BIG?");
    none = ask(link, "NOTHING?");
    link.noAnswer();
    after = ask(link, "*IDN?");
  });
  check(done && idn.answer == "QtDMM,Test,0,1\n", "own server: *IDN? " + QString::fromLatin1(idn.answer) + idn.error);
  check(command && lines.value(1) == "CONF:VOLT", "a command");
  check(big.answer.size() == 200001, QString("an answer of 200 kB in blocks: %1").arg(big.answer.size()));
  check(none.written && none.answer.isEmpty() && !none.gone && cleared == 1, "no answer: not gone, device clear");
  check(after.answer == "QtDMM,Test,0,1\n", "the next question has its answer");
  check(waitFor([&] { return server.linkCount() == 0; }), "the link is destroyed");
}

void awkwardOnes()
{
  {
    AwkwardHost host;
    host.core.pieces = { "1.2", "3", "\n4\n" };
    Said s, none, again;
    const QByteArray longOne = "DATA " + QByteArray(3000, 'a') + '?';
    inThread([&]
    {
      Vxi11Link link("127.0.0.1", "gpib0,22", 200, host.mapperServer.port());
      s = ask(link, longOne);
      none = ask(link, "FOO?");
      link.noAnswer();
      again.written = link.write("*RST", kNever);
    });
    check(host.core.device == "gpib0,22", "the device's name");
    check(host.core.messages.value(0) == longOne + '\n' && host.core.largest == 1024,
          QString("a long message in blocks the instrument takes: %1").arg(host.core.largest));
    check(s.answer == "1.23\n4\n", "an answer in pieces, with a line end inside: " + QString::fromLatin1(s.answer));
    check(none.answer.isEmpty() && !none.gone && host.core.cleared == 1 && again.written, "no answer, cleared, goes on");
    check(host.core.destroyed == 1 && host.core.lidOk, "goodbye, with its own link");
  }
  {
    AwkwardHost host;
    host.core.takeHalf = true;
    host.core.maxReceive = 0;   // says nothing useful
    host.core.clearError = 8;
    bool first = false, second = false;
    inThread([&]
    {
      Vxi11Link link("127.0.0.1", "inst0", 200, host.mapperServer.port());
      first = link.write("VOLT 12.5", kNever);
      link.noAnswer();
      second = link.write("OUTP ON", kNever);
    });
    check(first && second && host.core.messages == QByteArrayList({ "VOLT 12.5\n", "OUTP ON\n" }),
          "blocks taken in part are sent on; one that cannot clear goes on");
  }
  {
    AwkwardHost host;
    host.core.createError = 11;
    Said s;
    inThread([&] { Vxi11Link link("127.0.0.1", "inst0", 200, host.mapperServer.port()); s = ask(link, "*IDN?"); });
    check(!s.written && s.error.contains("locked") && host.core.destroyed == 0, "locked: " + s.error);
  }
  {
    AwkwardHost host;
    host.mapper.clear();
    Said s;
    inThread([&] { Vxi11Link link("127.0.0.1", "inst0", 200, host.mapperServer.port()); s = ask(link, "*IDN?"); });
    check(!s.written && s.error.contains("no VXI-11"), "no VXI-11 there: " + s.error);
  }
  {
    // the read is not answered at all; close() must not wait for it
    AwkwardHost host;
    host.core.silentOn = 12;
    std::atomic<bool> stop { false };
    qint64 took = 0;
    bool gone = true;
    Said silent;
    QTimer::singleShot(600, qApp, [&stop] { stop.store(true); });
    inThread([&]
    {
      {
        Vxi11Link link("127.0.0.1", "inst0", 2000, host.mapperServer.port());
        link.write("*IDN?", stop);
        QElapsedTimer t;
        t.start();
        link.read(&gone, stop);
        took = t.elapsed();
      }
      Vxi11Link link("127.0.0.1", "inst0", 100, host.mapperServer.port());
      silent = ask(link, "*IDN?");
      silent.written = link.write("*IDN?", kNever);
    });
    check(took < 1500 && !gone && host.core.destroyed == 1, QString("stopped while waiting: %1 ms").arg(took));
    check(silent.gone && !silent.written && silent.error.contains("does not answer"), "never a reply: gone, " + silent.error);
  }
  {
    AwkwardHost host;
    Said s;
    std::atomic<bool> go { false };
    std::atomic<bool> closed { false };
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, qApp, [&] { if (go.load() && !closed.load()) { host.coreServer.close(); closed.store(true); } });
    poll.start(10);
    inThread([&]
    {
      Vxi11Link link("127.0.0.1", "inst0", 200, host.mapperServer.port());
      link.write("A", kNever);
      go.store(true);
      while (!closed.load())
        QThread::msleep(5);
      QThread::msleep(50);
      s = ask(link, "*IDN?");
    });
    check(!s.written || s.gone, "the connection closed: gone, " + s.error);
  }
}

/// Replies in fragments, with the late reply of an earlier call before it, then garbage.
void rpcStream()
{
  QTcpServer server;
  server.listen(QHostAddress::LocalHost, 0);
  int calls = 0;
  QObject::connect(&server, &QTcpServer::newConnection, &server, [&]
  {
    QTcpSocket *s = server.nextPendingConnection();
    QObject::connect(s, &QTcpSocket::readyRead, s, [s, &calls]
    {
      const QByteArray in = s->readAll();
      const quint32 xid = qFromBigEndian<quint32>(in.constData() + 4);
      ++calls;
      if (calls == 1)
        return;   // answered late
      auto reply = [](quint32 id, quint32 value)
      {
        XdrWriter w;
        for (quint32 v : { id, 1u, 0u, 0u })
          w.u32(v);
        w.opaque("ver");   // a verifier with padding
        w.u32(0);
        w.u32(value);
        return w.data();
      };
      auto fragment = [](const QByteArray &d, bool last)
      {
        XdrWriter w;
        w.u32(quint32(d.size()) | (last ? 0x80000000u : 0));
        return w.data() + d;
      };
      if (calls == 2)
      {
        const QByteArray mine = reply(xid, 42);
        s->write(fragment(reply(xid - 1, 7), true) + fragment(mine.left(9), false) + fragment({}, false) + fragment(mine.mid(9), true));
        return;
      }
      s->write("HTTP/1.1 400 Bad Request\r\n\r\n");
    });
  });
  QList<RpcClient::Outcome> got;
  quint32 value = 0;
  inThread([&, port = server.serverPort()]
  {
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, port);
    socket.waitForConnected(2000);
    RpcClient rpc(&socket);
    got << rpc.call(1, 1, 1, {}, 200);
    got << rpc.call(1, 1, 1, {}, 2000);
    value = XdrReader(rpc.result()).u32();
    got << rpc.call(1, 1, 1, {}, 2000);
  });
  using O = RpcClient::Outcome;
  check(got.value(0) == O::Timeout && got.value(1) == O::Ok && value == 42, QString("fragments, the late reply skipped: %1").arg(value));
  check(got.size() == 3 && got.value(2) == O::Gone, "what is no RPC ends the connection");
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  ownServer();
  awkwardOnes();
  rpcStream();
  if (failed == 0)
    qInfo() << "All VXI-11 client tests passed.";
  return failed == 0 ? 0 : 1;
}
