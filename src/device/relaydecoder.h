// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>

#include "device/dmmdecoder.h"

/// The decoder of a relay card: what MeterRelayCard switches it through,
/// whatever its protocol. An output is told by its bit in relayStates().
class RelayDecoder : public DmmDecoder
{
  Q_OBJECT
public:
  using DmmDecoder::DmmDecoder;

  /// The output bits the card of setModel() has, from bit 0.
  virtual QList<int> outputBits() const = 0;
  /// Output bit @p bit on or off, before the next poll; a newer request
  /// for the same bit replaces one not sent yet.
  virtual void queueRelay(int bit, bool on) = 0;
  /// Output bit @p bit off at once, also while an answer is awaited;
  /// @p dropWrites: the requests still queued go. Several offs waiting go
  /// together where the protocol can.
  virtual void queueOff(int bit, bool dropWrites) = 0;

Q_SIGNALS:
  /// After each read of the outputs: one bit per output.
  void relayStates(quint32 bits);
  /// The card refused to switch output @p bit.
  void relayRefused(int bit, const QString &why);
  /// What the card says it is: "ETH008, hardware 2, firmware 4".
  void identified(const QString &identity);
};
