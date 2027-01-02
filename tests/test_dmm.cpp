// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// MeterConnection's connection state machine against a fake RFC 2217 server: Connecting
// until the first frame, Connected while frames arrive, Timeout when they
// stop (not while the meter holds), Error when the server goes away, reconnect when it is back, and a
// refused connection reported with its reason. Finally a polled,
// variable-length protocol (Fluke QM) through the reader, and sigrok-cli
// started and stopped without blocking.

#include <QElapsedTimer>
#include <QtCore>
#include <QtNetwork>

#include "device/scpi/decoderscpi.h"
#include "device/framereader.h"
#include "device/meterconnection.h"
#include "testutil.h"

// Sigrok-style frame: 30 bytes, LF terminated, "<special> <value> <unit> <range>"
static QByteArray frame(const QString &value, bool hold = false)
{
  QByteArray line = QString("DC %1 V AUTO%2").arg(value, hold ? " HOLD" : "").toLatin1();
  line.prepend(QByteArray(29 - line.size(), ' '));
  return line + "\n";
}

static const char *name(MeterConnection::LinkState s)
{
  switch (s)
  {
    case MeterConnection::LinkState::Closed: return "Closed";
    case MeterConnection::LinkState::Connecting: return "Connecting";
    case MeterConnection::LinkState::Connected: return "Connected";
    case MeterConnection::LinkState::Timeout: return "Timeout";
    case MeterConnection::LinkState::Error: return "Error";
  }
  return "?";
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  QTcpServer server;
  check(server.listen(QHostAddress::LocalHost, 0), "fake server listens");
  QTcpSocket *peer = nullptr;
  QObject::connect(&server, &QTcpServer::newConnection, [&] { peer = server.nextPendingConnection(); });

  MeterConnection dmm(nullptr);
  DmmDecoder::DMMInfo info;
  info.baud = 9600;
  info.bits = 8;
  dmm.setDmmInfo(info);
  dmm.setFormat(FrameFormat::Sigrok);
  dmm.setTimeout(500);
  dmm.setReconnectInterval(1);

  QList<MeterConnection::LinkState> states;
  QStringList messages;
  QObject::connect(&dmm, &MeterConnection::linkStateChanged, [&](MeterConnection::LinkState s, const QString &m)
  {
    states << s;
    messages << m;
  });
  int readings = 0;
  QObject::connect(&dmm, &MeterConnection::value, [&] { ++readings; });

  // --- 1. open -> Connecting; first frame -> Connected ---
  dmm.setDevice(QString("RFC2217 127.0.0.1:%1").arg(server.serverPort()));
  check(dmm.open(), "open() succeeds");
  check(dmm.linkState() == MeterConnection::LinkState::Connecting, "Connecting right after open()");
  check(waitFor([&] { return peer != nullptr; }, 2000), "client connected to the fake server");
  if (peer)
  {
    peer->readAll();   // the negotiation
    peer->write(frame("1.234"));
    peer->write(frame("1.235"));
    peer->flush();
  }
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Connected; }, 2000),
        QString("Connected after the first frame (is %1)").arg(name(dmm.linkState())));
  check(readings >= 1, "reading emitted");
  check(dmm.errorString().startsWith("connected (network)\n127.0.0.1:"), "status text: " + dmm.errorString());

  // --- 2. frames stop -> Timeout; frames resume -> Connected ---
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Timeout; }, 3000),
        QString("Timeout after %1 ms of silence (is %2)").arg(dmm.timeout()).arg(name(dmm.linkState())));
  check(dmm.errorString().contains("Timeout"), "timeout text: " + dmm.errorString());
  if (peer)
  {
    peer->write(frame("2.000"));
    peer->flush();
  }
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Connected; }, 2000), "back to Connected");

  // --- 2b. a meter in HOLD may go silent (OWON CM2100B): no Timeout then ---
  if (peer)
  {
    peer->write(frame("2.500", true));
    peer->flush();
  }
  waitFor([] { return false; }, 3 * dmm.timeout());
  check(dmm.linkState() == MeterConnection::LinkState::Connected,
        QString("held and silent: still Connected (is %1)").arg(name(dmm.linkState())));
  if (peer)
  {
    peer->write(frame("2.600"));   // HOLD off: silence counts again
    peer->flush();
  }
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Timeout; }, 3000),
        QString("HOLD off, silent: Timeout (is %1)").arg(name(dmm.linkState())));
  if (peer)
  {
    peer->write(frame("2.700"));
    peer->flush();
  }
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Connected; }, 2000), "Connected again");

  // --- 3. server drops the connection -> Error; server still there -> reconnect ---
  QTcpSocket *old = peer;
  peer = nullptr;
  if (old)
    old->disconnectFromHost();
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Error; }, 3000),
        QString("Error after the server closed (is %1)").arg(name(dmm.linkState())));
  check(dmm.errorString().contains("Lost connection"), "loss text: " + dmm.errorString());
  check(waitFor([&] { return peer != nullptr; }, 4000), "reconnected within the retry interval");
  check(dmm.linkState() == MeterConnection::LinkState::Connecting, "Connecting again after reconnect");
  if (peer)
  {
    peer->readAll();
    peer->write(frame("3.000"));
    peer->flush();
  }
  check(waitFor([&] { return dmm.linkState() == MeterConnection::LinkState::Connected; }, 2000), "Connected after reconnect");

  // --- 4. close() -> Closed, no reconnect ---
  dmm.close();
  check(dmm.linkState() == MeterConnection::LinkState::Closed, "Closed after close()");
  check(!dmm.isOpen(), "port closed");
  const int before = states.size();
  waitFor([] { return false; }, 1500);
  check(states.size() == before, "no state changes after close()");

  // --- 5. nobody listening -> Error with the socket's reason ---
  // port 1 (tcpmux): privileged and unused. Not the port of the server
  // closed here: ctest runs in parallel, and another test's server may take
  // it the moment it is free - the connect is accepted, no frame comes, and
  // the link ends in Timeout instead of Error (seen on FreeBSD)
  const quint16 deadPort = 1;
  server.close();
  MeterConnection refused(nullptr);
  refused.setDmmInfo(info);
  refused.setFormat(FrameFormat::Sigrok);
  refused.setReconnectInterval(0);
  refused.setDevice(QString("RFC2217 127.0.0.1:%1").arg(deadPort));
  check(refused.open(), "open() itself succeeds (connect is asynchronous)");
  // Windows reports a refused loopback connect only after its SYN retries (~3 s)
  check(waitFor([&] { return refused.linkState() == MeterConnection::LinkState::Error; }, 15000),
        QString("refused connection -> Error (is %1)").arg(name(refused.linkState())));
  check(!refused.errorString().isEmpty() && refused.errorString().contains("Lost connection"),
        "reason reported: " + refused.errorString());
  refused.close();

  // --- 6. malformed address fails open() at once ---
  MeterConnection bad(nullptr);
  bad.setDmmInfo(info);
  bad.setFormat(FrameFormat::Sigrok);
  bad.setDevice("RFC2217 nonsense");
  check(!bad.open(), "open() fails for an address without port");
  check(bad.errorString().contains("host:port"), "malformed address text: " + bad.errorString());

  // --- 6b. waited for, retried: its problem said once, not at each retry ---
  {
    MeterConnection waiting(nullptr);
    waiting.setDmmInfo(info);
    waiting.setFormat(FrameFormat::Sigrok);
    waiting.setReconnectInterval(1);
    waiting.setDevice("RFC2217 nonsense");
    int errors = 0;
    QObject::connect(&waiting, &MeterConnection::error, [&errors] { ++errors; });
    check(!waiting.open(true), "waited for: not open yet");
    waitFor([] { return false; }, 2600);
    check(errors == 2, QString("retried twice: the open error once, the state once, %1 errors").arg(errors));
    waiting.close();
  }

  // --- 7. polled, variable-length protocol (Fluke QM) end to end ---
  // The reader must send the decoder's poll request and cut the answer -
  // CMD_ACK line plus reading line, arriving in pieces - into one frame.
  {
    QTcpServer fluke;
    check(fluke.listen(QHostAddress::LocalHost, 0), "fluke server listens");
    QTcpSocket *client = nullptr;
    QByteArray received;
    int polls = 0;
    QObject::connect(&fluke, &QTcpServer::newConnection, [&]
    {
      client = fluke.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, [&]
      {
        received += client->readAll();
        while (received.contains("QM\r"))
        {
          received.remove(0, received.indexOf("QM\r") + 3);
          ++polls;
          client->write("0\r-0.02");
          client->flush();
          QTimer::singleShot(50, client, [client] { client->write("3E-3,VDC,NORMAL,NONE\r"); client->flush(); });
        }
      });
    });

    MeterConnection meter(nullptr);
    DmmDecoder::DMMInfo flukeInfo;
    flukeInfo.baud = 115200;
    flukeInfo.bits = 8;
    meter.setDmmInfo(flukeInfo);
    meter.setFormat(FrameFormat::FlukeQM);
    meter.setDevice(QString("RFC2217 127.0.0.1:%1").arg(fluke.serverPort()));
    double lastValue = 0;
    QString lastVal, lastUnit;
    QObject::connect(&meter, &MeterConnection::value, [&](double dval, const QString &val, const QString &unit)
    {
      lastValue = dval;
      lastVal = val;
      lastUnit = unit;
    });
    check(meter.open(), "fluke open()");
    check(waitFor([&] { return polls >= 1; }, 4000), "poll request QM sent");
    check(waitFor([&] { return lastUnit == "mV"; }, 4000), "reading decoded from the split answer");
    check(lastVal == "-0.023" && qFuzzyCompare(lastValue + 1, -0.000023 + 1),
          "reading is -0.023 mV: " + lastVal + " " + lastUnit);
    check(meter.linkState() == MeterConnection::LinkState::Connected, "fluke Connected");
    check(waitFor([&] { return polls >= 2; }, 4000), "polled again");
    meter.close();
  }

  // --- 8. Fluke 45: compound query, answer line plus prompt line ---
  // Echo "On" on the meter echoes the query first; the echo and the prompt
  // must not surface as frames (they would show as "Error").
  {
    QTcpServer bench;
    check(bench.listen(QHostAddress::LocalHost, 0), "fluke 45 server listens");
    QTcpSocket *client = nullptr;
    QByteArray received;
    int polls = 0;
    QObject::connect(&bench, &QTcpServer::newConnection, [&]
    {
      client = bench.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, [&]
      {
        received += client->readAll();
        while (received.contains("VAL1?\r"))
        {
          received.remove(0, received.indexOf("VAL1?\r") + 6);
          ++polls;
          client->write("FUNC1?;AUTO?;MOD?;VAL1?\r\nOHMS;1;0;+12.345E+6\r\n=>\r\n");
          client->flush();
        }
      });
    });

    MeterConnection meter(nullptr);
    DmmDecoder::DMMInfo benchInfo;
    benchInfo.baud = 9600;
    benchInfo.bits = 8;
    meter.setDmmInfo(benchInfo);
    meter.setFormat(FrameFormat::Fluke45);
    meter.setDevice(QString("RFC2217 127.0.0.1:%1").arg(bench.serverPort()));
    int readings45 = 0;
    QString lastVal, lastUnit;
    QObject::connect(&meter, &MeterConnection::value, [&](double, const QString &val, const QString &unit)
    {
      ++readings45;
      lastVal = val;
      lastUnit = unit;
    });
    check(meter.open(), "fluke 45 open()");
    check(waitFor([&] { return polls >= 2 && readings45 >= 2; }, 6000), "fluke 45 polled twice, two readings");
    check(lastVal == "12.345" && lastUnit == "MOhm", "fluke 45 reading 12.345 MOhm: " + lastVal + " " + lastUnit);
    check(meter.linkState() == MeterConnection::LinkState::Connected && !meter.errorString().startsWith("Error"),
          "fluke 45 Connected without error text: " + meter.errorString());
    meter.close();
  }

  // --- 8a. a supply that is slow: after a silence any answer says that it is
  //          there, its next reading may be many answers away; after open()
  //          the first reading is waited for ---
  for (const auto format : { FrameFormat::ScpiPsu, FrameFormat::Korad })
  {
    const bool korad = format == FrameFormat::Korad;
    const QString what = korad ? "korad" : "scpi supply";
    QTcpServer supply;
    check(supply.listen(QHostAddress::LocalHost, 0), what + " listens");
    bool others = true, measured = false;   // what it answers
    bool voltage = false, noise = false, zeros = false;   // a Korad: its voltage, or bytes that are no answer
    int answers = 0;
    QByteArray received;
    QObject::connect(&supply, &QTcpServer::newConnection, [&]
    {
      QTcpSocket *client = supply.nextPendingConnection();
      received.clear();
      QObject::connect(client, &QTcpSocket::readyRead, [&, client]
      {
        received += client->readAll();
        for (qsizetype end; (end = received.indexOf('?')) >= 0;)
        {
          const QByteArray query = received.left(end);
          received.remove(0, end + 1);
          if (noise || zeros)
          {
            client->write(noise ? QByteArray("#####") : QByteArray(1, '\0'));
            client->flush();
            continue;
          }
          // a Korad's status gives a reading once both values came
          const bool gives = korad ? query.contains("IOUT1") : query.contains("MEAS");
          if (gives ? !measured : !others && !(voltage && query.contains("VOUT1")))
            continue;
          ++answers;
          if (korad)
            client->write(query.endsWith("STATUS") ? QByteArray("\x41") : QByteArray("05.00"));
          else
            client->write(query.contains("ERR") ? "0,\"No error\"\n" : "1.000\n");
          client->flush();
        }
      });
    });

    MeterConnection meter(nullptr);
    DmmDecoder::DMMInfo supplyInfo;
    supplyInfo.baud = 9600;
    supplyInfo.bits = 8;
    meter.setDmmInfo(supplyInfo);
    meter.setFormat(format);
    meter.setTimeout(500);
    meter.setDevice(QString("RFC2217 127.0.0.1:%1").arg(supply.serverPort()));
    bool early = false;
    int readingsSupply = 0;
    QObject::connect(&meter, &MeterConnection::value, [&] { ++readingsSupply; });
    QObject::connect(&meter, &MeterConnection::linkStateChanged, [&](MeterConnection::LinkState s)
    {
      early = early || (s == MeterConnection::LinkState::Connected && readingsSupply == 0);
    });
    check(meter.open(), what + " open()");
    check(waitFor([&] { return answers >= 3 && meter.linkState() == MeterConnection::LinkState::Timeout; }, 15000),
          what + QString(": answers without a reading, not connected (%1 answers, is %2)").arg(answers).arg(name(meter.linkState())));
    measured = true;
    check(waitFor([&] { return meter.linkState() == MeterConnection::LinkState::Connected; }, 15000), what + ": Connected with its first reading");
    check(!early, what + ": not before it");
    // silent right after a reading: none of its parts waits for the rest
    readingsSupply = 0;
    check(waitFor([&] { return readingsSupply > 0; }, 15000), what + ": one more reading");
    others = measured = false;
    check(waitFor([&] { return meter.linkState() == MeterConnection::LinkState::Timeout; }, 5000), what + ": silent, Timeout");
    if (korad)
    {
      // neither says that it is there and whether its output is on (R36)
      for (bool *only : { &noise, &zeros, &voltage })
      {
        bool back = false;
        const auto watch = QObject::connect(&meter, &MeterConnection::linkStateChanged,
                                            [&back](MeterConnection::LinkState s) { back = back || s == MeterConnection::LinkState::Connected; });
        *only = true;
        waitFor([&] { return back; }, 2500);
        *only = false;
        QObject::disconnect(watch);
        check(!back, what + (only == &noise ? ": noise is no answer" : only == &zeros ? ": a byte of noise is no status" : ": its voltage alone does not do"));
      }
    }
    readingsSupply = 0;
    others = true;
    check(waitFor([&] { return meter.linkState() == MeterConnection::LinkState::Connected; }, 15000) && readingsSupply == 0,
          what + QString(": answers again, Connected without a reading (is %1)").arg(name(meter.linkState())));
    meter.close();
  }

  // --- 8b. OpenOSC (issue #603): polled every 200 ms, faster than it
  //          measures; the reading before again is no "Error" ---
  {
    QTcpServer bench;
    check(bench.listen(QHostAddress::LocalHost, 0), "openosc server listens");
    QTcpSocket *client = nullptr;
    QByteArray received;
    int polls = 0;
    QObject::connect(&bench, &QTcpServer::newConnection, [&]
    {
      client = bench.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, [&]
      {
        received += client->readAll();
        while (received.contains("SYST:DMM:RES?\n"))
        {
          received.remove(0, received.indexOf("SYST:DMM:RES?\n") + 14);
          ++polls;
          // a new reading on every third poll only, as the meter's 3 Hz
          const int seq = 700 + polls / 3;
          client->write(QByteArray("0,5.001,0,NAN,0,2,1,0,0,") + QByteArray::number(seq) + ",1000\n");
          client->flush();
        }
      });
    });

    MeterConnection meter(nullptr);
    DmmDecoder::DMMInfo info;
    info.baud = 115200;
    info.bits = 8;
    meter.setDmmInfo(info);
    meter.setFormat(FrameFormat::OpenOSC);
    meter.setDevice(QString("RFC2217 127.0.0.1:%1").arg(bench.serverPort()));
    int readings = 0;
    QObject::connect(&meter, &MeterConnection::value, [&] { ++readings; });
    QStringList states;
    QObject::connect(&meter, &MeterConnection::error, [&](const QString &text) { states << text; });
    check(meter.open(), "openosc open()");
    check(waitFor([&] { return polls >= 9; }, 2500), QString("openosc polled faster than once a second: %1 polls").arg(polls));
    check(readings >= 2 && readings < polls, QString("openosc: each seq once, %1 readings of %2 polls").arg(readings).arg(polls));
    check(!states.join('|').contains("Error"), "openosc: the reading before again is no error: " + states.join('|'));
    meter.close();
  }

  // --- 8c. FrameReader polling faster than once a second: a request whose
  //          answer is no frame (Keysight's CONF?) is followed by the next
  //          two ticks later; with no line at all the answer is waited for ---
  {
    FrameReader reader(nullptr);
    QBuffer port;
    port.open(QIODevice::ReadWrite);
    reader.setHandle(&port);
    const auto decoder = DmmDecoder::getInstance(FrameFormat::KeysightU12xx);
    reader.setDecoder(decoder);
    reader.startRead();
    auto tick = [&] { QMetaObject::invokeMethod(&reader, "timer"); };
    auto sent = [&] { return QString::fromLatin1(port.data()).simplified(); };
    tick();
    check(sent() == "CONF?", "fast poll: CONF? first, sent " + sent());
    const QByteArray conf = "\"V,0,DC\"\n";
    check(!decoder->checkFormat(conf.constData(), size_t(conf.size() - 1)), "fast poll: the answer to CONF? ends no frame");
    tick();
    check(sent() == "CONF?", "fast poll: one tick later nothing yet, sent " + sent());
    tick();
    check(sent() == "CONF? FETC?", "fast poll: FETC? two ticks after CONF? without a frame, sent " + sent());
    for (int i = 0; i < 5; ++i)
      tick();
    reader.startRead();   // MeterConnection's second
    check(sent() == "CONF? FETC?", "fast poll: 1000 ms are not too late for an answer, sent " + sent());
    tick();
    check(sent() == "CONF? FETC? FETC?", "fast poll: after a second the next, sent " + sent());
  }

  // --- 8c1. an answer given up (a second) that comes after all is not taken
  //           for the next question's; a question never answered does not
  //           hold up the others ---
  {
    /// A port: what the reader wrote, and lines for it.
    class Wire : public QIODevice
    {
    public:
      QByteArrayList asked;
      void answer(const QByteArray &line)
      {
        m_in += line + '\n';
        Q_EMIT readyRead();
      }
      bool isSequential() const override { return true; }
      qint64 bytesAvailable() const override { return m_in.size() + QIODevice::bytesAvailable(); }

    protected:
      qint64 readData(char *data, qint64 max) override
      {
        const qint64 n = qMin(max, qint64(m_in.size()));
        std::copy_n(m_in.constData(), n, data);
        m_in.remove(0, n);
        return n;
      }
      qint64 writeData(const char *data, qint64 size) override
      {
        asked << QByteArray(data, size).trimmed();
        return size;
      }

    private:
      QByteArray m_in;
    };
    Wire wire;
    wire.open(QIODevice::ReadWrite | QIODevice::Unbuffered);
    FrameReader reader(nullptr);
    const auto decoder = DmmDecoder::getInstance(FrameFormat::OwonXDM);   // FUNC? now and then, MEAS1?, every 200 ms
    reader.setHandle(&wire);
    reader.setDecoder(decoder);
    QByteArrayList frames;
    QObject::connect(&reader, &FrameReader::readEvent, [&](const QByteArray &data)
    {
      frames << data.trimmed();
      decoder->decode(data, 0);
    });
    reader.startRead();
    auto ticks = [&](int n) { while (n-- > 0) QMetaObject::invokeMethod(&reader, "timer"); };
    ticks(1);
    check(wire.asked == QByteArrayList { "FUNC?" }, "late: FUNC? first, " + wire.asked.join(' '));
    ticks(5);
    check(wire.asked.size() == 1, "late: 1000 ms are no reason to go on");
    ticks(1);
    check(wire.asked == QByteArrayList({ "FUNC?", "MEAS1?" }), "late: the next after a second, " + wire.asked.join(' '));
    wire.answer("\"VOLT\"");
    check(frames.isEmpty(), "late: whose answer is not known yet");
    ticks(2);
    check(wire.asked.size() == 2, "late: nothing asked meanwhile");
    wire.answer("1.5");
    check(frames == QByteArrayList { "1.5" }, "late: the second answers MEAS1?, " + frames.join(' '));

    // lost for good: the one that comes is the right one
    ticks(1);
    wire.answer("1.6");
    check(frames.size() == 2, "answered in time: at once");
    ticks(1 + 6);
    frames.clear();
    const qsizetype asked = wire.asked.size();
    wire.answer("1.7");
    check(frames.isEmpty(), "lost: may be the one before");
    ticks(8);
    check(frames.isEmpty() && wire.asked.size() == asked, "lost: the other one may take as long as the wait for it, and some ticks");
    ticks(1);
    check(frames == QByteArrayList { "1.7" } && wire.asked.size() == asked + 1, "lost: none follows, so it is the last question's");

    // the port is another one: nothing kept, asked at once
    ticks(6);
    wire.answer("1.8");
    reader.setHandle(nullptr);
    frames.clear();
    wire.asked.clear();
    reader.setHandle(&wire);
    reader.startRead();
    ticks(1);
    check(frames.isEmpty() && wire.asked.size() == 1, "another port: the frame kept is gone, a question at once");

    // a read-back asked again because its answer was late: both answers come,
    // the second is not the next question's
    wire.answer("1.9");
    ticks(9);
    qobject_cast<DecoderScpi *>(decoder.get())->queueQuery("SET?", "SET 7");
    for (int i = 0; i < 12 && !wire.asked.last().endsWith("SET?"); ++i)
    {
      wire.answer(wire.asked.last() == "SYST:ERR?" ? "0,\"No error\"" : "1");
      ticks(1);
    }
    check(wire.asked.last().endsWith("SET?"), "read-back: asked, " + wire.asked.join(' '));
    wire.asked.clear();
    frames.clear();
    ticks(4);
    check(wire.asked == QByteArrayList { "SET?" }, "read-back: asked again, " + wire.asked.join(' '));
    wire.answer("7");
    ticks(4);
    check(frames.isEmpty() && wire.asked.size() == 1, "read-back: the answer kept until the second can be there");
    wire.answer("7");
    check(frames == QByteArrayList { "7" }, "read-back: one answer for it, " + frames.join(' '));
  }
  {
    // a question the device does not know
    const auto decoder = DmmDecoder::getInstance(FrameFormat::OwonXDM);
    check(decoder->answerWaitMs() == 0, "nothing asked, nothing to wait for");
    int waited = 0;
    int asked = 0;
    for (int i = 0; i < 200; ++i)
      if (decoder->pollRequest() == "FUNC?\n")
      {
        ++asked;
        waited += decoder->answerWaitMs() > 0;
      }
      else
      {
        check(decoder->answerWaitMs() >= 1000, "a question that is answered is waited for");
        decoder->decode("1.5\n", 0);
        check(decoder->lateAnswers() == 0, "an answer: none is late");
      }
    check(asked > 4 && waited == 3, QString("FUNC? never answered: waited for %1 times of %2").arg(waited).arg(asked));
  }

  // --- 8c2. a command that has to settle (the 34401A's function key): its
  //          question follows after the wait, no other one between; an off
  //          does not wait, a port closed drops the question ---
  {
    FrameReader reader(nullptr);
    QBuffer port;
    port.open(QIODevice::ReadWrite);
    reader.setHandle(&port);
    const auto decoder = DmmDecoder::getInstance(FrameFormat::ScpiDmm);
    decoder->setModel("34401A *");
    auto *scpi = qobject_cast<DecoderScpi *>(decoder.get());
    reader.setDecoder(decoder);
    reader.startRead();
    auto tick = [&] { QMetaObject::invokeMethod(&reader, "timer"); };
    auto sent = [&] { return QString::fromLatin1(port.data()).simplified(); };
    // the error queue first (SYST:ERR?), answered here by hand
    auto empty = [&]
    {
      tick();
      decoder->decode("0,\"No error\"\n", 0);
      reader.setHandle(&port);   // as after its frame: the next request may go
      reader.startRead();
      port.buffer().clear();
      port.seek(0);
    };
    check(scpi->pressKey("ohm"), "34401A: the key");
    empty();
    QElapsedTimer since;
    since.start();
    tick();
    check(sent() == "CONF:RES", "34401A: the command alone, sent " + sent());
    reader.startRead();   // MeterConnection's second
    for (int i = 0; i < 4; ++i)
      tick();
    check(sent() == "CONF:RES", "34401A: nothing else while it settles, sent " + sent());
    scpi->queueUrgent("OUTP?", "OUTP OFF", false);
    tick();
    check(sent() == "CONF:RES OUTP OFF", "an off does not wait, sent " + sent());
    check(waitFor([&] { return sent().endsWith("CONF?"); }, 2000) && since.elapsed() >= 490,
          QString("then its question, after %1 ms").arg(since.elapsed()));
    check(sent() == "CONF:RES OUTP OFF CONF?", "once, sent " + sent());

    scpi->connectionClosed();
    reader.setHandle(&port);
    reader.startRead();
    check(scpi->pressKey("dcv"), "the key again");
    empty();
    tick();
    const QString before = sent();
    check(before.endsWith("CONF:VOLT:DC"), "its command, sent " + before);
    reader.setHandle(nullptr);
    scpi->connectionClosed();
    waitFor([] { return false; }, 700);
    check(sent() == before && decoder->pollRequest() == "CONF?\n", "the port closed: the question dropped, the plan free");
  }

  // --- 8d. Keysight U12xx: polled every 200 ms; CONF? has no frame of its
  //          own, FETC? follows two ticks later, not only on the next second ---
  {
    QTcpServer bench;
    check(bench.listen(QHostAddress::LocalHost, 0), "keysight server listens");
    QTcpSocket *client = nullptr;
    QByteArray received;
    int confs = 0, fetches = 0;
    QObject::connect(&bench, &QTcpServer::newConnection, [&]
    {
      client = bench.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, [&]
      {
        received += client->readAll();
        for (int at; (at = received.indexOf("\n\r\n")) >= 0; received.remove(0, at + 3))
        {
          const QByteArray command = received.left(at);
          if (command.endsWith("CONF?"))   // the first after RFC 2217 negotiation bytes
          {
            ++confs;
            client->write("\"VOLT:DC +6.000000E+00,+1.000000E-04\"\r\n");
          }
          else if (command.endsWith("FETC?"))
          {
            ++fetches;
            // a turn of the rotary switch after the third value: CONF? again
            client->write(fetches == 4 ? "*3\r\n+1.20000000E+00\r\n" : "+1.20000000E+00\r\n");
          }
          client->flush();
        }
      });
    });

    MeterConnection meter(nullptr);
    DmmDecoder::DMMInfo info;
    info.baud = 9600;
    info.bits = 8;
    meter.setDmmInfo(info);
    meter.setFormat(FrameFormat::KeysightU12xx);
    meter.setDevice(QString("RFC2217 127.0.0.1:%1").arg(bench.serverPort()));
    int readings = 0;
    QObject::connect(&meter, &MeterConnection::value, [&] { ++readings; });
    check(meter.open(), "keysight open()");
    check(waitFor([&] { return readings >= 10; }, 4000), QString("keysight: 10 readings at 5 Hz, got %1").arg(readings));
    check(confs >= 2, QString("keysight: CONF? at the start and after the switch: %1").arg(confs));
    meter.close();
  }

