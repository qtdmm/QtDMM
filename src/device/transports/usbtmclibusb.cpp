// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/transports/usbtmclibusb.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QThread>

#include <libusb.h>

namespace
{
constexpr uint8_t kClassTmc = 0xfe;
constexpr uint8_t kSubclassTmc = 0x03;
constexpr int     kSliceMs = 100;        ///< a read waits this long at once, then looks at stop
constexpr int     kReadSize = 65536;     ///< a multiple of every packet size
constexpr uint32_t kMaxAnswer = kReadSize - UsbTmcFraming::kHeader;
// bmRequestType: class request to the interface, device to host
constexpr uint8_t kClassIn = uint8_t(LIBUSB_ENDPOINT_IN) | uint8_t(LIBUSB_REQUEST_TYPE_CLASS) | uint8_t(LIBUSB_RECIPIENT_INTERFACE);

/// What "usb:5345:1235[:serial]" or "/dev/usbtmcN" names.
struct Wanted
{
  quint16 vid = 0, pid = 0;
  QString serial;
  int     bus = -1, address = -1;   ///< /dev/usbtmcN: from sysfs
  bool    valid = false;
};

Wanted wanted(const QString &path)
{
  Wanted w;
  if (path.startsWith(QLatin1String("usb:")))
  {
    const QStringList parts = path.mid(4).split(':');
    bool okV = false, okP = false;
    if (parts.size() >= 2)
    {
      w.vid = quint16(parts[0].toUInt(&okV, 16));
      w.pid = quint16(parts[1].toUInt(&okP, 16));
    }
    if (parts.size() >= 3)
      w.serial = parts.mid(2).join(':');
    w.valid = okV && okP;
    return w;
  }
  // /dev/usbtmcN: the USB device above the interface in sysfs
  const QString iface = QFileInfo(QStringLiteral("/sys/class/usbmisc/%1/device").arg(QFileInfo(path).fileName())).canonicalFilePath();
  if (iface.isEmpty())
    return w;
  const QString dir = QFileInfo(iface).path();
  auto read = [&dir](const char *file)
  {
    QFile f(dir + '/' + QLatin1String(file));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
  };
  bool okB = false, okA = false;
  w.bus = read("busnum").toInt(&okB);
  w.address = read("devnum").toInt(&okA);
  w.valid = okB && okA;
  return w;
}

/// The USB-TMC interface of @p dev and its endpoints; false when it has none.
struct Interface
{
  int     number = -1;
  uint8_t bulkIn = 0, bulkOut = 0;
  int     packet = 64;
};

bool tmcInterface(libusb_device *dev, Interface *out)
{
  libusb_config_descriptor *config = nullptr;
  if (libusb_get_active_config_descriptor(dev, &config) != 0 && libusb_get_config_descriptor(dev, 0, &config) != 0)
    return false;
  bool found = false;
  for (int i = 0; i < config->bNumInterfaces && !found; ++i)
  {
    if (config->interface[i].num_altsetting < 1)
      continue;
    const libusb_interface_descriptor &alt = config->interface[i].altsetting[0];
    if (alt.bInterfaceClass != kClassTmc || alt.bInterfaceSubClass != kSubclassTmc)
      continue;
    Interface f;
    f.number = alt.bInterfaceNumber;
    for (int e = 0; e < alt.bNumEndpoints; ++e)
    {
      const libusb_endpoint_descriptor &ep = alt.endpoint[e];
      if ((ep.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) != LIBUSB_TRANSFER_TYPE_BULK)
        continue;
      if (ep.bEndpointAddress & LIBUSB_ENDPOINT_IN)
      {
        f.bulkIn = ep.bEndpointAddress;
        f.packet = qMax(8, int(ep.wMaxPacketSize & 0x7ff));
      }
      else
        f.bulkOut = ep.bEndpointAddress;
    }
    if (f.bulkIn && f.bulkOut)
    {
      *out = f;
      found = true;
    }
  }
  libusb_free_config_descriptor(config);
  return found;
}

QString stringOf(libusb_device_handle *h, uint8_t index)
{
  if (!index)
    return {};
  unsigned char text[256];
  const int n = libusb_get_string_descriptor_ascii(h, index, text, sizeof(text));
  return n > 0 ? QString::fromLatin1(reinterpret_cast<const char *>(text), n).trimmed() : QString();
}

QString serialOf(libusb_device *dev, const libusb_device_descriptor &d)
{
  libusb_device_handle *h = nullptr;
  if (!d.iSerialNumber || libusb_open(dev, &h) != 0)
    return {};
  const QString serial = stringOf(h, d.iSerialNumber);
  libusb_close(h);
  return serial;
}

/// The device @p w names in @p ctx (referenced: libusb_unref_device()), or nullptr.
libusb_device *find(libusb_context *ctx, const Wanted &w, Interface *iface)
{
  libusb_device **list = nullptr;
  const ssize_t n = libusb_get_device_list(ctx, &list);
  libusb_device *found = nullptr;
  for (ssize_t i = 0; i < n && !found; ++i)
  {
    libusb_device *dev = list[i];
    libusb_device_descriptor d {};
    if (libusb_get_device_descriptor(dev, &d) != 0)
      continue;
    if (w.bus >= 0)
    {
      if (libusb_get_bus_number(dev) != w.bus || libusb_get_device_address(dev) != w.address)
        continue;
    }
    else if (d.idVendor != w.vid || d.idProduct != w.pid || (!w.serial.isEmpty() && serialOf(dev, d) != w.serial))
      continue;
    if (tmcInterface(dev, iface))
      found = libusb_ref_device(dev);
  }
  libusb_free_device_list(list, 1);
  return found;
}

QString errorText(int code)
{
  return QString::fromLatin1(libusb_strerror(code));
}
}   // namespace

