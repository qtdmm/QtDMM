// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/powersupply.h"
#include "core/offkeeper.h"
#include "core/requestdeadlines.h"

#include <QJsonArray>
#include <QScopedValueRollback>

#include <cmath>

namespace
{
// NaN as no entry: JSON has no NaN
void putNumber(QJsonObject &o, const char *key, double v)
{
  if (!std::isnan(v))
    o.insert(key, v);
}

double number(const QJsonObject &o, const char *key, double fallback)
{
  return o.contains(key) ? o.value(key).toDouble(fallback) : fallback;
}

bool same(double a, double b)
{
  return (std::isnan(a) && std::isnan(b)) || a == b;
}
}

// ---------------------------------------------------------------- settings

bool PowerSupply::ChannelSettings::operator==(const ChannelSettings &o) const
{
  return shown == o.shown && color == o.color && same(uMin, o.uMin) && same(uMax, o.uMax)
         && stepCoarse == o.stepCoarse && stepFine == o.stepFine;
}

QJsonObject PowerSupply::ChannelSettings::toJson() const
{
  QJsonObject o;
  o.insert("shown", shown);
  if (color.isValid())
    o.insert("color", color.name());
  putNumber(o, "uMin", uMin);
  putNumber(o, "uMax", uMax);
  o.insert("stepCoarse", stepCoarse);
  o.insert("stepFine", stepFine);
  return o;
}

PowerSupply::ChannelSettings PowerSupply::ChannelSettings::fromJson(const QJsonObject &o)
{
  ChannelSettings s;
  s.shown = o.value("shown").toBool(true);
  s.color = o.contains("color") ? QColor(o.value("color").toString()) : QColor();
  s.uMin = number(o, "uMin", kNone);
  s.uMax = number(o, "uMax", kNone);
  s.stepCoarse = qMax(1e-6, number(o, "stepCoarse", s.stepCoarse));
  s.stepFine = qMax(1e-6, number(o, "stepFine", s.stepFine));
  return s;
}

// ---------------------------------------------------------------- the supply

PowerSupply::PowerSupply(QObject *parent)
  : QObject(parent), m_deadlines(new RequestDeadlines(this)), m_currentDeadlines(new RequestDeadlines(this))
  , m_protectionDeadlines(new RequestDeadlines(this))
{
  m_off = new OffKeeper([this](int ch, bool first) { sendOff(ch, first && m_dropOthers); }, this);
  connect(m_off, &OffKeeper::pendingChanged, this, &PowerSupply::offPendingChanged);
  m_deadlines->setTimeout(kDefaultConfirmTimeout);
  connect(m_deadlines, &RequestDeadlines::expired, this, &PowerSupply::expired);
  m_currentDeadlines->setTimeout(kDefaultConfirmTimeout);
  connect(m_currentDeadlines, &RequestDeadlines::expired, this, &PowerSupply::currentExpired);
  m_protectionDeadlines->setTimeout(kDefaultConfirmTimeout);
  connect(m_protectionDeadlines, &RequestDeadlines::expired, this, &PowerSupply::protectionExpired);
}

int PowerSupply::confirmTimeout() const
{
  return m_deadlines->timeout();
}

void PowerSupply::setConfirmTimeout(int ms)
{
  m_deadlines->setTimeout(ms);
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

QJsonObject PowerSupply::settingsJson() const
{
  QJsonArray channels;
  for (const ChannelSettings &s : m_settings)
    channels.append(s.toJson());
  return QJsonObject{ { "channels", channels } };
}

void PowerSupply::setSettingsJson(const QJsonObject &o)
{
  const QJsonArray channels = o.value("channels").toArray();
  for (int ch = 0; ch < int(m_settings.size()); ++ch)
    setSettings(ch, ch < channels.size() ? ChannelSettings::fromJson(channels[ch].toObject()) : ChannelSettings());
}

QList<int> PowerSupply::shownChannels() const
{
  QList<int> list;
  for (int ch = 0; ch < int(m_settings.size()); ++ch)
    if (m_settings[ch].shown)
      list << ch;
  return list;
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

QColor PowerSupply::color(int ch) const
{
  const QColor chosen = settings(ch).color;
  return chosen.isValid() ? chosen : defaultColor(ch);
}

// ---------------------------------------------------------------- requests

bool PowerSupply::sendable(int ch) const
{
  return valid(ch) && m_settings[ch].shown && m_states[ch].connected && controlAllowed();
}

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
  m_deadlines->start(ch);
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

bool PowerSupply::requestOutput(int ch, bool on)
{
  if (!sendable(ch))
    return false;
  if (!on)
    switchOff(ch);
  else
  {
    Q_EMIT onRequested(ch);
    m_off->forget(ch);
    sendOutput(ch, true);
  }
  return true;
}

void PowerSupply::setArmed(bool armed)
{
  if (m_armed == armed)
    return;
  m_armed = armed;
  Q_EMIT armedChanged(armed);
}

void PowerSupply::allOff()
{
  setArmed(false);
  // off is always safe: also while set from outside or not released for
  // control (the emergency off, OutputRegistry)
  const QScopedValueRollback<bool> drop(m_dropOthers, true);
  for (int ch : shownChannels())
    switchOff(ch);
}

void PowerSupply::switchOff(int ch)
{
  if (valid(ch) && m_settings[ch].shown)
    m_off->want(ch);
}

bool PowerSupply::offPending() const
{
  return m_off->pending();
}

QList<int> PowerSupply::offPendingChannels() const
{
  return m_off->channels();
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
  m_deadlines->clear(ch);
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
  m_deadlines->clear(ch);
  Q_EMIT stateChanged(ch);
}

void PowerSupply::confirmOutput(int ch, bool on)
{
  if (!on)
    m_off->confirmed(ch);
  if (!valid(ch) || m_states[ch].output == on)
    return;
  m_states[ch].output = on;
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

void PowerSupply::setExternal(int ch, bool external)
{
  if (!valid(ch) || m_states[ch].external == external)
    return;
  m_states[ch].external = external;
  Q_EMIT stateChanged(ch);
}

void PowerSupply::setFault(int ch, const QString &fault)
{
  if (!valid(ch) || m_states[ch].fault == fault)
    return;
  m_states[ch].fault = fault;
  Q_EMIT stateChanged(ch);
}

void PowerSupply::setConnected(bool connected)
{
  if (!connected)
    setArmed(false);
  for (int ch = 0; ch < int(m_states.size()); ++ch)
    if (m_states[ch].connected != connected)
    {
      m_states[ch].connected = connected;
      Q_EMIT stateChanged(ch);
    }
}

void PowerSupply::channelsChanged()
{
  const int n = qBound(0, channelCount(), kMaxChannels);
  m_states.resize(n);
  m_settings.resize(n);
  m_deadlines->resize(n);
  m_currentDeadlines->resize(n);
  m_protectionDeadlines->resize(n);
  for (int ch = 0; ch < n; ++ch)
    Q_EMIT settingsChanged(ch);
}