#ifdef Q_OS_UNIX
  // --- 9. sigrok-cli without blocking: a fake one (shell script) ---
  // open() does not wait for it to start, close() not for it to end; one that
  // fails or exits is a lost port with its reason
  {
    QTemporaryDir dir;
    auto script = [&](const QString &name, const QByteArray &body)
    {
      QFile f(dir.filePath(name));
      check(f.open(QIODevice::WriteOnly), "write " + name);
      f.write("#!/bin/sh\n" + body);
      f.close();
      f.setPermissions(f.permissions() | QFile::ExeOwner);
      return f.fileName();
    };
    DmmDecoder::DMMInfo sigInfo = info;

    sigInfo.sigrokExe = script("running", "echo '" + frame("1.250").trimmed() + "'\nexec sleep 30\n");
    MeterConnection running(nullptr);
    running.setDmmInfo(sigInfo);
    running.setFormat(FrameFormat::Sigrok);
    running.setDevice("SIGROK fake");
    QString runningVal;
    QObject::connect(&running, &MeterConnection::value, [&](double, const QString &val) { runningVal = val; });
    check(running.open(), "sigrok open()");
    check(waitFor([&] { return runningVal == "1.250"; }, 3000), "sigrok reading 1.250: " + runningVal);
    QElapsedTimer closing;
    closing.start();
    running.close();
    check(closing.elapsed() < 200, QString("sigrok close() does not wait (%1 ms)").arg(closing.elapsed()));

    sigInfo.sigrokExe = script("failing", "echo 'No devices found.' >&2\nexit 1\n");
    MeterConnection failing(nullptr);
    failing.setDmmInfo(sigInfo);
    failing.setFormat(FrameFormat::Sigrok);
    failing.setReconnectInterval(0);
    failing.setDevice("SIGROK fake");
    check(failing.open(), "sigrok open() of a failing sigrok-cli");
    check(waitFor([&] { return failing.linkState() == MeterConnection::LinkState::Error; }, 3000),
          QString("exited sigrok-cli -> Error (is %1)").arg(name(failing.linkState())));
    check(failing.errorString().contains("No devices found."), "sigrok's reason: " + failing.errorString());
    failing.close();

    sigInfo.sigrokExe = dir.filePath("missing");
    MeterConnection missing(nullptr);
    missing.setDmmInfo(sigInfo);
    missing.setFormat(FrameFormat::Sigrok);
    missing.setReconnectInterval(0);
    missing.setDevice("SIGROK fake");
    check(missing.open(), "sigrok open() of a missing sigrok-cli");
    check(waitFor([&] { return missing.linkState() == MeterConnection::LinkState::Error; }, 3000),
          QString("missing sigrok-cli -> Error (is %1)").arg(name(missing.linkState())));
    check(missing.errorString().contains("missing"), "names the program: " + missing.errorString());
    missing.close();
  }
#endif

  if (failed == 0)
    qInfo() << "All MeterConnection link state tests passed.";
  else
    qWarning() << failed << "DMM link state test(s) failed.";
  return failed == 0 ? 0 : 1;
}
