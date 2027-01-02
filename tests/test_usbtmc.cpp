// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// InstrumentDevice on USB-TMC against a pseudo terminal standing in for /dev/usbtmcN (the
// ioctl of the usbtmc driver fails there, so the device waits with poll()):
// a question is written and its answer read, an answer without a line end
// gets an LF, a command without "?" is only written, two lines are two
// messages, the instrument going away ends the device with finished().
// The port entry, its type, and the udev rule's USB-TMC line.
// A DM40 with opendm40 that settles for seconds after a change of function.

#include <QCoreApplication>
#include <QFile>
#include <QSocketNotifier>
#include <QTimer>

#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <termios.h>
#include <unistd.h>

#include "device/discovery/discovery.h"
#include "device/meterconnection.h"
#include "device/transport.h"
#include "device/instrument/instrumentdevice.h"
#include "device/transports/usbtmc.h"
#include "testutil.h"

namespace
{
/// What the instrument side received within @p ms, as text.
QByteArray received(int master, int ms = 1000)
{
  QByteArray got;
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms)
  {
    pollfd p { master, POLLIN, 0 };
    if (::poll(&p, 1, 20) > 0)
    {
      char buf[256];
      const ssize_t n = ::read(master, buf, sizeof(buf));
      if (n > 0)
        got.append(buf, n);
      if (got.endsWith('\n'))
        break;
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
  }
  return got;
}

void answer(int master, const QByteArray &bytes)
{
  check(::write(master, bytes.constData(), size_t(bytes.size())) == bytes.size(), "the instrument answers");
}

/// A pair of pseudo terminals, the instrument's side and its name for us.
bool openPty(int *master, int *slave, QString *name)
{
  char buffer[256] = {};
  if (::openpty(master, slave, buffer, nullptr, nullptr) != 0)
    return false;
  termios raw {};
  ::tcgetattr(*slave, &raw);
  ::cfmakeraw(&raw);
  ::tcsetattr(*slave, TCSANOW, &raw);
  *name = QString::fromLocal8Bit(buffer);
  return true;
}

/// A DM40 with opendm40: 1.2 V, or 4700 Ohm. READ? waits until the function
/// has settled; a message that comes meanwhile takes its answer away.
class FakeDM40 : public QObject
{
public:
  explicit FakeDM40(int master) : m_master(master), m_notifier(master, QSocketNotifier::Read)
  {
    connect(&m_notifier, &QSocketNotifier::activated, this, [this] { receive(); });
    m_reply.setSingleShot(true);
    connect(&m_reply, &QTimer::timeout, this, [this] { answer(m_master, m_pending); });
  }
  /// Somebody turns the meter to another function.
  void turn(bool ohm, int settleMs)
  {
    m_ohm = ohm;
    m_settleMs = settleMs;
    m_since.start();
  }
  int interrupted = 0;
  int keySettleMs = 0;

private:
  void receive()
  {
    char buffer[1024];
    const ssize_t n = ::read(m_master, buffer, sizeof(buffer));
    if (n <= 0)
      return;
    m_in.append(buffer, n);
    for (qsizetype end = m_in.indexOf('\n'); end >= 0; end = m_in.indexOf('\n'))
    {
      const QByteArray message = m_in.left(end);
      m_in.remove(0, end + 1);
      take(message);
    }
  }
  void take(const QByteArray &message)
  {
    if (m_reply.isActive())
    {
      m_reply.stop();
      ++interrupted;
    }
    if (message.contains("CONF:"))
      turn(message.contains("CONF:RES"), keySettleMs);
    const QByteArray conf = m_ohm ? "\"RES +6.000000E+03,+1.000000E-01\"" : "\"VOLT +6.000000E+00,+1.000000E-05\"";
    if (message == "CONF?")
      answer(m_master, conf + '\n');
    else if (message == "SYST:ERR?")
      answer(m_master, "0,\"No error\"\n");
    else if (message.contains("READ?"))
    {
      m_pending = conf + ";C;1;1;1;1;1;0;" + (m_ohm ? "+4.700000E+03" : "+1.200000E+00") + ";AUTO,+6.000000E+00;AUTO,+6.000000E-02;DC;DC\n";
      m_reply.start(m_since.isValid() ? int(qMax(qint64(50), m_settleMs - m_since.elapsed())) : 50);
    }
  }

