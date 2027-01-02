// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/relaycard.h"

class DeviceLink;
class MeterConnection;

/// A device whose decoder is a RelayDecoder (Devantech, dcttech) on the
/// relay front: one relay per output the model has (ETH484: R1-R4 and
/// R9-R16, by the card's own numbers). A request is queued in the decoder;
/// it counts when the next read of the outputs gives it back, a refusal
/// fails it. What is switched on the card itself (its web page) shows with
/// the next read. A card other than the model chosen keeps the chosen
/// one's relays, and says what it is (identity()).
class MeterRelayCard final : public RelayCard
{
  Q_OBJECT
public:
  explicit MeterRelayCard(MeterConnection *connection, QObject *parent = nullptr);

  int     channelCount() const override { return int(m_bits.size()); }
  /// The card's own name: R and its output's number.
  QString ownName(int ch) const override;
  /// What the card said it is, empty before: "ETH008, hardware 2, firmware 4".
  QString identity() const { return m_identity; }

  bool    readsBack() const override;
  bool    needsStart() const override;
  void    start(bool poweredOn) override;

protected:
  /// Each poll reads all relays; a card that does not tell has nothing to read.
  quint32 readFirst(int ch) const override;
  void    sendRelay(int ch, bool on) override;
  void    sendRelayOff(int ch, bool dropOthers) override;

private:
  void    gotStates(quint32 bits, quint32 settled, bool offHeld);

  MeterConnection *m_connection;
  DeviceLink *m_link = nullptr;
  QList<int> m_bits;   ///< the output bit of each relay
  QString m_identity;
};
