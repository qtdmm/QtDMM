// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QStringList>

#include <functional>
#include <memory>

#include "device/dmmdecoder.h"
#include "device/transports/buffereddevice.h"

class QThread;

/// The USB relay cards of dcttech (USB 16c0:05df). The USB ids are shared
/// by many hobby projects (V-USB): only a device of the maker
/// "www.dcttech.com" with the product "USBRelay<n>" is one, nothing else is
/// opened.
///
/// There is no data stream: the card is switched by HID feature reports of
/// 8 bytes and read back by the same report. What DecoderDcttech writes is
/// one or more such reports, or a single byte to only read; each write is
/// answered by the card's state after it. The transfers block (up to
/// seconds with a card that hangs), so a thread does them.
///
/// Port string: "HIDRELAY <serial> <path>". The serial number is the
/// card's own (in its report, percent-encoded; "-" when it could not be
/// read): the path changes with the USB port, and with two cards the wrong
/// one must never switch.
class HidRelayDevice : public BufferedDevice
{
  Q_OBJECT
public:
  static constexpr unsigned short VendorId = 0x16c0;
  static constexpr unsigned short ProductId = 0x05df;
  static constexpr const char *Manufacturer = "www.dcttech.com";
  static constexpr const char *ProductPrefix = "USBRelay";

  /// A card plugged in.
  struct Card
  {
    QString path;
    QString product;   ///< "USBRelay2"
    QString serial;    ///< empty: it could not be read (no permission, open elsewhere)
  };
  /// An open card; used by the worker's thread only.
  class Handle
  {
  public:
    virtual ~Handle() = default;
    virtual bool send(const QByteArray &report) = 0;
    /// The 8 bytes of the state, empty when it failed.
    virtual QByteArray read() = 0;
    virtual QString error() const = 0;
  };
  /// How the cards are listed and opened: hidapi; a test puts in its own.
  struct Backend
  {
    std::function<QList<Card>()> cards;
    std::function<std::unique_ptr<Handle>(const QString &path, QString *error)> open;
  };
  static Backend &backend();

  /// Which card an entry means.
  struct Choice
  {
    enum Result { Found, Gone, Ambiguous };
    Result  result = Gone;
    Card    card;
  };
  /// The card with the entry's serial number, at its path if there are
  /// several; without a serial number the one at the path. Never another
  /// card. @p canonical as HidPath::choose(). Pure, for tests.
  static Choice choose(const QString &entry, const QList<Card> &present, QString (*canonical)(const QString &));

  /// The port entry of @p card, with its udev link when there is one.
  static QString entryFor(const Card &card);
  /// The serial number of an entry, empty when it has none.
  static QString serialOf(const QString &entry);
  /// Appends the cards plugged in as port entries.
  static bool availablePorts(QStringList &portlist);

  HidRelayDevice(const DmmDecoder::DMMInfo &info, const QString &device, QObject *parent = nullptr);
  ~HidRelayDevice() override;

  bool open(OpenMode mode) override;
  void close() override;
  bool isSequential() const override { return true; }

Q_SIGNALS:
  /// The card is gone: a transfer failed. MeterConnection reopens it later.
  void finished();
  /// To the worker.
  void request(const QByteArray &data);

private:
  qint64 readData(char *data, qint64 maxSize) override;
  qint64 writeData(const char *data, qint64 len) override;
  void onState(const QByteArray &report);
  void onFailed(const QString &why);
  void stopWorker();

  bool     m_isOpen = false;
  QString  m_openError;
  QThread *m_thread = nullptr;
};

/// The transfers of a HidRelayDevice, in its own thread; the handle is
/// closed with it.
class HidRelayWorker : public QObject
{
  Q_OBJECT
public:
  explicit HidRelayWorker(std::unique_ptr<HidRelayDevice::Handle> handle) : m_handle(std::move(handle)) {}

public Q_SLOTS:
  void transfer(const QByteArray &data);

Q_SIGNALS:
  void state(const QByteArray &report);
  void failed(const QString &why);

private:
  std::unique_ptr<HidRelayDevice::Handle> m_handle;
  bool m_failed = false;
};