  int m_master;
  QSocketNotifier m_notifier;
  QTimer m_reply;
  QElapsedTimer m_since;
  QByteArray m_in, m_pending;
  bool m_ohm = false;
  int m_settleMs = 0;
};

/// The settling DM40: no wrong value, no "no data" within the time the
/// reference gives.
void testSettling()
{
  int master = -1, slave = -1;
  QString name;
  if (!openPty(&master, &slave, &name))
  {
    check(false, "a pseudo terminal for the DM40");
    return;
  }
  FakeDM40 fake(master);
  MeterConnection meter(nullptr);
  DmmDecoder::DMMInfo info;
  info.baud = 9600;
  info.bits = 8;
  info.vendor = "Alientek";
  info.model = "DM40C *";
  info.protocol = FrameFormat::OpenDM40;
  meter.setDmmInfo(info);
  meter.setFormat(FrameFormat::OpenDM40);
  meter.setTimeout(1000);
  meter.setReconnectInterval(0);
  meter.setDevice("USBTMC " + name);
  QString last;
  QStringList wrong;
  int lost = 0;
  QObject::connect(&meter, &MeterConnection::value, [&](double, const QString &val, const QString &unit)
  {
    last = val + ' ' + unit;
    if (last != "1.20000 V" && last != "4.7000 kOhm")
      wrong << last;
  });
  QObject::connect(&meter, &MeterConnection::linkStateChanged, [&](MeterConnection::LinkState s)
  {
    if (s == MeterConnection::LinkState::Timeout || s == MeterConnection::LinkState::Error)
      ++lost;
  });
  check(meter.open(), "DM40: opens: " + meter.errorString());
  check(waitFor([&] { return last == "1.20000 V"; }, 3000), "DM40: volts: " + last);

  last.clear();
  fake.turn(true, 3900);
  check(waitFor([&] { return last == "4.7000 kOhm"; }, 6000), "DM40: turned to ohms, settled in 3.9 s: " + last);
  check(lost == 0 && fake.interrupted == 0, QString("DM40: waited for it: %1 times no data, %2 questions interrupted").arg(lost).arg(fake.interrupted));

  last.clear();
  fake.keySettleMs = 3400;
  check(meter.sendKey("dcv"), "DM40: the DCV key");
  check(waitFor([&] { return last == "1.20000 V"; }, 8000), "DM40: volts by the key: " + last);
  check(lost == 0, QString("DM40: no \"no data\" after the key: %1").arg(lost));

  // longer than one question waits: asked again, and still no "no data"
  last.clear();
  fake.turn(true, 6500);
  check(waitFor([&] { return last == "4.7000 kOhm"; }, 10000), "DM40: settled in 6.5 s: " + last);
  check(lost == 0, QString("DM40: no \"no data\" meanwhile: %1").arg(lost));
  check(waitFor([&] { return meter.linkState() == MeterConnection::LinkState::Connected; }, 1000), "DM40: connected again");
  check(wrong.isEmpty(), "DM40: no wrong value: " + wrong.join(", "));

  // closed while it waits for an answer
  fake.turn(false, 4000);
  waitFor([] { return false; }, 500);
  QElapsedTimer closing;
  closing.start();
  meter.close();
  check(closing.elapsed() < 1000, QString("DM40: closed while it settles: %1 ms").arg(closing.elapsed()));
  ::close(slave);
  ::close(master);
}
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  // the port entry and its type
  check(UsbTmc::pathForEntry("USBTMC /dev/usbtmc0") == "/dev/usbtmc0", "entry: the path after USBTMC");
  check(UsbTmc::pathForEntry("/dev/usbtmc1") == "/dev/usbtmc1", "entry: a bare path");
  check(Transport::str2portType("usbtmc") == Transport::PortType::Instrument, "port type usbtmc: an instrument");
  check(udevRules().contains("KERNEL==\"usbtmc*\""), "udev rules: the USB-TMC line");
  QStringList ports;
  UsbTmc::availablePorts(ports);   // whatever this machine has; must not fail
  for (const QString &p : ports)
    check(p.startsWith("USBTMC /dev/usbtmc"), "listed as USBTMC /dev/usbtmcN: " + p);

