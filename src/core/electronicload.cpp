// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/electronicload.h"
#include "core/requestdeadlines.h"

#include <cmath>

// ---------------------------------------------------------------- state and settings

ElectronicLoad::Mode ElectronicLoad::ChannelState::mode() const
{
  const double m = at(Value::Mode).value;
  return std::isnan(m) ? Mode::CC : kAllModes[size_t(qBound(0, int(m), kModes - 1))];
}

double ElectronicLoad::ChannelState::r() const
{
  return std::isfinite(u) && std::isfinite(i) && i > 1e-9 ? u / i : kNone;
}

QJsonObject ElectronicLoad::ChannelSettings::toJson() const
{
  QJsonObject o;
  putJson(o);
  return o;
}

ElectronicLoad::ChannelSettings ElectronicLoad::ChannelSettings::fromJson(const QJsonObject &o)
{
  ChannelSettings s;
  s.readJson(o);
  return s;
}

// ---------------------------------------------------------------- the load

ElectronicLoad::ElectronicLoad(QObject *parent) : OutputDevice(parent, kValues)
{
  connect(deadlines(), &RequestDeadlines::expired, this, &ElectronicLoad::expired);
}

ElectronicLoad::~ElectronicLoad() = default;

ElectronicLoad::ChannelState ElectronicLoad::state(int ch) const
{
  return valid(ch) ? m_states[ch] : ChannelState();
}

ElectronicLoad::ChannelSettings ElectronicLoad::settings(int ch) const
{
  return ch >= 0 && ch < int(m_settings.size()) ? m_settings[ch] : ChannelSettings();
}

void ElectronicLoad::setSettings(int ch, const ChannelSettings &settings)
{
  if (ch < 0 || ch >= int(m_settings.size()) || m_settings[ch] == settings)
    return;
  m_settings[ch] = settings;
  Q_EMIT settingsChanged(ch);
}

void ElectronicLoad::setChannelSettingsJson(int ch, const QJsonObject &o)
{
  setSettings(ch, o.isEmpty() ? ChannelSettings() : ChannelSettings::fromJson(o));
}

ElectronicLoad::Value ElectronicLoad::valueOf(Mode mode)
{
  switch (mode)
  {
    case Mode::CV: return Value::Voltage;
    case Mode::CR: return Value::Resistance;
    case Mode::CP: return Value::Power;
    case Mode::CC: break;
  }
  return Value::Current;
}

QString ElectronicLoad::unitOf(Value v)
{
  switch (v)
  {
    case Value::Current:    return QStringLiteral("A");
    case Value::Voltage:    return QStringLiteral("V");
    case Value::Resistance: return QStringLiteral("Ω");
    case Value::Power:      return QStringLiteral("W");
    case Value::Mode:       break;
  }
  return QString();
}

QString ElectronicLoad::name(Mode mode)
{
  static const char *names[kModes] = { "CC", "CV", "CR", "CP" };
  return QString::fromLatin1(names[int(mode)]);
}

double ElectronicLoad::minimum(int ch, Value v) const
{
  return v == Value::Resistance ? channel(ch).rMin : 0;
}

double ElectronicLoad::maximum(int ch, Value v) const
{
  const ChannelInfo info = channel(ch);
  switch (v)
  {
    case Value::Current:    return info.iMax;
    case Value::Voltage:    return info.uMax;
    case Value::Resistance: return info.rMax;
    case Value::Power:      return info.pMax;
    case Value::Mode:       break;
  }
  return kModes - 1;
}

double ElectronicLoad::limited(int ch, Value v, double value) const
{
  if (v == Value::Mode)
    return qBound(0, int(std::lround(value)), kModes - 1);
  const ChannelInfo info = channel(ch);
  const int decimals = v == Value::Current ? info.iDecimals : v == Value::Voltage ? info.uDecimals
                       : v == Value::Resistance                                    ? info.rDecimals
                                                                                   : info.pDecimals;
  // rounded by division: 3.3 stays 3.3
  const double scale = std::pow(10.0, decimals);
  return qBound(minimum(ch, v), std::round(value * scale) / scale, maximum(ch, v));
}

