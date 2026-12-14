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

PowerSupply::PowerSupply(QObject *parent)
  : OutputDevice(parent), m_currentDeadlines(new RequestDeadlines(this)), m_protectionDeadlines(new RequestDeadlines(this))
{
  connect(deadlines(), &RequestDeadlines::expired, this, &PowerSupply::expired);
  m_currentDeadlines->setTimeout(kDefaultConfirmTimeout);
  connect(m_currentDeadlines, &RequestDeadlines::expired, this, &PowerSupply::currentExpired);
  m_protectionDeadlines->setTimeout(kDefaultConfirmTimeout);
  connect(m_protectionDeadlines, &RequestDeadlines::expired, this, &PowerSupply::protectionExpired);
}

void PowerSupply::confirmTimeoutChanged(int ms)
{
  m_currentDeadlines->setTimeout(ms);
  m_protectionDeadlines->setTimeout(ms);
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

double PowerSupply::minVoltage(int ch) const
{
  const ChannelInfo info = channel(ch);
  const double chosen = settings(ch).uMin;
  return std::isnan(chosen) ? info.uMin : qBound(info.uMin, chosen, info.uMax);
}

double PowerSupply::maxVoltage(int ch) const
{
  const ChannelInfo info = channel(ch);
  const double chosen = settings(ch).uMax;
  return std::isnan(chosen) ? info.uMax : qBound(minVoltage(ch), chosen, info.uMax);
}

QColor PowerSupply::defaultColor(int ch)
{
  static const QColor colors[kMaxChannels] = { QColor(0xe0, 0xa0, 0x00), QColor(0x20, 0x90, 0xd0),
                                               QColor(0xd0, 0x40, 0x80), QColor(0x40, 0xa0, 0x40) };
  return colors[qBound(0, ch, kMaxChannels - 1)];
}

// ---------------------------------------------------------------- requests

bool PowerSupply::requestVoltage(int ch, double u)
{
  if (!sendable(ch) || m_states[ch].external || !(channel(ch).caps & SetVoltage) || std::isnan(u))
    return false;
  // rounded by division: 3.3 stays 3.3
  const double scale = std::pow(10.0, channel(ch).uDecimals);
  const double v = qBound(minVoltage(ch), std::round(u * scale) / scale, maxVoltage(ch));
  ChannelState &s = m_states[ch];
  s.requested = v;
  s.setState = SetState::Pending;
  s.error.clear();
  deadlines()->start(ch);
  Q_EMIT stateChanged(ch);
  sendVoltage(ch, v);
  return true;
}

bool PowerSupply::requestCurrent(int ch, double i)
{
  if (!sendable(ch) || m_states[ch].external || !(channel(ch).caps & SetCurrent) || !std::isfinite(i))
    return false;
  const ChannelInfo info = channel(ch);
  const double scale = std::pow(10.0, info.iDecimals);
  const double value = qBound(0.0, std::round(i * scale) / scale, info.iMax);
  ChannelState &state = m_states[ch];
  state.currentRequested = value;
  state.currentSetState = SetState::Pending;
  state.error.clear();
  m_currentDeadlines->start(ch);
  Q_EMIT stateChanged(ch);
  sendCurrent(ch, value);
  return true;
}

void PowerSupply::confirmCurrent(int ch, double i)
{
  if (!valid(ch)) return;
  ChannelState &state = m_states[ch];
  state.currentSetpoint = i;
  state.currentSetState = SetState::Confirmed;
  state.error.clear();
  m_currentDeadlines->clear(ch);
  Q_EMIT stateChanged(ch);
}

void PowerSupply::failCurrent(int ch, const QString &error)
{
  if (!valid(ch)) return;
  m_states[ch].currentSetState = SetState::Failed;
  m_states[ch].error = error;
  m_currentDeadlines->clear(ch);
  Q_EMIT stateChanged(ch);
}

bool PowerSupply::requestProtection(int ch, Limit which, double value)
{
  if (!sendable(ch) || m_states[ch].external || !(channel(ch).caps & Protection) || !std::isfinite(value))
    return false;
  const ChannelInfo info = channel(ch);
  const bool ovp = which == Limit::Ovp;
  const double scale = std::pow(10.0, ovp ? info.uDecimals : info.iDecimals);
  // up to a tenth above the rating: a threshold just over the highest setting
  const double bounded = qBound(0.0, std::round(value * scale) / scale, (ovp ? info.uMax : info.iMax) * 1.1);
  m_states[ch].protectionSetState = SetState::Pending;
  m_states[ch].error.clear();
  m_protectionDeadlines->start(ch);
  Q_EMIT stateChanged(ch);
  sendProtection(ch, which, bounded);
  return true;
}

void PowerSupply::confirmProtection(int ch, Limit which, double value)
{
  if (!valid(ch))
    return;
  ChannelState &state = m_states[ch];
  (which == Limit::Ovp ? state.ovp : state.ocp) = value;
  state.protectionSetState = SetState::Confirmed;
  m_protectionDeadlines->clear(ch);
  Q_EMIT stateChanged(ch);
}

void PowerSupply::failProtection(int ch, const QString &error)
{
  if (!valid(ch))
    return;
  m_states[ch].protectionSetState = SetState::Failed;
  m_states[ch].error = error;
  m_protectionDeadlines->clear(ch);
  Q_EMIT stateChanged(ch);
}

void PowerSupply::protectionExpired(int ch)
{
  if (valid(ch) && m_states[ch].protectionSetState == SetState::Pending)
    failProtection(ch, tr("No answer"));
}

void PowerSupply::setArmed(bool armed)
{
  if (m_armed == armed)
    return;
  m_armed = armed;
  Q_EMIT armedChanged(armed);
}

void PowerSupply::expired(int ch)
{
  if (valid(ch) && m_states[ch].setState == SetState::Pending)
    failVoltage(ch, tr("No answer"));
}

void PowerSupply::currentExpired(int ch)
{
  if (valid(ch) && m_states[ch].currentSetState == SetState::Pending)
    failCurrent(ch, tr("No answer"));
}

// ---------------------------------------------------------------- the backend's answers

void PowerSupply::confirmVoltage(int ch, double u)
{
  if (!valid(ch))
    return;
  ChannelState &s = m_states[ch];
  const bool changed = !same(s.setpoint, u);
  s.setpoint = u;
  s.setState = SetState::Confirmed;
  s.error.clear();
  deadlines()->clear(ch);
  Q_EMIT stateChanged(ch);
  if (changed)
    Q_EMIT setpointChanged(ch);
}

void PowerSupply::failVoltage(int ch, const QString &error)
{
  if (!valid(ch))
    return;
  m_states[ch].setState = SetState::Failed;
  m_states[ch].error = error;
  deadlines()->clear(ch);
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
  m_currentDeadlines->resize(n);
  m_protectionDeadlines->resize(n);
  channelsResized(n);
}
