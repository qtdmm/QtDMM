// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpigenerator.h"

#include "device/scpi/scpi.h"

int ScpiGenerator::channelAsked(const QByteArray &query, const QByteArray &question) const
{
  if (question.isEmpty())
    return 0;
  for (int ch = 1; ch <= channelCount(); ++ch)
    if (Scpi::sameCommand(query, onChannel(ch, question)))
      return ch;
  return 0;
}

QList<DecoderScpi::Step> ScpiGenerator::plan() const
{
  QList<DecoderScpi::Step> plan;
  auto ask = [&plan](const QByteArray &query, int every, bool control)
  {
    if (!query.isEmpty())
      plan << DecoderScpi::Step { query, {}, 0, every, true, control };
  };
  ask(readBack(amplitudeUnit), 8, true);
  ask(readBack(command(Value::Frequency)), 1, false);
  ask(readBack(command(Value::Amplitude)), 1, false);
  ask(readBack(shape), 8, true);
  ask(readBack(command(Value::Offset)), 8, true);
  ask(outputQuery, 8, true);
  return plan;
}
