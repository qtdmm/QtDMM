// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <atomic>
#include <memory>

class QTcpSocket;

namespace TcpConnect
{
constexpr int kConnectMs = 3000;

/// A connection to @p host, made and waited for in this thread; null when
/// there is none within kConnectMs (why: @p error) or @p stop was set.
/// Waits in an event loop of its own: what is queued for this thread runs
/// meanwhile.
std::unique_ptr<QTcpSocket> open(const QString &host, quint16 port, const std::atomic<bool> &stop, QString *error);
}
