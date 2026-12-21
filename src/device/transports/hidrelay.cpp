// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/transports/hidrelay.h"

#include <QFileInfo>
#include <QThread>
#include <QUrl>

#include "device/decoders/dcttech.h"
#include "device/transports/hidpath.h"
#include "device/transports/hidreader.h"

namespace
{
constexpr int kReport = DecoderDcttech::kReportSize;
const QLatin1String kNoSerial("-");

class HidapiHandle final : public HidRelayDevice::Handle
{
public:
  explicit HidapiHandle(hid_device *device) : m_device(device) {}
  ~HidapiHandle() override { hid_close(m_device); }
  Q_DISABLE_COPY_MOVE(HidapiHandle)

  bool send(const QByteArray &report) override
  {
    // the report number (none: 0) goes before it
    const QByteArray out = QByteArray(1, char(0)) + report;
    return hid_send_feature_report(m_device, reinterpret_cast<const unsigned char *>(out.constData()), size_t(out.size())) >= 0;
  }
  QByteArray read() override
  {
    unsigned char in[1 + kReport] = {};
    if (hid_get_feature_report(m_device, in, sizeof(in)) != int(sizeof(in)))
      return QByteArray();
    return QByteArray(reinterpret_cast<const char *>(in) + 1, kReport);
  }
  QString error() const override { return QString::fromWCharArray(hid_error(m_device)); }

private:
  hid_device *m_device;
};

std::unique_ptr<HidRelayDevice::Handle> openHidapi(const QString &path, QString *error)
{
  if (hid_device *device = hid_open_path(path.toUtf8().constData()))
    return std::make_unique<HidapiHandle>(device);
  if (error)
    *error = QString::fromWCharArray(hid_error(nullptr));
  return nullptr;
}

QList<HidRelayDevice::Card> hidapiCards()
{
  QList<HidRelayDevice::Card> cards;
  struct hid_device_info *devs = hid_enumerate(HidRelayDevice::VendorId, HidRelayDevice::ProductId);
  for (const struct hid_device_info *d = devs; d; d = d->next)
  {
    const QString maker = d->manufacturer_string ? QString::fromWCharArray(d->manufacturer_string) : QString();
    const QString product = d->product_string ? QString::fromWCharArray(d->product_string) : QString();
    // the ids alone say nothing: another project's device is left alone
    if (maker != QLatin1String(HidRelayDevice::Manufacturer) || !product.startsWith(QLatin1String(HidRelayDevice::ProductPrefix)))
      continue;
    HidRelayDevice::Card card { QString::fromLatin1(d->path), product, QString() };
    // reading the state switches nothing
    if (const auto handle = openHidapi(card.path, nullptr))
      if (const QByteArray state = handle->read(); DecoderDcttech::isState(state))
        card.serial = QString::fromLatin1(state.first(5));
    cards << card;
  }
  hid_free_enumeration(devs);
  return cards;
}

QString canonicalPath(const QString &path)
{
  const QString c = QFileInfo(path).canonicalFilePath();
  return c.isEmpty() ? path : c;
}
}   // namespace

HidRelayDevice::Backend &HidRelayDevice::backend()
{
  static Backend b { hidapiCards, openHidapi };
  return b;
}

QString HidRelayDevice::serialOf(const QString &entry)
{
  // "HIDRELAY <serial> <path>", or what MeterConnection leaves of it
  QString e = entry.trimmed();
  if (e.startsWith(QLatin1String("HIDRELAY "), Qt::CaseInsensitive))
    e = e.mid(9).trimmed();
  const QString serial = e.contains(' ') ? e.section(' ', 0, 0) : QString();
  return serial == kNoSerial ? QString() : QUrl::fromPercentEncoding(serial.toLatin1());
}

HidRelayDevice::Choice HidRelayDevice::choose(const QString &entry, const QList<Card> &present,
                                              QString (*canonical)(const QString &))
{
  const QString serial = serialOf(entry);
  const QString path = canonical(entry.trimmed().section(' ', -1));
  QList<Card> same;
  Card silent;
  for (const Card &card : present)
  {
    const bool there = canonical(card.path) == path;
    if (serial.isEmpty() ? there : card.serial == serial)
    {
      if (there)
        return { Choice::Found, card };
      same << card;
    }
    else if (there && card.serial.isEmpty())
      silent = card;
  }
  if (same.size() == 1)
    return { Choice::Found, same.first() };
  // at the path, but it does not say who it is: opening it tells why
  if (same.isEmpty() && !silent.path.isEmpty())
    return { Choice::Found, silent };
  return { same.isEmpty() ? Choice::Gone : Choice::Ambiguous, Card() };
}

QString HidRelayDevice::entryFor(const Card &card)
{
  const QString link = HidPath::linkFor(card.path);
  return QStringLiteral("HIDRELAY %1 %2")
    .arg(card.serial.isEmpty() ? QString(kNoSerial) : QString::fromLatin1(QUrl::toPercentEncoding(card.serial)),
         link.isEmpty() ? card.path : link);
}

