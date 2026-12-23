// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

#include <atomic>
#include <functional>

class QTcpSocket;

/// The way to a message-based instrument (what VISA calls a session): the
/// usbtmc kernel driver's /dev/usbtmcN, libusb, and on the network a raw
/// socket (later VXI-11 and HiSLIP). InstrumentWorker writes and reads
/// through it in its own thread; a link is used in that thread only.
class InstrumentLink
{
public:
  virtual ~InstrumentLink() = default;
  /// One message (a line without its LF); false when the instrument is
  /// gone. @p stop ends a wait (for the connection) early.
  virtual bool write(const QByteArray &line, const std::atomic<bool> &stop) = 0;
  /// The answer of the question just written; empty when none came within
  /// the timeout. @p gone: the instrument is gone (unplugged, the
  /// connection closed), @p stop ends a wait early.
  virtual QByteArray read(bool *gone, const std::atomic<bool> &stop) = 0;
  /// A question got no answer: one that comes late must not answer the
  /// next one (a device clear where the protocol has one).
  virtual void noAnswer() {}
  /// Why the last write or read failed.
  virtual QString error() const = 0;
  /// @p lost is called with the reason when the instrument closes the
  /// connection, in the link's thread, also between two messages.
  void setLost(std::function<void(const QString &)> lost) { m_lost = std::move(lost); }

protected:
  /// Tells lost() when @p socket is disconnected.
  void watch(QTcpSocket *socket);

private:
  std::function<void(const QString &)> m_lost;
};
