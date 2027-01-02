// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/transports/usbtmc.h"
#ifdef QTDMM_WITH_LIBUSB
#include "device/transports/usbtmclibusb.h"
#endif

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>

#ifdef Q_OS_LINUX
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/usb/tmc.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

// outside Q_OS_LINUX: the warnings are on every platform
Q_LOGGING_CATEGORY(lcUsbTmc, "qtdmm.usbtmc", QtWarningMsg)

namespace
{
#ifdef Q_OS_LINUX
constexpr int kSliceMs = 100;      ///< a wait for an answer looks at stop() this often (not on usbtmc)
constexpr int kChunk = 65536;      ///< read at once; a longer answer takes more reads
#endif
}

// ---------------------------------------------------------------- the kernel driver's file

#ifdef Q_OS_LINUX
namespace
{
/// /dev/usbtmcN of the kernel driver usbtmc: every write() one message,
/// one read() the whole answer or ETIMEDOUT; or a stream such as a pseudo
/// terminal (the tests), read with poll() until the line ends.
class FileLink final : public InstrumentLink
{
public:
  FileLink(int fd, bool usbtmc, int timeoutMs) : m_fd(fd), m_usbtmc(usbtmc), m_timeoutMs(timeoutMs) {}
  ~FileLink() override { ::close(m_fd); }

  bool write(const QByteArray &line, const std::atomic<bool> &) override
  {
    // a stream keeps an answer that came after its question was given up, and
    // each one after it would come one question late; the driver tells them apart
    if (!m_usbtmc)
      ::tcflush(m_fd, TCIFLUSH);
    const QByteArray out = line + '\n';
    qsizetype done = 0;
    while (done < out.size())
    {
      const ssize_t n = ::write(m_fd, out.constData() + done, size_t(out.size() - done));
      if (n < 0 && errno == EINTR)
        continue;
      if (n <= 0)
      {
        m_error = QString::fromLocal8Bit(std::strerror(errno));
        return false;
      }
      done += n;
    }
    return true;
  }

  QByteArray read(bool *gone, const std::atomic<bool> &stop) override
  {
    *gone = false;
    QByteArray bytes;
    char buffer[kChunk];
    if (m_usbtmc)
    {
      // one read is the whole answer, or as much as fits; the driver ends a
      // read without an answer after its timeout (ETIMEDOUT)
      for (;;)
      {
        const ssize_t n = ::read(m_fd, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR)
          continue;
        if (n < 0)
        {
          // no answer, or a stalled pipe the driver clears: not gone
          *gone = errno != ETIMEDOUT && errno != EPIPE && errno != EAGAIN;
          m_error = QString::fromLocal8Bit(std::strerror(errno));
          return bytes;
        }
        bytes.append(buffer, n);
        if (n < qsizetype(sizeof(buffer)))
          return bytes;
      }
    }
    // a stream: what comes until the line ends or the time is up
    for (int waited = 0; waited < m_timeoutMs && !stop.load(); waited += kSliceMs)
    {
      pollfd p { m_fd, POLLIN, 0 };
      const int ready = ::poll(&p, 1, kSliceMs);
      if (ready < 0 && errno == EINTR)
        continue;
      if (ready < 0 || (p.revents & (POLLERR | POLLNVAL)) || (p.revents & POLLHUP && !(p.revents & POLLIN)))
      {
        *gone = true;
        m_error = QString::fromLocal8Bit(std::strerror(EIO));
        return {};
      }
      if (ready == 0)
        continue;
      const ssize_t n = ::read(m_fd, buffer, sizeof(buffer));
      if (n <= 0)
      {
        *gone = true;
        m_error = QString::fromLocal8Bit(std::strerror(n == 0 ? EIO : errno));
        return {};
      }
      bytes.append(buffer, n);
      if (bytes.endsWith('\n'))
        break;
    }
    return bytes;
  }

  // One that is only late would come with the next question's read, and
  // every answer after it one question late (an OWON SDS215S after a
  // setting): the instrument's pending answer goes
  void noAnswer() override
  {
    if (m_usbtmc)
      ::ioctl(m_fd, USBTMC_IOCTL_CLEAR);
  }

  QString error() const override { return m_error; }

private:
  int     m_fd;
  bool    m_usbtmc;
  int     m_timeoutMs;   ///< for an answer of a stream (a pseudo terminal)
  QString m_error;
};
}   // namespace
#endif

// ---------------------------------------------------------------- the link

QString UsbTmc::pathForEntry(const QString &entry)
{
  const QString e = entry.trimmed();
  return e.section(' ', 0, 0).compare(QLatin1String("usbtmc"), Qt::CaseInsensitive) == 0 ? e.section(' ', 1).trimmed() : e;
}

bool UsbTmc::supported()
{
#if defined(Q_OS_LINUX) || defined(QTDMM_WITH_LIBUSB)
  return true;
#else
  return false;
#endif
}

