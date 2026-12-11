// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QtGlobal>

#include <atomic>

class QIODevice;

/// The client's side of ONC RPC (RFC 5531) over a stream: one call, its
/// reply waited for. The server's side is in oncrpc.h.
class RpcClient
{
public:
  enum class Outcome
  {
    Ok,        ///< the reply's results are in result()
    Timeout,   ///< no reply in time, or stopped; one that comes late is skipped by the next call
    Refused,   ///< answered, but not carried out (no such program, version or procedure)
    Gone       ///< the connection is closed or what came is no RPC
  };

  /// @p device: connected, stays the caller's.
  explicit RpcClient(QIODevice *device, quint32 firstXid = 1) : m_device(device), m_xid(firstXid) {}

  /// Calls @p proc of @p program. @p stop (if any) ends the wait early.
  Outcome call(quint32 program, quint32 version, quint32 proc, const QByteArray &args, int timeoutMs,
               const std::atomic<bool> *stop = nullptr);
  const QByteArray &result() const { return m_result; }

  /// The largest reply taken.
  static constexpr qsizetype kMaxReply = 2 * 1024 * 1024;

private:
  class Wait;
  Outcome readExact(qsizetype n, const Wait &wait, QByteArray *out);
  Outcome readRecord(const Wait &wait, QByteArray *record);

  QIODevice *m_device;
  quint32    m_xid;
  QByteArray m_result;
  // a reply given up halfway: read on from here by the next call
  QByteArray m_record;
  quint32    m_fragmentLeft = 0;
  bool       m_lastFragment = false;
};