bool HidRelayDevice::availablePorts(QStringList &portlist)
{
  const QList<Card> cards = backend().cards();
  for (const Card &card : cards)
    portlist << entryFor(card);
  return !cards.isEmpty();
}

HidRelayDevice::HidRelayDevice(const DmmDecoder::DMMInfo &info, const QString &device, QObject *parent)
  : BufferedDevice(parent)
{
  const Choice choice = choose(device, backend().cards(), canonicalPath);
  const QString serial = serialOf(device);
  if (choice.result != Choice::Found)
  {
    const QString which = serial.isEmpty() ? device.trimmed().section(' ', -1) : serial;
    m_openError = choice.result == Choice::Ambiguous
                    ? tr("Several relay cards with the serial number %1 are plugged in, none at the port of before: "
                         "choose the port in the device settings.").arg(which)
                    : tr("The relay card %1 is not plugged in.").arg(which);
    qCDebug(lcHid) << m_openError;
    return;
  }
  // a card with fewer relays than its front shows would never confirm the rest
  const int relays = DecoderDcttech::relaysOf(choice.card.product);
  const int chosen = DecoderDcttech::relaysOf(info.model);
  if (relays > 0 && chosen > 0 && relays != chosen)
  {
    m_openError = tr("This card is a %1, not a %2: choose its model in the device settings.")
                    .arg(choice.card.product, QStringLiteral("USBRelay%1").arg(chosen));
    qCDebug(lcHid) << m_openError;
    return;
  }
  QString error;
  std::unique_ptr<Handle> handle = backend().open(choice.card.path, &error);
  if (!handle)
  {
    m_openError = tr("Cannot open %1: %2").arg(choice.card.path, error);
#ifdef Q_OS_LINUX
    m_openError += tr("\nNo permission? The relay card needs QtDMM's udev rule (Add device shows it).");
#endif
    qCDebug(lcHid) << m_openError;
    return;
  }
  qCDebug(lcHid) << "opened" << choice.card.path << choice.card.product << choice.card.serial;
  m_isOpen = true;
  m_thread = new QThread(this);
  auto *worker = new HidRelayWorker(std::move(handle));
  worker->moveToThread(m_thread);
  connect(m_thread, &QThread::finished, worker, &QObject::deleteLater);
  connect(this, &HidRelayDevice::request, worker, &HidRelayWorker::transfer);
  connect(worker, &HidRelayWorker::state, this, &HidRelayDevice::onState);
  connect(worker, &HidRelayWorker::failed, this, &HidRelayDevice::onFailed);
  m_thread->start();
}

HidRelayDevice::~HidRelayDevice()
{
  close();
  stopWorker();
}

bool HidRelayDevice::open(OpenMode mode)
{
  if (!m_isOpen)
  {
    setErrorString(m_openError);
    return false;
  }
  return QIODevice::open(mode);
}

void HidRelayDevice::close()
{
  if (!m_isOpen)
    return;
  m_isOpen = false;
  stopWorker();
  QIODevice::close();
}

void HidRelayDevice::stopWorker()
{
  if (!m_thread)
    return;
  m_thread->quit();
  if (!m_thread->wait(2000))
  {
    // a transfer that hangs: better a leaked thread than a crash in it
    qWarning() << "HID: the relay card's thread did not stop";
    m_thread->setParent(nullptr);
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
  }
  else
    delete m_thread;
  m_thread = nullptr;
}

void HidRelayDevice::onState(const QByteArray &report)
{
  if (!m_isOpen)
    return;
  if (!appendToBuffer(report))
  {
    onFailed(tr("Receive buffer limit exceeded."));
    return;
  }
  Q_EMIT readyRead();
}

void HidRelayDevice::onFailed(const QString &why)
{
  if (!m_isOpen)
    return;
  setErrorString(why);
  qWarning() << "HID: relay card:" << why;
  close();
  Q_EMIT finished();
}

qint64 HidRelayDevice::readData(char *data, qint64 maxSize)
{
  return m_isOpen ? BufferedDevice::readData(data, maxSize) : -1;
}

qint64 HidRelayDevice::writeData(const char *data, qint64 len)
{
  if (!m_isOpen)
    return -1;
  Q_EMIT request(QByteArray(data, len));
  return len;
}

void HidRelayWorker::transfer(const QByteArray &data)
{
  if (m_failed)
    return;   // what waited behind the failure must not switch any more
  for (qsizetype pos = 0; pos + kReport <= data.size(); pos += kReport)
    if (!m_handle->send(data.mid(pos, kReport)))
    {
      m_failed = true;
      Q_EMIT failed(m_handle->error());
      return;
    }
  const QByteArray report = m_handle->read();
  if (!DecoderDcttech::isState(report))
  {
    m_failed = true;
    Q_EMIT failed(report.isEmpty() ? m_handle->error() : tr("The card's answer is not readable."));
    return;
  }
  Q_EMIT state(report);
}
