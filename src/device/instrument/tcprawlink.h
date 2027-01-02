// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/instrument/instrumentlink.h"

#include <memory>

class QTcpSocket;

/// SCPI over a raw TCP socket (VISA "TCPIP0::host::5025::SOCKET"): port 5025
/// of LXI instruments, a USBTMC-to-LAN bridge, another QtDMM's SCPI server.
/// A message is a line with LF; an answer ends with LF.
///
/// The socket is made in the worker's thread at the first write and
/// connects then (timeout TcpConnect::kConnectMs); a connection that fails or closes is
/// "gone" for good, MeterConnection opens a new link later as for a cable
/// unplugged.
/// Raw SCPI has no device clear: what arrived unasked before a message is
/// written (the late answer of a question given up) is dropped, so it does
/// not answer the next question; one later still cannot be told apart.
class TcpRawLink final : public InstrumentLink
{
public:
  TcpRawLink(QString host, quint16 port, int timeoutMs);
  ~TcpRawLink() override;

  bool       write(const QByteArray &line, const std::atomic<bool> &stop) override;
  QByteArray read(bool *gone, const std::atomic<bool> &stop) override;
  void       noAnswer() override;
  QString    error() const override { return m_error; }

  /// An answer longer than this without its LF: the connection is given up.
  static constexpr qsizetype kMaxAnswer = 1 << 20;

private:
  bool connected(const std::atomic<bool> &stop);

  QString m_host;
  quint16 m_port;
  int     m_timeoutMs;
  std::unique_ptr<QTcpSocket> m_socket;
  QByteArray m_pending;   ///< bytes after the LF of the last answer
  int m_late = 0;        ///< questions given up whose answer may still come
  bool m_cutShort = false;   ///< one of them for a command, not for silence: its answer comes
  void dropLate();       ///< what came before the next question answers none
  bool    m_wasConnected = false;   ///< a link connects once; lost: gone
  QString m_error;
};
