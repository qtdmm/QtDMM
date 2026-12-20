// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "core/relaycard.h"
#include "logic/logicnode.h"

class SimCard;

/// A simulated relay card: a logic node without inputs, on a clock as the
/// other simulations (250 ms), that is the backend of a RelayCard.
///
/// - **Relays:** count(), 1 to 20 (4 at first). They switch at once and ask
///   nothing: there is nothing behind them.
/// - **Values:** 1 or 0 for each relay shown, named as the relay: in the
///   graph, the table, alarms and other nodes.
/// - **All relays start off.** Stored with its entry (parameters()): the
///   count, the channels' settings and whether it asks before on.
class SimRelayNode : public LogicNode
{
public:
  static constexpr const char *kType = "simrelay";
  static constexpr int kDefaultPeriodMs = 250;
  static constexpr int kDefaultCount = 4;
  static constexpr int kMaxCount = 20;

  SimRelayNode();
  ~SimRelayNode() override;

  QString type() const override { return QString::fromLatin1(kType); }
  QList<Output> outputs() const override;
  Values  evaluate(const Context &ctx) override;
  QJsonObject parameters() const override;
  void    setParameters(const QJsonObject &p) override;
  RelayCard *relayCard() override;

  int     count() const;
  /// More relays start off; fewer: the last ones go.
  void    setCount(int count);

private:
  std::unique_ptr<SimCard> m_card;
};
