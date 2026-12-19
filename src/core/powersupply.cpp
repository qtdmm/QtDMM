// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/powersupply.h"
#include "core/requestdeadlines.h"

#include <cmath>

// ---------------------------------------------------------------- settings

bool PowerSupply::ChannelSettings::operator==(const ChannelSettings &o) const
{
  return shown == o.shown && color == o.color && same(uMin, o.uMin) && same(uMax, o.uMax)
         && stepCoarse == o.stepCoarse && stepFine == o.stepFine;
}

QJsonObject PowerSupply::ChannelSettings::toJson() const
{
  QJsonObject o;
  putJson(o);
  putNumber(o, "uMin", uMin);
  putNumber(o, "uMax", uMax);
  o.insert("stepCoarse", stepCoarse);
  o.insert("stepFine", stepFine);
  return o;
}

PowerSupply::ChannelSettings PowerSupply::ChannelSettings::fromJson(const QJsonObject &o)
{
  ChannelSettings s;
  s.readJson(o);
  s.uMin = number(o, "uMin", kNone);
  s.uMax = number(o, "uMax", kNone);
  s.stepCoarse = qMax(1e-6, number(o, "stepCoarse", s.stepCoarse));
  s.stepFine = qMax(1e-6, number(o, "stepFine", s.stepFine));
  return s;
}

// ---------------------------------------------------------------- the supply

PowerSupply::PowerSupply(QObject *parent) : OutputDevice(parent, kValues)
{
  connect(deadlines(), &RequestDeadlines::expired, this, &PowerSupply::expired);
}

PowerSupply::~PowerSupply() = default;

PowerSupply::ChannelState PowerSupply::state(int ch) const
{
  return valid(ch) ? m_states[ch] : ChannelState();
}

PowerSupply::ChannelSettings PowerSupply::settings(int ch) const
{
  return ch >= 0 && ch < int(m_settings.size()) ? m_settings[ch] : ChannelSettings();
}

void PowerSupply::setSettings(int ch, const ChannelSettings &settings)
{
  if (ch < 0 || ch >= int(m_settings.size()) || m_settings[ch] == settings)
    return;
  m_settings[ch] = settings;
  Q_EMIT settingsChanged(ch);
}

void PowerSupply::setChannelSettingsJson(int ch, const QJsonObject &o)
{
  setSettings(ch, o.isEmpty() ? ChannelSettings() : ChannelSettings::fromJson(o));
}

double PowerSupply::minimum(int ch, Value v) const
{
  if (v != Value::Voltage)
    return 0;
  const ChannelInfo info = channel(ch);
  const double chosen = settings(ch).uMin;
  return std::isnan(chosen) ? info.uMin : qBound(info.uMin, chosen, info.uMax);
}

double PowerSupply::maximum(int ch, Value v) const
{
  const ChannelInfo info = channel(ch);
  switch (v)
  {
    case Value::Voltage:
    {
      const double chosen = settings(ch).uMax;
      return std::isnan(chosen) ? info.uMax : qBound(minimum(ch, v), chosen, info.uMax);
    }
    case Value::Current:
      return info.iMax;
    // up to a tenth above the rating: a threshold just over the highest setting
    case Value::Ovp:
      return info.uMax * 1.1;
    case Value::Ocp:
      return info.iMax * 1.1;
  }
  return 0;
}

double PowerSupply::limited(int ch, Value v, double value) const
{
  const ChannelInfo info = channel(ch);
  // rounded by division: 3.3 stays 3.3
  const double scale = std::pow(10.0, v == Value::Voltage || v == Value::Ovp ? info.uDecimals : info.iDecimals);
  return qBound(minimum(ch, v), std::round(value * scale) / scale, maximum(ch, v));
}

bool PowerSupply::canSet(int ch, Value v) const
{
  const Capability needed = v == Value::Voltage ? SetVoltage : v == Value::Current ? SetCurrent : Protection;
  return channel(ch).caps.testFlag(needed);
}

QColor PowerSupply::defaultColor(int ch)
{
  static const QColor colors[kMaxChannels] = { QColor(0xe0, 0xa0, 0x00), QColor(0x20, 0x90, 0xd0),
                                               QColor(0xd0, 0x40, 0x80), QColor(0x40, 0xa0, 0x40) };
  return colors[qBound(0, ch, kMaxChannels - 1)];
}

// ---------------------------------------------------------------- requests

bool PowerSupply::requestValue(int ch, Value v, double value, const void *owner)
{
  if (!sendable(ch, owner) || (m_states[ch].external && (!owner || owner != externalOwner(ch))) || !canSet(ch, v)
      || !std::isfinite(value))
    return false;
  const double r = limited(ch, v, value);
  Setting &s = m_states[ch].at(v);
  s.requested = r;
  s.state = SetState::Pending;
  s.error.clear();
  deadlines()->start(slot(ch, v));
  Q_EMIT stateChanged(ch);
  sendValue(ch, v, r);
  return true;
}

void PowerSupply::setArmed(bool armed)
{
  if (m_armed == armed)
    return;
  m_armed = armed;
  Q_EMIT armedChanged(armed);
}

void PowerSupply::expired(int slot)
{
  const int ch = slot / kValues;
  const Value v = kAllValues[size_t(slot % kValues)];
  if (valid(ch) && m_states[ch].at(v).state == SetState::Pending)
    failValue(ch, v, tr("No answer"));
}

// ---------------------------------------------------------------- the backend's answers

void PowerSupply::confirmValue(int ch, Value v, double value)
{
  if (!valid(ch))
    return;
  Setting &s = m_states[ch].at(v);
  const bool changed = !same(s.value, value);
  // the old value read back after a refusal: still not set, the reason stays
  if (s.state == SetState::Failed && !changed && !same(s.requested, value))
    return;
  s.value = value;
  s.state = SetState::Confirmed;
  s.error.clear();
  deadlines()->clear(slot(ch, v));
  Q_EMIT stateChanged(ch);
  if (changed && v == Value::Voltage)
    Q_EMIT setpointChanged(ch);
}

void PowerSupply::connectionLost()
{
  for (ChannelState &state : m_states)
    for (Value v : kAllValues)
      if (Setting &s = state.at(v); s.state == SetState::Failed)
      {
        s.state = SetState::Idle;
        s.error.clear();
      }
}

void PowerSupply::failValue(int ch, Value v, const QString &error)
{
  if (!valid(ch))
    return;
  Setting &s = m_states[ch].at(v);
  s.state = SetState::Failed;
  s.error = error;
  deadlines()->clear(slot(ch, v));
  Q_EMIT stateChanged(ch);
}

void PowerSupply::setMeasured(int ch, double u, double i, double p)
{
  if (!valid(ch))
    return;
  m_states[ch].u = u;
  m_states[ch].i = i;
  m_states[ch].p = p;
  Q_EMIT stateChanged(ch);
}

void PowerSupply::setMode(int ch, Mode mode)
{
  if (!valid(ch) || m_states[ch].mode == mode)
    return;
  m_states[ch].mode = mode;
  Q_EMIT stateChanged(ch);
}

void PowerSupply::setFault(int ch, const QString &fault)
{
  if (!valid(ch) || m_states[ch].fault == fault)
    return;
  m_states[ch].fault = fault;
  Q_EMIT stateChanged(ch);
}

void PowerSupply::channelsChanged()
{
  const int n = qBound(0, channelCount(), kMaxChannels);
  m_states.resize(n);
  m_settings.resize(n);
  channelsResized(n);
}
