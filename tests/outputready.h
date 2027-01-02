// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/outputdevice.h"

/// Whether channel @p ch of @p device takes an "on": connected, and what it
/// would put out is read (OutputDevice::Reading). Wait for it, not only for
/// "connected", before switching on.
inline bool outputReady(const OutputDevice *device, int ch = 0)
{
  return device && device->isConnected(ch) && device->reading(ch) == OutputDevice::Reading::Done;
}