bool ElectronicLoad::canSet(int ch, Value v) const
{
  const ChannelInfo info = channel(ch);
  if (v == Value::Mode)
    return info.modes != 0;
  for (Mode m : kAllModes)
    if (valueOf(m) == v)
      return info.has(m);
  return false;
}

QColor ElectronicLoad::defaultColor(int ch)
{
  // the supply's colours: one for each of four, readable on every LCD
  static const QColor colors[kMaxChannels] = { QColor(0xe0, 0xa0, 0x00), QColor(0x20, 0x90, 0xd0),
                                               QColor(0xd0, 0x40, 0x80), QColor(0x40, 0xa0, 0x40) };
  return colors[qBound(0, ch, kMaxChannels - 1)];
}

// ---------------------------------------------------------------- requests

bool ElectronicLoad::requestValue(int ch, Value v, double value, const void *owner)
{
  if (!sendable(ch, owner) || (m_states[ch].external && (!owner || owner != externalOwner(ch))) || !canSet(ch, v)
      || !std::isfinite(value))
    return false;
  // a mode the channel lacks is not sent
  const double r = limited(ch, v, value);
  if (v == Value::Mode && !channel(ch).has(kAllModes[size_t(r)]))
    return false;
  Setting &s = m_states[ch].at(v);
  s.requested = r;
  s.state = SetState::Pending;
  s.error.clear();
  deadlines()->start(slot(ch, v));
  Q_EMIT stateChanged(ch);
  sendValue(ch, v, r);
  return true;
}

bool ElectronicLoad::requestMode(int ch, Mode mode, const void *owner)
{
  return requestValue(ch, Value::Mode, int(mode), owner);
}

void ElectronicLoad::expired(int slot)
{
  const int ch = slot / kValues;
  const Value v = kAllValues[size_t(slot % kValues)];
  if (valid(ch) && m_states[ch].at(v).state == SetState::Pending)
    failValue(ch, v, tr("No answer"));
}

// ---------------------------------------------------------------- the backend's answers

void ElectronicLoad::confirmValue(int ch, Value v, double value)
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
  // what it draws changed: the mode, or the setpoint of the mode it is in
  if (changed && (v == Value::Mode || v == valueOf(m_states[ch].mode())))
    Q_EMIT setpointChanged(ch);
}

void ElectronicLoad::failValue(int ch, Value v, const QString &error)
{
  if (!valid(ch))
    return;
  Setting &s = m_states[ch].at(v);
  s.state = SetState::Failed;
  s.error = error;
  deadlines()->clear(slot(ch, v));
  Q_EMIT stateChanged(ch);
}

void ElectronicLoad::connectionLost()
{
  for (ChannelState &state : m_states)
    for (Value v : kAllValues)
      if (Setting &s = state.at(v); s.state == SetState::Failed)
      {
        s.state = SetState::Idle;
        s.error.clear();
      }
}

void ElectronicLoad::setMeasured(int ch, double u, double i, double p)
{
  if (!valid(ch))
    return;
  m_states[ch].u = u;
  m_states[ch].i = i;
  m_states[ch].p = std::isnan(p) && std::isfinite(u) && std::isfinite(i) ? u * i : p;
  Q_EMIT stateChanged(ch);
}

void ElectronicLoad::setFault(int ch, const QString &fault)
{
  if (!valid(ch) || m_states[ch].fault == fault)
    return;
  m_states[ch].fault = fault;
  Q_EMIT stateChanged(ch);
}

void ElectronicLoad::channelsChanged()
{
  const int n = qBound(0, channelCount(), kMaxChannels);
  m_states.resize(n);
  m_settings.resize(n);
  channelsResized(n);
}
