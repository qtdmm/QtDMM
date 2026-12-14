// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/instrument/instrumentlink.h"

#include <QCoreApplication>

#include <memory>

class QTcpSocket;

/// An instrument over HiSLIP (IVI-6.1, the resource
/// "TCPIP::host::hislip0::INSTR" of VISA): HiSLIP 1.0, synchronized mode.
/// The first write opens the session's two connections, the synchronous
/// one for the messages and the asynchronous one for the device clear. An
/// answer ends with its DataEnd message, so it may hold line ends; one
/// that belongs to an earlier question (by its MessageID) is dropped.
/// Not used: locks, service requests, the encryption of HiSLIP 2.0.
class HislipLink final : public InstrumentLink
{
  Q_DECLARE_TR_FUNCTIONS(InstrumentDevice)
public:
  HislipLink(QString host, quint16 port, QString device, int timeoutMs);
  ~HislipLink() override;

  bool       write(const QByteArray &line, const std::atomic<bool> &stop) override;
  QByteArray read(bool *gone, const std::atomic<bool> &stop) override;
  void       noAnswer() override;
  QString    error() const override { return m_error; }

  /// An answer longer than this without its end: the connection is given up.
  static constexpr qsizetype kMaxAnswer = 1 << 20;

private:
  struct Message
  {
    quint8     type = 0;
    quint8     control = 0;
    quint32    parameter = 0;
    QByteArray payload;
  };
  /// One connection and what came of its next message.
  struct Channel
  {
    Channel();
    ~Channel();
    std::unique_ptr<QTcpSocket> socket;
    QByteArray in;
  };
  enum class Outcome { Ok, Timeout, Gone };

  bool    connected(const std::atomic<bool> &stop);
  bool    openSession(const std::atomic<bool> &stop);
  bool    deviceClear(const std::atomic<bool> &stop);
  bool    send(Channel &channel, quint8 type, quint8 control, quint32 parameter, const QByteArray &payload = {});
  /// The next message; a FatalError is Gone, m_error its text.
  Outcome receive(Channel &channel, int timeoutMs, const std::atomic<bool> &stop, Message *message);
  /// Skips to the message of @p type; false: none in time or gone, the session is given up.
  bool    expect(Channel &channel, quint8 type, const std::atomic<bool> &stop, Message *message);
  bool    isLate(quint32 messageId) const;
  void    drop(const QString &why);

  QString m_host;
  quint16 m_port;
  QString m_device;
  int     m_timeoutMs;
  Channel m_sync, m_async;
  quint32   m_nextId;                 ///< the MessageID of the next message
  bool      m_answerEnded = false;    ///< an answer came to its end since the last message (RMT-delivered)
  bool      m_overlapped = false;     ///< the instrument insists on it: its answers have numbers of their own
  qsizetype m_maxPayload = 256;       ///< the instrument takes no more in one message
  bool      m_wasConnected = false;   ///< a link connects once; lost: gone
  QString   m_error;
};
