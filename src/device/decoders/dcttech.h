// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQueue>

#include "device/relaydecoder.h"

/// The USB relay cards of dcttech (USBRelay1 ... USBRelay8, sold under many
/// names), through HidRelayDevice (src/device/transports/hidrelay.h).
///
/// A request is one or more commands of 8 bytes, "ff n" relay n (from 1)
/// on, "fd n" off, the rest 0; or the single byte 00: only read. Each
/// request is answered by the card's state after it, 8 bytes:
///
///   @0..4  serial number, ASCII ("HURTM")
///   @7     the relays, bit 0 = relay 1
class DecoderDcttech : public RelayDecoder
{
  Q_OBJECT
public:
  static constexpr int kReportSize = 8;

  explicit DecoderDcttech(FrameFormat::DataFormat df);

  size_t getPacketLength() override { return kReportSize; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int  pollInterval() const override { return 250; }
  void setModel(const QString &model) override;
  QByteArray urgentRequest() const override;
  void connectionClosed() override;

  QList<int> outputBits() const override;
  void queueRelay(int bit, bool on) override;
  void queueOff(int bit, bool dropWrites) override;

  /// The relays of a model or USB product name: the number it ends with
  /// ("dcttech USBRelay4 *" 4), 0 for none or more than 8.
  static int  relaysOf(const QString &name);
  /// Whether @p report is a state: 8 bytes, a serial number that can be read.
  static bool isState(QByteArrayView report);
  /// The command that switches output @p bit (from 0).
  static QByteArray relayRequest(int bit, bool on);
  static QByteArray readRequest() { return QByteArray(1, char(0)); }

private:
  struct Write
  {
    int  bit;
    bool on;
  };
  int m_relays = 2;
  QString m_serial;                  ///< as identified() told it
  mutable QMutex m_mutex;
  mutable QQueue<Write> m_writes;
  mutable quint32 m_off = 0;         ///< outputs to go off at once
  mutable QQueue<quint32> m_open;    ///< requests not answered: the outputs of each
};
