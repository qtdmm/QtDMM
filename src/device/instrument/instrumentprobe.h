// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QTimer>

class InstrumentDevice;
class QTcpSocket;

/// Asks an instrument on the network "*IDN?" once, without blocking: for
/// the Test button of a typed address. answered() or failed() comes once,
/// at the latest after kTimeoutMs; the connection is closed then.
class InstrumentProbe : public QObject
{
  Q_OBJECT
public:
  explicit InstrumentProbe(QObject *parent = nullptr);
  /// Asks the instrument of @p entry ("TCPIP host:port", a VISA SOCKET
  /// or INSTR name); failed() at once when it is no such entry.
  void ask(const QString &entry);

  static constexpr int kTimeoutMs = 3000;

Q_SIGNALS:
  /// Its answer, without the line end ("RIGOL TECHNOLOGIES,DP832,...").
  void answered(const QString &identity);
  void failed(const QString &why);

private:
  void closeAll();
  void finish(const QString &identity, const QString &why);

  QTcpSocket *m_socket = nullptr;
  InstrumentDevice *m_device = nullptr;   ///< VXI-11, HiSLIP
  QTimer      m_timer;
  QByteArray  m_buffer;
};
