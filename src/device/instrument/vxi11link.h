// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/instrument/instrumentlink.h"

#include <QCoreApplication>

#include <memory>

class QTcpSocket;
class RpcClient;

/// An instrument over VXI-11 (TCP/IP Instrument Protocol, VXI-11.3: the
/// resource "TCPIP::host::inst0::INSTR" of VISA). The first write asks the
/// host's portmapper for the port of the core channel, connects there and
/// creates a link to the device named; the destructor destroys the link.
/// A message has a marked end in both directions, so an answer may hold
/// line ends. A question without answer is followed by a device clear.
/// Not used: the abort channel (a wait ends by itself), locks, service
/// requests.
class Vxi11Link final : public InstrumentLink
{
  Q_DECLARE_TR_FUNCTIONS(InstrumentDevice)
public:
  /// @p portmapperPort: another one than 111 in the tests.
  Vxi11Link(QString host, QString device, int timeoutMs, quint16 portmapperPort = kPortmapperPort);
  ~Vxi11Link() override;

  bool       write(const QByteArray &line, const std::atomic<bool> &stop) override;
  QByteArray read(bool *gone, const std::atomic<bool> &stop) override;
  void       noAnswer() override;
  QString    error() const override { return m_error; }

  static constexpr quint16 kPortmapperPort = 111;
  /// An answer longer than this without its end: the connection is given up.
  static constexpr qsizetype kMaxAnswer = 1 << 20;

private:
  bool connected(const std::atomic<bool> &stop);
  quint16 corePort(const std::atomic<bool> &stop);
  bool createLink(const std::atomic<bool> &stop);
  /// Calls the core channel; false: the connection is given up, m_error says why.
  bool call(quint32 proc, const QByteArray &args, int timeoutMs, const std::atomic<bool> &stop);
  void drop(const QString &why);
  static QString errorText(qint32 code);

  QString m_host;
  QString m_device;
  int     m_timeoutMs;
  quint16 m_portmapperPort;
  std::unique_ptr<QTcpSocket> m_socket;   ///< the core channel
  std::unique_ptr<RpcClient>  m_rpc;
  qint32    m_link = 0;
  qsizetype m_maxWrite = 0;         ///< the largest block the instrument takes
  bool      m_wasConnected = false; ///< a link connects once; lost: gone
  QString   m_error;
};
