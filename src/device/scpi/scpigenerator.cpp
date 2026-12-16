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
  return { { readBack(amplitudeUnit), {}, 0, 8, true, true },
           { readBack(command(Value::Frequency)), {}, 0, 1, true },
           { readBack(command(Value::Amplitude)), {}, 0, 1, true },
           { readBack(shape), {}, 0, 8, true, true },
           { readBack(command(Value::Offset)), {}, 0, 8, true, true },
           { outputQuery, {}, 0, 8, true, true } };
}
