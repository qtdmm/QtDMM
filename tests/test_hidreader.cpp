// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// R32-01: HIDSerialDevice against a fake hidapi (defined here, so no cable
// is needed; registered for ELF platforms only, where these definitions
// take the place of the shared library's). hidapi is not thread-safe per
// handle: every call on an open handle must come from the reader thread,
// and nothing may touch it after hid_close(). A polled meter writes every
// millisecond; then the cable is pulled.

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTimer>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <thread>

#include "device/transports/hidserial.h"
#include "testutil.h"

namespace
{
std::atomic<bool> g_unplugged{ false };
std::atomic<int> g_writes{ 0 }, g_wrongThread{ 0 }, g_afterClose{ 0 };
std::mutex g_mutex;
std::set<const void *> g_closed;   // under g_mutex
QByteArray g_path;

void touch(const void *dev, std::thread::id *owner)
{
  {
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (g_closed.count(dev))
      ++g_afterClose;
  }
  // the first call after opening that is not the setup sets the owner
  if (*owner == std::thread::id())
    *owner = std::this_thread::get_id();
  else if (*owner != std::this_thread::get_id())
    ++g_wrongThread;
}
}

struct hid_device_
{
  std::thread::id reader;   // the thread of the first read
  int reads = 0;
};

extern "C" {
int hid_init(void) { return 0; }
struct hid_device_info *hid_enumerate(unsigned short, unsigned short)
{
  auto *d = static_cast<hid_device_info *>(calloc(1, sizeof(hid_device_info)));
  d->path = strdup(g_path.constData());
  d->vendor_id = 0x10c4;
  d->product_id = 0xea80;
  return d;
}
void hid_free_enumeration(struct hid_device_info *devs)
{
  while (devs)
  {
    hid_device_info *n = devs->next;
    free(devs->path);
    free(devs);
    devs = n;
  }
}
hid_device *hid_open_path(const char *)
{
  auto *dev = new hid_device_;
  const std::lock_guard<std::mutex> lock(g_mutex);
  g_closed.erase(dev);   // the address of one closed before, given again
  return dev;
}
int hid_read_timeout(hid_device *dev, unsigned char *data, size_t length, int milliseconds)
{
  touch(dev, &dev->reader);
  std::this_thread::sleep_for(std::chrono::milliseconds(g_unplugged ? 0 : std::min(milliseconds, 3)));
  if (g_unplugged)
    return -1;
  if (length >= 2)
    ++dev->reads;
  if (length >= 2 && dev->reads % 4 == 0)
  {
    memset(data, 0, length);
    data[0] = 1;   // CP2110: report id = byte count
    data[1] = '0';
    return 2;
  }
  return 0;
}
int hid_write(hid_device *dev, const unsigned char *, size_t length)
{
  touch(dev, &dev->reader);
  ++g_writes;
  return g_unplugged ? -1 : int(length);
}
int hid_send_feature_report(hid_device *, const unsigned char *, size_t length) { return int(length); }   // setup, before the reader
const wchar_t *hid_error(hid_device *dev)
{
  if (dev)
    touch(dev, &dev->reader);
  return L"No such device";
}
void hid_close(hid_device *dev)
{
  if (!dev)
    return;
  {
    const std::lock_guard<std::mutex> lock(g_mutex);
    g_closed.insert(dev);   // the address stays marked: a use after close is counted
  }
  dev->~hid_device_();
  ::operator delete(static_cast<void *>(dev));
}
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir tmp;
  g_path = (tmp.path() + "/fakehid0").toUtf8();
  QFile(QString::fromUtf8(g_path)).open(QIODevice::WriteOnly);   // for the canonical path
  int opened = 0, closed = 0;
  for (int c = 0; c < 10; ++c)
  {
    g_unplugged = false;
    DmmDecoder::DMMInfo info;
    info.baud = 9600;
    info.bits = 8;
    info.stopBits = 1;
    HIDSerialDevice dev(info, "HID 0x10c4:0xea80 " + QString::fromUtf8(g_path));
    if (!dev.open(QIODevice::ReadWrite))
      continue;
    ++opened;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&dev] { if (dev.isOpen()) dev.write("\xAB\xCD\x03\x5E\x01\xD9"); });
    poll.start(1);
    waitFor([] { return false; }, 40);
    g_unplugged = true;   // the cable pulled
    closed += waitFor([&dev] { return !dev.isOpen(); }, 1000) ? 1 : 0;
    waitFor([] { return false; }, 20);
  }
  check(opened == 10 && closed == 10, QString("opened %1, closed after the pull %2").arg(opened).arg(closed));
  check(g_writes > 0, QString("the polls reached the cable: %1 writes").arg(g_writes.load()));
  check(g_wrongThread == 0, QString("every call on the handle from the reader thread: %1 from another").arg(g_wrongThread.load()));
  check(g_afterClose == 0, QString("nothing after hid_close(): %1 calls").arg(g_afterClose.load()));
  if (failed == 0)
    qInfo() << "All HID reader tests passed.";
  return failed == 0 ? 0 : 1;
}
