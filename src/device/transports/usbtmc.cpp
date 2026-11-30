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
#include <unistd.h>
#endif

// outside Q_OS_LINUX: the warnings are on every platform
Q_LOGGING_CATEGORY(lcUsbTmc, "qtdmm.usbtmc", QtWarningMsg)

namespace
{
constexpr int kTimeoutMs = 1000;   ///< for an answer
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
class FileLink final : public UsbTmcLink
{
public:
  FileLink(int fd, bool usbtmc) : m_fd(fd), m_usbtmc(usbtmc) {}
  ~FileLink() override { ::close(m_fd); }

  bool write(const QByteArray &line) override
  {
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
    for (int waited = 0; waited < kTimeoutMs && !stop.load(); waited += kSliceMs)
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
  QString m_error;
};
}   // namespace
#endif

// ---------------------------------------------------------------- worker

UsbTmcWorker::~UsbTmcWorker() = default;

void UsbTmcWorker::send(const QByteArray &message)
{
  struct Done
  {
    std::atomic<int> &count;
    ~Done() { --count; }
  } done { pending };
  for (const QByteArray &part : message.split('\n'))
  {
    const QByteArray line = part.trimmed();
    if (line.isEmpty())
      continue;
    if (m_stop.load())
      return;
    if (!m_link->write(line))
    {
      Q_EMIT failed(m_link->error());
      return;
    }
    // a command without "?" has no answer, and a read would wait for one
    if (!line.contains('?'))
      continue;
    bool gone = false;
    QByteArray bytes = m_link->read(&gone, m_stop);
    if (gone)
    {
      Q_EMIT failed(m_link->error());
      return;
    }
    if (bytes.isEmpty())
    {
      // no answer within the timeout: asked again later
      m_link->noAnswer();
      continue;
    }
    if (!bytes.endsWith('\n'))
      bytes.append('\n');
    Q_EMIT answer(bytes);
  }
}

// ---------------------------------------------------------------- device

UsbTmcDevice::UsbTmcDevice(QString device, QObject *parent) : BufferedDevice(parent), m_path(pathForEntry(device))
{
}

UsbTmcDevice::~UsbTmcDevice()
{
  close();
}

QString UsbTmcDevice::pathForEntry(const QString &entry)
{
  const QString e = entry.trimmed();
  return e.section(' ', 0, 0).compare(QLatin1String("usbtmc"), Qt::CaseInsensitive) == 0 ? e.section(' ', 1).trimmed() : e;
}

bool UsbTmcDevice::supported()
{
#if defined(Q_OS_LINUX) || defined(QTDMM_WITH_LIBUSB)
  return true;
#else
  return false;
#endif
}

bool UsbTmcDevice::open(OpenMode mode)
{
  if (m_isOpen)
    return true;
  std::unique_ptr<UsbTmcLink> link;
#ifdef QTDMM_WITH_LIBUSB
  // libusb where no kernel driver does the framing; on Linux on request
  bool viaLibusb = m_path.startsWith(QLatin1String("usb:"));
#ifdef Q_OS_LINUX
  viaLibusb = viaLibusb || qEnvironmentVariableIntValue("QTDMM_USBTMC_LIBUSB") != 0;
#else
  viaLibusb = true;
#endif
  if (viaLibusb)
  {
    QString error;
    link = UsbTmcLibusbLink::open(m_path, kTimeoutMs, &error);
    if (!link)
    {
      setErrorString(error);
      return false;
    }
  }
#endif
#ifdef Q_OS_LINUX
  if (!link)
  {
    const int fd = ::open(QFile::encodeName(m_path).constData(), O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0)
    {
      const int err = errno;
      setErrorString(err == EACCES ? tr("No access to %1: it needs the udev rule of QtDMM for USB-TMC instruments.").arg(m_path)
                                   : tr("Cannot open %1: %2").arg(m_path, QString::fromLocal8Bit(std::strerror(err))));
      return false;
    }
    // the usbtmc driver waits 5 s for an answer by default; a pseudo
    // terminal (the tests) does not know the request
    unsigned int timeout = kTimeoutMs;
    const bool usbtmc = ::ioctl(fd, USBTMC_IOCTL_SET_TIMEOUT, &timeout) == 0;
    // an answer the instrument still holds (the last program quit while it
    // was asking: an OWON SDS215S then gives it to our first read and every
    // answer after comes one question late) goes
    if (usbtmc)
      ::ioctl(fd, USBTMC_IOCTL_CLEAR);
    link = std::make_unique<FileLink>(fd, usbtmc);
  }
#endif
  if (!link)
  {
    setErrorString(tr("USB-TMC instruments cannot be read on this system yet (%1).").arg(m_path));
    return false;
  }

  clearBuffer();
  m_thread = new QThread(this);
  m_worker = new UsbTmcWorker(std::move(link));
  m_worker->moveToThread(m_thread);
  connect(this, &UsbTmcDevice::sendRequested, m_worker, &UsbTmcWorker::send, Qt::QueuedConnection);
  connect(m_worker, &UsbTmcWorker::answer, this, &UsbTmcDevice::onAnswer, Qt::QueuedConnection);
  connect(m_worker, &UsbTmcWorker::failed, this, &UsbTmcDevice::onFailed, Qt::QueuedConnection);
  m_thread->start();
  m_isOpen = true;
  return QIODevice::open(mode);
}

void UsbTmcDevice::close()
{
  const bool wasOpen = m_isOpen;
  m_isOpen = false;
  stopWorker();
  clearBuffer();
  if (wasOpen)
    QIODevice::close();
}

void UsbTmcDevice::stopWorker()
{
  if (!m_thread)
    return;
  m_worker->stop();
  m_thread->quit();
  // a read of the usbtmc driver ends within its timeout
  if (m_thread->wait(kTimeoutMs + 2000))
  {
    delete m_worker;   // closes the descriptor
    delete m_thread;
  }
  else
  {
    // should not happen; a leaked thread rather than a crash in it
    qCWarning(lcUsbTmc) << "USBTMC: worker thread did not stop";
    m_thread->setParent(nullptr);
  }
  m_worker = nullptr;
  m_thread = nullptr;
}

qint64 UsbTmcDevice::writeData(const char *data, qint64 len)
{
  if (!m_isOpen)
    return -1;
  // one waiting for its answer, one queued: a request more is dropped
  // (FrameReader asks again) instead of piling up behind a silent instrument
  if (m_worker->pending.load() >= 2)
    return len;
  ++m_worker->pending;
  Q_EMIT sendRequested(QByteArray(data, int(len)));
  return len;
}

qint64 UsbTmcDevice::readData(char *data, qint64 maxSize)
{
  if (!m_isOpen)
    return -1;
  return BufferedDevice::readData(data, maxSize);
}

void UsbTmcDevice::onAnswer(const QByteArray &bytes)
{
  if (!m_isOpen)
    return;
  if (!appendToBuffer(bytes))
  {
    onFailed(tr("Receive buffer limit exceeded."));
    return;
  }
  Q_EMIT readyRead();
}

void UsbTmcDevice::onFailed(const QString &what)
{
  if (!m_isOpen)
    return;   // our own close()
  setErrorString(tr("%1: %2").arg(m_path, what));
  qCWarning(lcUsbTmc) << "USBTMC:" << errorString();
  close();
  Q_EMIT finished();
}

// ---------------------------------------------------------------- ports

void UsbTmcDevice::availablePorts(QStringList &portlist)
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

UsbTmcDevice::Info UsbTmcDevice::info(const QString &path)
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
  i.vid = quint16(read("idVendor").toUInt(nullptr, 16));
  i.pid = quint16(read("idProduct").toUInt(nullptr, 16));
#else
  Q_UNUSED(path)
#endif
  return i;
}
