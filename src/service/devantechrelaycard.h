// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/relaycard.h"

class DeviceLink;
class MeterConnection;

/// A Devantech ETH/WIFI relay card (DecoderDevantech) on the relay front:
/// one relay per output the model has (ETH484: R1-R4 and R9-R16, by the
/// card's own numbers). A request is queued in the decoder; it counts when
/// the next read of the outputs gives it back, a refusal fails it. What
/// is switched on the card itself (its web page) shows with the next read.
/// The card says which model it is: a card other than the one chosen keeps
/// the chosen one's relays, and says so (identity()).
class DevantechRelayCard final : public RelayCard
{
  Q_OBJECT
public:
  DevantechRelayCard(MeterConnection *connection, const QString &model, QObject *parent = nullptr);

  int     channelCount() const override { return int(m_bits.size()); }
  /// The card's own name: R and its output's number.
  QString ownName(int ch) const override;
  /// What the card said it is, empty before: "ETH008, hardware 2, firmware 4".
  QString identity() const { return m_identity; }

protected:
  void    sendRelay(int ch, bool on) override;
  void    sendRelayOff(int ch, bool dropOthers) override;

private:
  void    gotStates(quint32 bits);

  MeterConnection *m_connection;
  DeviceLink *m_link = nullptr;
  QList<int> m_bits;   ///< the output bit of each relay
  QString m_identity;
};