#ifdef Q_OS_LINUX
namespace
{
/// The kernel driver's node of "usb:vid:pid[:serial]": the first with those
/// ids and, if given, that serial number; empty when none is plugged in.
QString nodeForIds(const QString &path)
{
  QStringList nodes;
  UsbTmc::availablePorts(nodes);
  const QStringList want = path.split(':');
  const QString serial = want.value(3);
  for (const QString &node : nodes)
  {
    const UsbTmc::Info i = UsbTmc::info(node);
    if (QString::number(i.vid, 16).rightJustified(4, '0') == want.value(1).toLower()
        && QString::number(i.pid, 16).rightJustified(4, '0') == want.value(2).toLower()
        && (serial.isEmpty() || i.serial == serial))
      return UsbTmc::pathForEntry(node);
  }
  return QString();
}
}   // namespace
#endif

std::unique_ptr<InstrumentLink> UsbTmc::openLink(const QString &path, int timeoutMs, QString *error)
{
  std::unique_ptr<InstrumentLink> link;
#ifdef QTDMM_WITH_LIBUSB
  // libusb where no kernel driver does the framing; on Linux on request
  bool viaLibusb = path.startsWith(QLatin1String("usb:"));
#ifdef Q_OS_LINUX
  viaLibusb = viaLibusb || qEnvironmentVariableIntValue("QTDMM_USBTMC_LIBUSB") != 0;
#else
  viaLibusb = true;
#endif
  if (viaLibusb)
    return UsbTmcLibusbLink::open(path, timeoutMs, error);
#endif
#ifdef Q_OS_LINUX
  if (!link)
  {
    // the kernel driver's node; for "usb:vid:pid[:serial]" the one of those ids
    QString file = path;
    if (path.startsWith(QLatin1String("usb:")))
    {
      file = nodeForIds(path);
      if (file.isEmpty())
      {
        *error = tr("No USB-TMC instrument %1 is plugged in.").arg(path);
        return nullptr;
      }
    }
    const int fd = ::open(QFile::encodeName(file).constData(), O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0)
    {
      const int err = errno;
      *error = err == EACCES ? tr("No access to %1: it needs the udev rule of QtDMM for USB-TMC instruments.").arg(file)
                             : tr("Cannot open %1: %2").arg(file, QString::fromLocal8Bit(std::strerror(err)));
      return nullptr;
    }
    // the usbtmc driver waits 5 s for an answer by default; a pseudo
    // terminal (the tests) does not know the request
    unsigned int timeout = unsigned(timeoutMs);
    const bool usbtmc = ::ioctl(fd, USBTMC_IOCTL_SET_TIMEOUT, &timeout) == 0;
    // an answer the instrument still holds (the last program quit while it
    // was asking: an OWON SDS215S then gives it to our first read and every
    // answer after comes one question late) goes
    if (usbtmc)
      ::ioctl(fd, USBTMC_IOCTL_CLEAR);
    link = std::make_unique<FileLink>(fd, usbtmc, timeoutMs);
  }
#endif
  if (!link)
    *error = tr("USB-TMC instruments cannot be read on this system yet (%1).").arg(path);
  return link;
}

// ---------------------------------------------------------------- ports

void UsbTmc::availablePorts(QStringList &portlist)
{
#ifdef Q_OS_LINUX
#ifdef QTDMM_WITH_LIBUSB
  // libusb on request: its entries only, the same instrument as /dev/usbtmcN
  // would be listed twice (and that node goes away while libusb has it)
  if (qEnvironmentVariableIntValue("QTDMM_USBTMC_LIBUSB") != 0)
  {
    for (const QString &id : UsbTmcLibusbLink::instruments())
      portlist << QStringLiteral("USBTMC ") + id;
    return;
  }
#endif
  const QStringList names = QDir(QStringLiteral("/dev")).entryList({ QStringLiteral("usbtmc*") }, QDir::System, QDir::Name);
  for (const QString &name : names)
    portlist << QStringLiteral("USBTMC /dev/") + name;
#elif defined(QTDMM_WITH_LIBUSB)
  for (const QString &id : UsbTmcLibusbLink::instruments())
    portlist << QStringLiteral("USBTMC ") + id;
#else
  Q_UNUSED(portlist)
#endif
}

UsbTmc::Info UsbTmc::info(const QString &path)
{
  Info i;
#ifdef QTDMM_WITH_LIBUSB
  if (pathForEntry(path).startsWith(QLatin1String("usb:")))
  {
    const UsbTmcLibusbLink::Strings s = UsbTmcLibusbLink::strings(pathForEntry(path));
    i.manufacturer = s.manufacturer;
    i.product = s.product;
    i.vid = s.vid;
    i.pid = s.pid;
    return i;
  }
#endif
#ifdef Q_OS_LINUX
  // /sys/class/usbmisc/usbtmc0/device is the interface; the USB device
  // with its ids and strings is the directory above it
  const QString name = QFileInfo(pathForEntry(path)).fileName();
  const QString iface = QFileInfo(QStringLiteral("/sys/class/usbmisc/%1/device").arg(name)).canonicalFilePath();
  if (iface.isEmpty())
    return i;
  const QString dir = QFileInfo(iface).path();
  auto read = [&dir](const char *file)
  {
    QFile f(dir + '/' + QLatin1String(file));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
  };
  i.manufacturer = read("manufacturer");
  i.product = read("product");
  i.serial = read("serial");
  i.vid = quint16(read("idVendor").toUInt(nullptr, 16));
  i.pid = quint16(read("idProduct").toUInt(nullptr, 16));
#else
  Q_UNUSED(path)
#endif
  return i;
}
