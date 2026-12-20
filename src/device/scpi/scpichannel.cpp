// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpichannel.h"

#include "device/scpi/scpi.h"

QByteArray ScpiChannel::selected(const QByteArray &select, const QByteArray &command)
{
  if (select.isEmpty())
    return command;
  auto rooted = [](const QByteArray &c) { return c.startsWith(':') ? c.mid(1) : c; };
  return ':' + rooted(select) + ";:" + rooted(command);
}

QByteArray ScpiChannel::line(const QByteArray &select, int ch, const QByteArray &command)
{
  return selected(select, command).replace("{ch}", QByteArray::number(ch));
}

int ScpiChannel::asked(const QByteArray &select, int channels, const QByteArray &query, const QByteArray &question)
{
  if (question.isEmpty())
    return 0;
  for (int ch = 1; ch <= channels; ++ch)
    if (Scpi::sameCommand(query, line(select, ch, question)))
      return ch;
  return 0;
}
