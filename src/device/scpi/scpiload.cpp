// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/scpi/scpiload.h"

#include <algorithm>

#include "device/scpi/scpichannel.h"

double ScpiLoad::Channel::limit(Mode m) const
{
  switch (m)
  {
    case Mode::CV: return uMax;
    case Mode::CR: return rMax;
    case Mode::CP: return pMax;
    case Mode::CC: break;
  }
  return iMax;
}

bool ScpiLoad::sets(int ch, Mode m) const
{
  return ch >= 0 && ch < channelCount() && !mode.isEmpty() && !words[size_t(m)].isEmpty() && !setpoints[size_t(m)].isEmpty()
         && channels[ch].limit(m) > 0;
}

bool ScpiLoad::settable() const
{
  return !inputQuery.isEmpty() && !inputOn.isEmpty() && !inputOff.isEmpty()
         && std::any_of(ElectronicLoad::kAllModes.cbegin(), ElectronicLoad::kAllModes.cend(), [this](Mode m) { return sets(0, m); });
}

QByteArray ScpiLoad::onChannel(int ch, const QByteArray &command) const
{
  return ScpiChannel::line(select, ch, command);
}

int ScpiLoad::channelAsked(const QByteArray &query, const QByteArray &question) const
{
  return ScpiChannel::asked(select, channelCount(), query, question);
}

std::optional<ScpiLoad::Mode> ScpiLoad::modeIn(const QString &answer) const
{
  QString said = answer.trimmed().toUpper();
  said.remove('"');
  for (Mode m : ElectronicLoad::kAllModes)
    if (const QString word = QString::fromLatin1(words[size_t(m)]).toUpper();
        !word.isEmpty() && (said.startsWith(word) || said == ElectronicLoad::name(m)))
      return m;
  return std::nullopt;
}

QString ScpiLoad::tripped(int bits) const
{
  const auto trip = std::find_if(trips.cbegin(), trips.cend(), [bits](const Trip &t) { return (bits & t.bit) != 0; });
  return trip == trips.cend() ? QString() : trip->name;
}

QList<DecoderScpi::Step> ScpiLoad::plan() const
{
  // the order of DecoderScpiPsu::reading(): voltage, current, power
  QList<DecoderScpi::Step> plan { { measureVoltage, select, 0, 1, true }, { measureCurrent, select, 0, 1, true } };
  if (!measurePower.isEmpty())
    plan << DecoderScpi::Step { measurePower, select, 0, 1, true };
  // read back now and then, for the front panel (ScpiElectronicLoad); one
  // line with the channel, so the answer names it
  auto control = [&](const QByteArray &query, int every)
  {
    if (!query.isEmpty())
      plan << DecoderScpi::Step { ScpiChannel::selected(select, query), {}, 0, every, true, true };
  };
  control(inputQuery, 4);
  control(statusQuery, 4);
  control(readBack(regulation), 4);   // before the mode, which counts only then
  control(readBack(mode), 4);
  for (const QByteArray &setpoint : setpoints)
    control(readBack(setpoint), 8);
  return plan;
}
