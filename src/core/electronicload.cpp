// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/electronicload.h"

#include <cmath>

// ---------------------------------------------------------------- state and settings

ElectronicLoad::Mode ElectronicLoad::ChannelState::mode() const
{
  const double m = at(Value::Mode).value;
  return std::isnan(m) ? Mode::CC : kAllModes[size_t(qBound(0, int(m), kModes - 1))];
}

bool ElectronicLoad::ChannelState::modeKnown() const
{
  return !std::isnan(at(Value::Mode).value);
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

ElectronicLoad::ElectronicLoad(QObject *parent) : OutputChannels(parent, kValues)
{
}

ElectronicLoad::~ElectronicLoad() = default;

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
  startSetting(ch, int(v), r);
  sendValue(ch, v, r);
  return true;
}

bool ElectronicLoad::requestMode(int ch, Mode mode, const void *owner)
{
  return requestValue(ch, Value::Mode, int(mode), owner);
}

// ---------------------------------------------------------------- read before on

quint32 ElectronicLoad::readFirst(int ch) const
{
  const quint32 first = kReadOutput | (canSet(ch, Value::Mode) ? readBit(int(Value::Mode)) : 0);
  // a mode QtDMM does not set (a list running) has no setpoint here
  const ChannelState &s = m_states[ch];
  const Value v = valueOf(s.mode());
  return s.modeKnown() && canSet(ch, v) ? first | readBit(int(v)) : first;
}

void ElectronicLoad::forgetRead(int ch)
{
  m_states[ch].otherMode.clear();
  OutputDevice::forgetRead(ch);
}

// ---------------------------------------------------------------- the backend's answers

void ElectronicLoad::confirmValue(int ch, Value v, double value)
{
  // what it draws changed: the mode, or the setpoint of the mode it is in
  if (confirmSetting(ch, int(v), value).value_or(false) && (v == Value::Mode || v == valueOf(m_states[ch].mode())))
    Q_EMIT setpointChanged(ch);
}

void ElectronicLoad::failValue(int ch, Value v, const QString &error)
{
  failSetting(ch, int(v), error);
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

void ElectronicLoad::setOtherMode(int ch, const QString &mode)
{
  if (!valid(ch) || m_states[ch].otherMode == mode)
    return;
  m_states[ch].otherMode = mode;
  Q_EMIT stateChanged(ch);
}
