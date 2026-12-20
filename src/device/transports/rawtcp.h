// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/transports/rfc2217serial.h"

/// A device that speaks its own binary protocol over a plain TCP socket,
/// port entry "TCP host:port": the Devantech ETH relay cards (port 17494).
/// The decoder's bytes go out as they are and the answers come back as
/// they are: no telnet, no framing (the decoder cuts frames by the pause
/// after them). The socket's coming and going is RFC2217SerialDevice's.
class RawTcpDevice : public RFC2217SerialDevice
{
  Q_OBJECT
public:
  RawTcpDevice(const DmmDecoder::DMMInfo &info, const QString &device, QObject *parent = nullptr)
    : RFC2217SerialDevice(info, device, parent)
  {
  }

protected:
  void negotiate() override {}
  QByteArray encode(QByteArrayView data) override { return data.toByteArray(); }
  void received(const QByteArray &raw) override { deliver(raw); }
};
