// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpisupply.h"

#include "device/scpi/scpichannel.h"

QByteArray ScpiSupply::onChannel(int ch, const QByteArray &command) const
{
  return ScpiChannel::line(select, ch, command);
}

int ScpiSupply::channelAsked(const QByteArray &query, const QByteArray &question) const
{
  return ScpiChannel::asked(select, channelCount(), query, question);
}

QList<DecoderScpi::Step> ScpiSupply::plan() const
{
  // per channel with one channel too: "{ch}" is replaced
  QList<DecoderScpi::Step> plan { { measureVoltage, select, 0, 1, true }, { measureCurrent, select, 0, 1, true } };
  // read back now and then, for the front panel (ScpiPowerSupply); one line
  // with the channel, so the answer names it
  auto control = [&](const QByteArray &query, int every)
  {
    if (!query.isEmpty())
      plan << DecoderScpi::Step { ScpiChannel::selected(select, query), {}, 0, every, true, true };
  };
  control(outputQuery, 4);
  control(mode, 4);
  control(readBack(voltage), 8);
  control(readBack(current), 8);
  return plan;
}