// ---------------------------------------------------------------- open, close

std::unique_ptr<InstrumentLink> UsbTmcLibusbLink::open(const QString &path, int timeoutMs, QString *error)
{
  const Wanted w = wanted(path);
  if (!w.valid)
  {
    // /dev/usbtmcN is gone while the usbtmc driver is detached (an earlier
    // run that ended without letting go): the ids still find it
    *error = path.startsWith(QLatin1String("/dev/"))
               ? QCoreApplication::translate("InstrumentDevice", "%1 is not there (the usbtmc driver lets go of it while libusb has it): choose the instrument as USBTMC usb:vendor:product.").arg(path)
               : QCoreApplication::translate("InstrumentDevice", "%1 is no USB-TMC instrument.").arg(path);
    return nullptr;
  }
  std::unique_ptr<UsbTmcLibusbLink> link(new UsbTmcLibusbLink());
  link->m_timeoutMs = timeoutMs;
  if (const int rc = libusb_init(&link->m_ctx); rc != 0)
  {
    link->m_ctx = nullptr;
    *error = QCoreApplication::translate("InstrumentDevice", "libusb: %1").arg(errorText(rc));
    return nullptr;
  }
  Interface iface;
  libusb_device *dev = find(link->m_ctx, w, &iface);
  if (!dev)
  {
    *error = QCoreApplication::translate("InstrumentDevice", "%1 is not plugged in.").arg(path);
    return nullptr;
  }
  const int rc = libusb_open(dev, &link->m_handle);
  libusb_unref_device(dev);
  if (rc != 0)
  {
    link->m_handle = nullptr;
    *error = rc == LIBUSB_ERROR_ACCESS ? QCoreApplication::translate("InstrumentDevice", "No access to %1: the user needs the right to the USB device.").arg(path)
                                       : QCoreApplication::translate("InstrumentDevice", "Cannot open %1: %2").arg(path, errorText(rc));
    return nullptr;
  }
  // a kernel driver (Linux: usbtmc) lets go while we have it, and gets it back
  libusb_set_auto_detach_kernel_driver(link->m_handle, 1);
  if (const int claim = libusb_claim_interface(link->m_handle, iface.number); claim != 0)
  {
    *error = claim == LIBUSB_ERROR_BUSY ? QCoreApplication::translate("InstrumentDevice", "%1 is in use by another program.").arg(path)
                                        : QCoreApplication::translate("InstrumentDevice", "Cannot open %1: %2").arg(path, errorText(claim));
    return nullptr;
  }
  link->m_interface = iface.number;
  link->m_bulkIn = iface.bulkIn;
  link->m_bulkOut = iface.bulkOut;
  link->m_packet = iface.packet;
  link->clear();
  return link;
}

UsbTmcLibusbLink::~UsbTmcLibusbLink()
{
  if (m_handle)
  {
    if (m_interface >= 0)
    {
      libusb_release_interface(m_handle, m_interface);   // auto-detach: the kernel driver comes back
      // also when it was not there when we came: an earlier QtDMM ended
      // without letting go (SIGTERM, a crash) left the usbtmc driver off.
      // BUSY when it is back already, NOT_SUPPORTED where there is none
      libusb_attach_kernel_driver(m_handle, m_interface);
    }
    libusb_close(m_handle);
  }
  if (m_ctx)
    libusb_exit(m_ctx);
}

void UsbTmcLibusbLink::clear()
{
  unsigned char status[2] = {};
  if (libusb_control_transfer(m_handle, kClassIn, UsbTmcFraming::InitiateClear, 0, uint16_t(m_interface), status, 1,
                              unsigned(m_timeoutMs)) == 1
      && status[0] == UsbTmcFraming::Success)
  {
    for (int i = 0; i < 20; ++i)
    {
      if (libusb_control_transfer(m_handle, kClassIn, UsbTmcFraming::CheckClearStatus, 0, uint16_t(m_interface), status, 2,
                                  unsigned(m_timeoutMs)) != 2
          || status[0] != UsbTmcFraming::Pending)
        break;
      // bmClear bit 0: the instrument has data in the bulk-IN FIFO, read it away
      if (status[1] & 1)
      {
        unsigned char away[512];
        int got = 0;
        libusb_bulk_transfer(m_handle, m_bulkIn, away, sizeof(away), &got, kSliceMs);
      }
      else
        QThread::msleep(kSliceMs);
    }
  }
  libusb_clear_halt(m_handle, m_bulkOut);
  m_framing.reset();
}

