// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "logic/simrelaynode.h"

#include <QJsonObject>

/// The relays themselves: what is sent is so at once.
class SimCard : public RelayCard
{
public:
  SimCard()
  {
    setConfirm(false);
    setCount(SimRelayNode::kDefaultCount);
  }
  int channelCount() const override { return m_count; }
  void setCount(int count)
  {
    const int had = m_count;
    m_count = qBound(1, count, SimRelayNode::kMaxCount);
    if (m_count == had)
      return;
    channelsChanged();
    for (int ch = had; ch < m_count; ++ch)
      confirmRelay(ch, false);
  }
  void drop()
  {
    for (int ch = 0; ch < m_count; ++ch)
      confirmRelay(ch, false);
  }

protected:
  void sendRelay(int ch, bool on) override { confirmRelay(ch, on); }

private:
  int m_count = 0;
};

SimRelayNode::SimRelayNode() : m_card(std::make_unique<SimCard>())
{
  setPeriodMs(kDefaultPeriodMs);
}

SimRelayNode::~SimRelayNode() = default;

RelayCard *SimRelayNode::relayCard()
{
  return m_card.get();
}

int SimRelayNode::count() const
{
  return m_card->channelCount();
}

void SimRelayNode::setCount(int count)
{
  m_card->setCount(count);
}

QList<LogicNode::Output> SimRelayNode::outputs() const
{
  QList<Output> list;
  for (int ch : m_card->shownChannels())
  {
    Output o;
    o.name = m_card->name(ch);
    o.decimals = 0;
    list << o;
  }
  return list;
}

LogicNode::Values SimRelayNode::evaluate(const Context &ctx)
{
  Q_UNUSED(ctx);
  Values values;
  for (int ch : m_card->shownChannels())
    values << (m_card->outputOn(ch) ? 1.0 : 0.0);
  return values;
}

QJsonObject SimRelayNode::parameters() const
{
  QJsonObject p{ { "count", count() }, { "card", m_card->settingsJson() } };
  if (m_card->confirm())
    p.insert("confirm", true);   // a simulation asks nothing at first
  return p;
}

void SimRelayNode::setParameters(const QJsonObject &p)
{
  setCount(p.value("count").toInt(kDefaultCount));
  m_card->drop();
  m_card->setSettingsJson(p.value("card").toObject());
  m_card->setConfirm(p.value("confirm").toBool());
}