  int master = -1, slave = -1;
  QString name;
  if (!openPty(&master, &slave, &name))
  {
    qWarning() << "no pseudo terminal";
    return 1;
  }

  InstrumentDevice device(QStringLiteral("USBTMC ") + name);
  bool gone = false;
  QObject::connect(&device, &InstrumentDevice::finished, [&gone] { gone = true; });
  check(device.open(QIODevice::ReadWrite), "opens the pseudo terminal: " + device.errorString());

  // a question and its answer, which gets an LF
  device.write("MEAS:ALL:INFO?\n");
  check(received(master) == "MEAS:ALL:INFO?\n", "the question is written with an LF");
  answer(master, "1.000 2.000 2.000 0 0 0 1");
  check(waitFor([&] { return device.bytesAvailable() > 0; }), "the answer arrives");
  waitFor([&] { return device.bytesAvailable() >= 26; }, 300);
  check(device.readAll() == "1.000 2.000 2.000 0 0 0 1\n", "the answer with an LF added");

  // a command: written, no answer awaited; the question after it is answered
  device.write("SYST:LOC\n");
  check(received(master) == "SYST:LOC\n", "a command is written");
  device.write("CONF:ALL?\n");
  check(received(master) == "CONF:ALL?\n", "the next question follows at once");
  answer(master, "VOLT:DC,+0.0011V,AUTO,2V\n");
  check(waitFor([&] { return device.bytesAvailable() > 0; }), "its answer arrives");
  waitFor([&] { return device.bytesAvailable() >= 25; }, 300);
  check(device.readAll() == "VOLT:DC,+0.0011V,AUTO,2V\n", "an answer with its own LF stays as it is");

  // two questions at once: two messages, each answered in turn
  device.write("*IDN?\nOUTP?\n");
  check(received(master) == "*IDN?\n", "the first line alone");
  answer(master, "OWON,SPM6103,1,FV:V1.0\n");
  check(received(master) == "OUTP?\n", "the second line after the first answer");
  answer(master, "1\n");
  check(waitFor([&] { return device.bytesAvailable() >= 25; }), "both answers arrive");
  check(device.readAll() == "OWON,SPM6103,1,FV:V1.0\n1\n", "both answers in order");

  // no answer: nothing arrives, the device stays open
  device.write("MEAS?\n");
  check(received(master) == "MEAS?\n", "an unanswered question is written");
  waitFor([] { return false; }, 1300);
  check(device.isOpen() && !gone && device.bytesAvailable() == 0, "no answer within the timeout: still open, nothing read");

  // its answer comes after all, between two questions: not the next one's
  answer(master, "late\n");
  device.write("OUTP?\n");
  check(received(master) == "OUTP?\n", "the question after the one given up");
  answer(master, "1\n");
  check(waitFor([&] { return device.bytesAvailable() > 0; }), "its answer arrives after a late one");
  check(device.readAll() == "1\n", "the late answer is dropped");

  // a silent instrument: requests do not pile up behind the one waiting
  for (int i = 0; i < 10; ++i)
    device.write("MEAS?\n");
  check(received(master, 400) == "MEAS?\n", "silent: the first request is written");
  waitFor([] { return false; }, 1200);
  check(received(master, 400) == "MEAS?\n", "then one queued request");
  waitFor([] { return false; }, 1200);
  check(received(master, 300).isEmpty(), "and no more: the others were dropped");

  // the instrument goes away
  ::close(master);
  device.write("MEAS?\n");
  check(waitFor([&] { return gone; }, 3000), "the instrument gone: finished()");
  check(!device.isOpen() && !device.errorString().isEmpty(), "closed, with the reason: " + device.errorString());
  ::close(slave);

  // a path that is no device
  InstrumentDevice none(QStringLiteral("USBTMC /dev/usbtmc-none"));
  check(!none.open(QIODevice::ReadWrite) && none.errorString().contains("/dev/usbtmc-none"), "no such device: its path in the error");

  testSettling();

  if (failed == 0)
    qInfo() << "All USB-TMC tests passed.";
  return failed == 0 ? 0 : 1;
}
