// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpisupply.h"

namespace
{
/// The channel's choice @p select and @p command in one line, the second
/// header from the root again (";:"), so an R&S "VOLT" is not taken as
/// INST:VOLT.
QByteArray selected(const QByteArray &select, const QByteArray &command)
{
  auto rooted = [](const QByteArray &c) { return c.startsWith(':') ? c.mid(1) : c; };
  return ':' + rooted(select) + ";:" + rooted(command);
}
}   // namespace

QByteArray ScpiSupply::onChannel(int ch, const QByteArray &command) const
{
  if (channelCount() <= 1)
    return command;
  return selected(select, command).replace("{ch}", QByteArray::number(ch));
}

int ScpiSupply::channelOf(const QByteArray &query, QByteArray *asked) const
{
  const QByteArray line = query.trimmed();
  if (channelCount() > 1)
    for (int ch = 1; ch <= channelCount(); ++ch)
    {
      const QByteArray choice = onChannel(ch, {});
      if (line.size() > choice.size() && qstrnicmp(line.constData(), choice.constData(), size_t(choice.size())) == 0)
      {
        *asked = line.mid(choice.size());
        return ch;
      }
    }
  // one channel: the command as it went, ":SOUR:VOLT?" (Rigol DP711)
  *asked = line;
  return 1;
}

QList<DecoderScpi::Step> ScpiSupply::plan() const
{
  const bool many = channelCount() > 1;
  const QByteArray before = many ? select : QByteArray();
  QList<DecoderScpi::Step> plan { { measureVoltage, before, 0, 1, many }, { measureCurrent, before, 0, 1, many } };
  // read back now and then, for the front panel (ScpiPowerSupply); one line
  // with the channel, so the answer names it
  auto control = [&](const QByteArray &query, int every)
  { plan << DecoderScpi::Step { many ? selected(select, query) : query, {}, 0, every, many, true }; };
  control(outputQuery, 4);
  if (!mode.isEmpty())
    control(mode, 4);
  control(voltage + '?', 8);
  control(current + '?', 8);
  return plan;
}