// ---------------------------------------------------------------- messages

bool UsbTmcLibusbLink::send(const QByteArray &bytes, bool *gone)
{
  int done = 0;
  const int rc = libusb_bulk_transfer(m_handle, m_bulkOut, reinterpret_cast<unsigned char *>(const_cast<char *>(bytes.constData())),
                                      int(bytes.size()), &done, unsigned(m_timeoutMs));
  if (rc == 0 && done == bytes.size())
    return true;
  m_error = errorText(rc == 0 ? LIBUSB_ERROR_IO : rc);
  *gone = rc == LIBUSB_ERROR_NO_DEVICE || rc == LIBUSB_ERROR_IO;
  if (rc == LIBUSB_ERROR_PIPE)
    libusb_clear_halt(m_handle, m_bulkOut);
  return false;
}

bool UsbTmcLibusbLink::write(const QByteArray &line, const std::atomic<bool> &)
{
  bool gone = false;
  // a command the instrument did not take (a halt, a timeout) is no reason
  // to give it up; only one that is gone is
  return send(m_framing.message(line + '\n'), &gone) || !gone;
}

QByteArray UsbTmcLibusbLink::read(bool *gone, const std::atomic<bool> &stop)
{
  *gone = false;
  if (!send(m_framing.request(kMaxAnswer), gone))
    return {};
  QByteArray buffer(kReadSize, '\0');
  QElapsedTimer waited;
  waited.start();
  while (!stop.load() && waited.elapsed() < m_timeoutMs)
  {
    int got = 0;
    const int rc = libusb_bulk_transfer(m_handle, m_bulkIn, reinterpret_cast<unsigned char *>(buffer.data()),
                                        kReadSize - kReadSize % m_packet, &got, kSliceMs);
    if (rc != 0 && rc != LIBUSB_ERROR_TIMEOUT)
    {
      m_error = errorText(rc);
      *gone = rc == LIBUSB_ERROR_NO_DEVICE || rc == LIBUSB_ERROR_IO;
      if (rc == LIBUSB_ERROR_PIPE)
        libusb_clear_halt(m_handle, m_bulkIn);
      m_framing.reset();
      return {};
    }
    if (got == 0)
      continue;
    switch (m_framing.take(QByteArrayView(buffer.constData(), got)))
    {
      case UsbTmcFraming::In::Done:
        return m_framing.answer();
      case UsbTmcFraming::In::More:
        if (!send(m_framing.request(kMaxAnswer), gone))
          return {};
        break;
      case UsbTmcFraming::In::Incomplete:
      case UsbTmcFraming::In::WrongTag:   // the late answer of an earlier question
      case UsbTmcFraming::In::Bad:
        break;
    }
  }
  m_framing.reset();
  return {};
}

void UsbTmcLibusbLink::noAnswer()
{
  // nothing to clear: a late answer carries an earlier bTag and is dropped
}

// ---------------------------------------------------------------- the instruments plugged in

QStringList UsbTmcLibusbLink::instruments()
{
  QStringList ids;
  libusb_context *ctx = nullptr;
  if (libusb_init(&ctx) != 0)
    return ids;
  libusb_device **list = nullptr;
  const ssize_t n = libusb_get_device_list(ctx, &list);
  struct Found
  {
    quint16 vid, pid;
    QString serial;
  };
  QList<Found> found;
  QHash<quint32, int> alike;
  for (ssize_t i = 0; i < n; ++i)
  {
    libusb_device_descriptor d {};
    Interface iface;
    if (libusb_get_device_descriptor(list[i], &d) != 0 || !tmcInterface(list[i], &iface))
      continue;
    found.append({ d.idVendor, d.idProduct, serialOf(list[i], d) });
    ++alike[(quint32(d.idVendor) << 16) | d.idProduct];
  }
  libusb_free_device_list(list, 1);
  libusb_exit(ctx);
  for (const Found &f : found)
  {
    QString id = QStringLiteral("usb:%1:%2").arg(f.vid, 4, 16, QLatin1Char('0')).arg(f.pid, 4, 16, QLatin1Char('0'));
    if (alike.value((quint32(f.vid) << 16) | f.pid) > 1 && !f.serial.isEmpty())
      id += ':' + f.serial;
    ids << id;
  }
  return ids;
}

UsbTmcLibusbLink::Strings UsbTmcLibusbLink::strings(const QString &path)
{
  Strings s;
  const Wanted w = wanted(path);
  libusb_context *ctx = nullptr;
  if (!w.valid || libusb_init(&ctx) != 0)
    return s;
  Interface iface;
  if (libusb_device *dev = find(ctx, w, &iface))
  {
    libusb_device_descriptor d {};
    libusb_get_device_descriptor(dev, &d);
    s.vid = d.idVendor;
    s.pid = d.idProduct;
    libusb_device_handle *h = nullptr;
    if (libusb_open(dev, &h) == 0)
    {
      s.manufacturer = stringOf(h, d.iManufacturer);
      s.product = stringOf(h, d.iProduct);
      libusb_close(h);
    }
    libusb_unref_device(dev);
  }
  libusb_exit(ctx);
  return s;
}
