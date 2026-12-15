// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpisupply.h"

#include "device/scpi/scpi.h"

namespace
{
/// The channel's choice @p select and @p command in one line, the second
/// header from the root again (";:"), so an R&S "VOLT" is not taken as
/// INST:VOLT.
QByteArray selected(const QByteArray &select, const QByteArray &command)
{
  if (select.isEmpty())
    return command;
  auto rooted = [](const QByteArray &c) { return c.startsWith(':') ? c.mid(1) : c; };
  return ':' + rooted(select) + ";:" + rooted(command);
}
}   // namespace

QByteArray ScpiSupply::onChannel(int ch, const QByteArray &command) const
{
  return selected(select, command).replace("{ch}", QByteArray::number(ch));
}

int ScpiSupply::channelAsked(const QByteArray &query, const QByteArray &question) const
{
  if (question.isEmpty())
    return 0;
  for (int ch = 1; ch <= channelCount(); ++ch)
    if (Scpi::sameCommand(query, onChannel(ch, question)))
      return ch;
  return 0;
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
      plan << DecoderScpi::Step { selected(select, query), {}, 0, every, true, true };
  };
  control(outputQuery, 4);
  control(mode, 4);
  control(readBack(voltage), 8);
  control(readBack(current), 8);
  return plan;
}
