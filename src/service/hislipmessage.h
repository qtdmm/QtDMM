// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>

#include <optional>

/// The messages of HiSLIP (IVI-6.1), as the server and the client send them.
namespace Hislip
{
enum Type : quint8
{
  kInitialize = 0,
  kInitializeResponse = 1,
  kFatalError = 2,
  kError = 3,
  kAsyncLock = 4,
  kAsyncLockResponse = 5,
  kData = 6,
  kDataEnd = 7,
  kDeviceClearComplete = 8,
  kDeviceClearAcknowledge = 9,
  kAsyncRemoteLocalControl = 10,
  kAsyncRemoteLocalResponse = 11,
  kTrigger = 12,
  kInterrupted = 13,
  kAsyncInterrupted = 14,
  kAsyncMaximumMessageSize = 15,
  kAsyncMaximumMessageSizeResponse = 16,
  kAsyncInitialize = 17,
  kAsyncInitializeResponse = 18,
  kAsyncDeviceClear = 19,
  kAsyncServiceRequest = 20,
  kAsyncStatusQuery = 21,
  kAsyncStatusResponse = 22,
  kAsyncDeviceClearAcknowledge = 23,
  kAsyncLockInfo = 24,
  kAsyncLockInfoResponse = 25,
};

constexpr qsizetype kHeaderSize = 16;
constexpr quint16   kVersion = 0x0100;   ///< HiSLIP 1.0

struct Header
{
  quint8  type = 0;
  quint8  control = 0;
  quint32 parameter = 0;
  quint64 length = 0;   ///< of the payload that follows
};

/// A whole message.
QByteArray message(quint8 type, quint8 control, quint32 parameter, const QByteArray &payload = {});
/// The header @p bytes (at least kHeaderSize) begin with; none when they are no HiSLIP.
std::optional<Header> header(const QByteArray &bytes);
/// The payload of AsyncMaximumMessageSize and its response.
QByteArray size(quint64 bytes);
}
