// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/relaycard.h"

QJsonObject RelayCard::ChannelSettings::toJson() const
{
  QJsonObject o;
  putJson(o);
  if (!name.isEmpty())
    o.insert("name", name);
  if (stays)
    o.insert("stays", true);
  if (!ask)
    o.insert("ask", false);
  return o;
}

RelayCard::ChannelSettings RelayCard::ChannelSettings::fromJson(const QJsonObject &o)
{
  ChannelSettings s;
  s.readJson(o);
  s.name = o.value("name").toString().trimmed();
  s.stays = o.value("stays").toBool();
  s.ask = o.value("ask").toBool(true);
  return s;
}

RelayCard::RelayCard(QObject *parent) : OutputDevice(parent)
{
}

RelayCard::~RelayCard() = default;

RelayCard::ChannelState RelayCard::state(int ch) const
{
  return valid(ch) ? m_states[ch] : ChannelState();
}

RelayCard::ChannelSettings RelayCard::settings(int ch) const
{
  return valid(ch) ? m_settings[ch] : ChannelSettings();
}

void RelayCard::setSettings(int ch, const ChannelSettings &settings)
{
  if (!valid(ch) || m_settings[ch] == settings)
    return;
  m_settings[ch] = settings;
  Q_EMIT settingsChanged(ch);
}

void RelayCard::setChannelSettingsJson(int ch, const QJsonObject &o)
{
  setSettings(ch, ChannelSettings::fromJson(o));
}

QString RelayCard::name(int ch) const
{
  const QString chosen = settings(ch).name;
  return chosen.isEmpty() ? ownName(ch) : chosen;
}

QString RelayCard::ownName(int ch) const
{
  return QStringLiteral("R%1").arg(ch + 1);
}

void RelayCard::setConfirm(bool confirm)
{
  if (m_confirm == confirm)
    return;
  m_confirm = confirm;
  if (!confirm)
    setArmed(false);   // nothing left to arm for
  Q_EMIT settingsChanged(-1);
}

QColor RelayCard::defaultColor(int ch)
{
  Q_UNUSED(ch);   // up to 32: the name tells them apart, not a colour
  return QColor(0x20, 0x90, 0xd0);
}

bool RelayCard::dropsWithAllOff(int ch) const
{
  return !m_settings[ch].stays;
}

// ---------------------------------------------------------------- requests and answers

void RelayCard::startRelay(int ch, bool on)
{
  // an off is repeated until confirmed: its deadline runs from the first one
  const Setting &s = m_states[ch].relay;
  const bool again = !on && s.requested == 0 && (s.state == SetState::Pending || s.state == SetState::Failed || m_offHeld);
  if (!again)
    startSetting(ch, 0, on ? 1 : 0);
}

void RelayCard::sendOutput(int ch, bool on)
{
  startRelay(ch, on);
  sendRelay(ch, on);
}

void RelayCard::sendOff(int ch, bool dropOthers)
{
  startRelay(ch, false);
  sendRelayOff(ch, dropOthers);
}

void RelayCard::confirmRelay(int ch, bool on)
{
  if (!valid(ch))
    return;
  confirmSetting(ch, 0, on ? 1 : 0);
  if (m_offHeld)
    showOutput(ch, on);
  else
    confirmOutput(ch, on);
}

void RelayCard::failRelay(int ch, const QString &error)
{
  failSetting(ch, 0, error);
}

void RelayCard::connectionLost()
{
  m_offHeld = false;
  // who knows what the relays do meanwhile
  for (ChannelState &s : m_states)
    s.relay = Setting();
}

void RelayCard::channelsChanged()
{
  const int n = qBound(0, channelCount(), kMaxChannels);
  m_states.resize(n);
  m_settings.resize(n);
  channelsResized(n);
}
