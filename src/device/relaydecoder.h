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
  /// Whether relayStates() is what the card says; false: what was sent to it.
  virtual bool readsBack() const { return true; }
  /// Whether a relay goes on only after start(): the card has to be told to
  /// listen, and only the user knows whether it was already.
  virtual bool needsStart() const { return false; }
  /// @p poweredOn: the card was plugged in anew and has to be started;
  /// false: it runs since before.
  virtual void start(bool poweredOn) { Q_UNUSED(poweredOn); }

  /// The relays of a model whose name ends with their number, a USB product
  /// name too ("dcttech USBRelay4 *" 4); 0 for none or more than @p most.
  static int relaysOf(const QString &name, int most = 8)
  {
    QString n = name.trimmed();
    if (n.endsWith(QLatin1String(" *")))
      n.chop(2);
    qsizetype digits = n.size();
    while (digits > 0 && n[digits - 1].isDigit())
      --digits;
    const int relays = n.mid(digits).toInt();
    return relays <= most ? relays : 0;
  }

Q_SIGNALS:
  /// After each read of the outputs: one bit per output. @p settled: those
  /// the read was asked for after the last request to them; it says nothing
  /// of the others yet, a read under way when an off went is no "off".
  /// @p offHeld: an "all off" is not done though these outputs are off, the
  /// card has more that are still on.
  void relayStates(quint32 bits, quint32 settled, bool offHeld = false);
  /// The card refused to switch output @p bit.
  void relayRefused(int bit, const QString &why);
  /// What the card says it is: "ETH008, hardware 2, firmware 4".
  void identified(const QString &identity);
};
