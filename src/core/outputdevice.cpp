// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/outputdevice.h"

#include <QJsonArray>
#include <QScopedValueRollback>
#include <QTimer>

#include <algorithm>
#include <cmath>

#include "core/offkeeper.h"
#include "core/requestdeadlines.h"

// ---------------------------------------------------------------- helpers

void OutputDevice::putNumber(QJsonObject &o, const char *key, double v)
{
  if (!std::isnan(v))
    o.insert(key, v);
}

double OutputDevice::number(const QJsonObject &o, const char *key, double fallback)
{
  return o.contains(key) ? o.value(key).toDouble(fallback) : fallback;
}

bool OutputDevice::same(double a, double b)
{
  return (std::isnan(a) && std::isnan(b)) || a == b;
}

void OutputDevice::SettingsCommon::putJson(QJsonObject &o) const
{
  o.insert("shown", shown);
  if (color.isValid())
    o.insert("color", color.name());
}

void OutputDevice::SettingsCommon::readJson(const QJsonObject &o)
{
  shown = o.value("shown").toBool(true);
  color = o.contains("color") ? QColor(o.value("color").toString()) : QColor();
}

// ---------------------------------------------------------------- the device

OutputDevice::OutputDevice(QObject *parent, int requestsPerChannel)
  : QObject(parent), m_readTimer(new QTimer(this)), m_deadlines(new RequestDeadlines(this)), m_requests(requestsPerChannel)
{
  m_off = new OffKeeper([this](int ch, bool first) { sendOff(ch, first && m_dropOthers); }, this);
  connect(m_off, &OffKeeper::pendingChanged, this, &OutputDevice::offPendingChanged);
  m_readTimer->setInterval(kReadAgainMs);
  connect(m_readTimer, &QTimer::timeout, this, &OutputDevice::readAgain);
  m_deadlines->setTimeout(kDefaultConfirmTimeout);
  // a value not read back in time (settingOf())
  connect(m_deadlines, &RequestDeadlines::expired, this, [this](int slot)
  {
    const int ch = slot / m_requests;
    if (const Setting *s = valid(ch) ? settingOf(ch, slot % m_requests) : nullptr; s && s->state == SetState::Pending)
      failSetting(ch, slot % m_requests, tr("No answer"));
  });
}

void OutputDevice::startSetting(int ch, int index, double requested)
{
  Setting *s = valid(ch) ? settingOf(ch, index) : nullptr;
  if (!s)
    return;
  s->requested = requested;
  s->state = SetState::Pending;
  s->error.clear();
  m_deadlines->start(ch * m_requests + index);
  Q_EMIT settingRequested(ch);
  Q_EMIT stateChanged(ch);
}

std::optional<bool> OutputDevice::confirmSetting(int ch, int index, double value)
{
  Setting *s = valid(ch) ? settingOf(ch, index) : nullptr;
  if (!s)
    return std::nullopt;
  const bool changed = !same(s->value, value);
  // the old value read back after a refusal: still not set, the reason stays
  if (s->state == SetState::Failed && !changed && !same(s->requested, value))
  {
    markRead(ch, readBit(index));
    return std::nullopt;
  }
  s->value = value;
  markRead(ch, readBit(index));
  s->state = SetState::Confirmed;
  s->error.clear();
  m_deadlines->clear(ch * m_requests + index);
  Q_EMIT stateChanged(ch);
  return changed;
}

void OutputDevice::failSetting(int ch, int index, const QString &error)
{
  Setting *s = valid(ch) ? settingOf(ch, index) : nullptr;
  if (!s)
    return;
  const bool known = s->state == SetState::Failed && s->error == error;   // an off repeated
  s->state = SetState::Failed;
  s->error = error;
  m_deadlines->clear(ch * m_requests + index);
  Q_EMIT stateChanged(ch);
  if (!known)
    Q_EMIT requestFailed(ch, error);
}

OutputDevice::~OutputDevice() = default;

QJsonObject OutputDevice::settingsJson() const
{
  QJsonArray channels;
  for (int ch = 0; ch < m_channels; ++ch)
    channels.append(channelSettingsJson(ch));
  return QJsonObject{ { "channels", channels } };
}

void OutputDevice::setSettingsJson(const QJsonObject &o)
{
  const QJsonArray channels = o.value("channels").toArray();
  for (int ch = 0; ch < m_channels; ++ch)
    setChannelSettingsJson(ch, ch < channels.size() ? channels[ch].toObject() : QJsonObject());
}

QList<int> OutputDevice::shownChannels() const
{
  QList<int> list;
  for (int ch = 0; ch < m_channels; ++ch)
    if (commonSettings(ch).shown)
      list << ch;
  return list;
}

bool OutputDevice::offReaches(int ch) const
{
  // a hidden output that reads as on is switched off too: hiding must not
  // take it out of the emergency off (R31-01)
  return valid(ch) && (commonSettings(ch).shown || common(ch).output);
}

QColor OutputDevice::color(int ch) const
{
  const QColor chosen = valid(ch) ? commonSettings(ch).color : QColor();
  return chosen.isValid() ? chosen : defaultColorOf(ch);
}

int OutputDevice::confirmTimeout() const
{
  return m_deadlines->timeout();
}

void OutputDevice::setConfirmTimeout(int ms)
{
  m_deadlines->setTimeout(ms);
}

bool OutputDevice::sendable(int ch, const void *owner) const
{
  if (!valid(ch))
    return false;
  const bool lockedOut = common(ch).external && (owner == nullptr || owner != externalOwner(ch));
  return commonSettings(ch).shown && common(ch).connected && !(blocksExternal() && lockedOut) && controlAllowed();
}

bool OutputDevice::claimExternal(int ch, const void *owner, const QString &name)
{
  if (!valid(ch) || !owner)
    return false;
  const void *had = externalOwner(ch);
  if (had && had != owner)
    return false;
  // held already and renamed: the tooltips say the new name
  const bool renamed = had == owner && m_ownerNames.value(ch) != name;
  m_owners.insert(ch, owner);
  m_ownerNames.insert(ch, name);
  setExternal(ch, true);
  if (renamed)
    Q_EMIT stateChanged(ch);
  return true;
}

void OutputDevice::releaseExternal(int ch, const void *owner)
{
  if (!owner || externalOwner(ch) != owner)
    return;
  m_owners.remove(ch);
  m_ownerNames.remove(ch);
  setExternal(ch, false);
}

bool OutputDevice::requestOutput(int ch, bool on, bool person)
{
  // off is always allowed where an off reaches: also while a node holds the
  // channel (EXT) or the device is away, it goes when it is back (R33-02)
  if (!on)
  {
    if (!offReaches(ch))
      return false;
    switchOff(ch);
    return true;
  }
  if (!sendable(ch))
    return false;
  if (const Reading r = reading(ch); r == Reading::Waiting || (r == Reading::Silent && !person))
    return false;
  Q_EMIT onRequested(ch);
  m_off->forget(ch);
  const bool held = m_heldOff.remove(ch);
  m_onBy.remove(ch);
  sendOutput(ch, true);
  if (held)
    Q_EMIT stateChanged(ch);   // the fronts say it is held
  return true;
}

bool OutputDevice::switchOnBy(int ch, const QString &by)
{
  // an off not confirmed yet: it reads as on, but is switched on here
  const bool ours = !outputOn(ch) || m_off->pending(ch) || m_onBy.contains(ch);
  if (!requestOutput(ch, true))
    return false;
  if (ours)
    m_onBy.insert(ch, by);
  return true;
}

void OutputDevice::setArmed(bool armed)
{
  if (m_armed == armed)
    return;
  m_armed = armed;
  Q_EMIT armedChanged(armed);
}

void OutputDevice::allOff(bool everyOne)
{
  setArmed(false);
  outputsDisarmed();
  Q_EMIT disarmed();
  // off is always safe: also while set from outside or not released for
  // control (the emergency off, OutputRegistry)
  const QScopedValueRollback<bool> drop(m_dropOthers, true);
  for (int ch = 0; ch < m_channels; ++ch)
    if (offReaches(ch) && (everyOne || dropsWithAllOff(ch)))
      switchOff(ch);
}

void OutputDevice::switchOff(int ch)
{
  if (!offReaches(ch))
    return;
  m_onBy.remove(ch);
  const bool newly = !m_off->channels().contains(ch);
  m_off->want(ch);
  // offPendingChanged() comes only with the first one waiting: the fronts
  // show each newly waiting off by its channel (R34 nit to C1)
  if (newly)
    Q_EMIT stateChanged(ch);
}

void OutputDevice::holdOff(int ch, const QString &by)
{
  if (!offReaches(ch))
    return;
  m_heldOff.insert(ch, by);
  switchOff(ch);
  Q_EMIT stateChanged(ch);   // also when it was off: the fronts say it is held
}

bool OutputDevice::offPending() const
{
  return m_off->pending();
}

QList<int> OutputDevice::offPendingChannels() const
{
  return m_off->channels();
}

void OutputDevice::confirmOutput(int ch, bool on)
{
  if (!on)
    m_off->confirmed(ch);
  showOutput(ch, on);
}

void OutputDevice::showOutput(int ch, bool on)
{
  markRead(ch, kReadOutput);
  if (!valid(ch) || common(ch).output == on)
    return;
  common(ch).output = on;
  // on again after a confirmed off: somebody did it at the device itself
  if (on && !m_off->pending(ch))
    m_heldOff.remove(ch);
  Q_EMIT stateChanged(ch);
  outputConfirmed(ch);
}

void OutputDevice::setExternal(int ch, bool external)
{
  if (!valid(ch) || common(ch).external == external)
    return;
  common(ch).external = external;
  Q_EMIT stateChanged(ch);
}

void OutputDevice::setConnected(bool connected)
{
  if (!connected)
  {
    setArmed(false);
    outputsDisarmed();
    // what failed before says nothing of the next connection
    for (int ch = 0; ch < m_channels; ++ch)
      for (int index = 0; index < m_requests; ++index)
        if (Setting *st = settingOf(ch, index); st && st->state == SetState::Failed)
        {
          st->state = SetState::Idle;
          st->error.clear();
        }
    connectionLost();
    Q_EMIT disarmed();
  }
  for (int ch = 0; ch < m_channels; ++ch)
    if (common(ch).connected != connected)
    {
      common(ch).connected = connected;
      Q_EMIT stateChanged(ch);
    }
}

// ---------------------------------------------------------------- read before on

void OutputDevice::setConnected(bool connected, bool linkUp)
{
  if (!linkUp || !m_readsFirst)
    linkLost();
  setConnected(connected);
  if (linkUp && !m_linkUp)
    linkBack();
}

quint32 OutputDevice::missing(int ch) const
{
  return m_readsFirst && valid(ch) ? readFirst(ch) & ~m_read.value(ch) : 0;
}

quint32 OutputDevice::untold(int ch) const
{
  quint32 bits = 0;
  for (int bit = 0; bit < 32; ++bit)
    if (m_untold.value(ch * 32 + bit) >= kReadTries)
      bits |= readBit(bit);
  return bits;
}

quint32 OutputDevice::underWay() const
{
  return missing(m_readingChannel) & m_askedFor.value(m_readingChannel);
}

void OutputDevice::countUntold(quint32 what)
{
  for (int bit = 0; bit < 32; ++bit)
    if (what & readBit(bit))
      ++m_untold[m_readingChannel * 32 + bit];
}

OutputDevice::Reading OutputDevice::reading(int ch) const
{
  const quint32 left = missing(ch);
  if (left == 0)
    return Reading::Done;
  return m_linkUp && (m_quietTries >= kQuietTries || !toAsk(ch)) ? Reading::Silent : Reading::Waiting;
}

quint32 OutputDevice::toAsk(int ch) const
{
  return missing(ch) & ~untold(ch);
}

bool OutputDevice::isReading() const
{
  const QList<int> shown = shownChannels();
  return m_linkUp && std::any_of(shown.cbegin(), shown.cend(), [this](int ch) { return reading(ch) == Reading::Waiting; });
}

void OutputDevice::linkLost()
{
  if (m_readsFirst && !m_linkUp)
    return;
  // perhaps over the question under way, or over others it does not answer:
  // what it never told stays known, unless it is really away (linkBack());
  // what it told before is asked anew
  if (const quint32 question = underWay())
    countUntold(question);
  else
    m_untold.removeIf([this](const QHash<int, int>::iterator &it) { return m_toldBefore.contains(it.key()); });
  if (!m_toldBefore.isEmpty())
    m_quietTries = 0;
  m_away.start();
  m_readsFirst = true;
  m_linkUp = false;
  m_readingChannel = -1;
  m_readTimer->stop();
  m_read.clear();
  m_askedFor.clear();
  for (int ch = 0; ch < m_channels; ++ch)
  {
    forgetRead(ch);
    Q_EMIT stateChanged(ch);
  }
}

void OutputDevice::linkBack()
{
  m_linkUp = true;
  if (m_away.hasExpired(kAwayMs))
  {
    m_untold.clear();
    m_quietTries = 0;
  }
  askNext();
}

void OutputDevice::readSoon(int ch)
{
  if (!valid(ch))
    return;
  m_readSoon = ch;
  if (m_linkUp && ch != m_readingChannel && toAsk(ch))
    askNext();
}

void OutputDevice::askNext()
{
  int next = m_readSoon >= 0 && toAsk(m_readSoon) ? m_readSoon : -1;
  for (int ch = 0; ch < m_channels && next < 0; ++ch)
    if (toAsk(ch))
      next = ch;
  m_readingChannel = next;
  if (next < 0)
  {
    m_readTimer->stop();
    return;
  }
  // one question at a time, the output first: a command has at most one before it
  const quint32 left = toAsk(next);
  ask(next, left & kReadOutput ? kReadOutput : left & (~left + 1));
}

void OutputDevice::ask(int ch, quint32 what)
{
  if (what == 0 || m_askedFor.value(ch) == what)
    return;   // under way
  m_askedFor.clear();
  m_askedFor[ch] = what;
  m_readTimer->start();   // its own time; what the device tells again and again does not prolong it
  askFor(ch, what);
}

void OutputDevice::readAgain()
{
  if (m_readingChannel < 0)
    return;
  countUntold(underWay());
  ++m_quietTries;
  m_askedFor.clear();
  for (int ch = 0; ch < m_channels; ++ch)
    if (reading(ch) == Reading::Silent)
      Q_EMIT stateChanged(ch);   // the front lets a person decide
  askNext();
}

void OutputDevice::markRead(int ch, quint32 what)
{
  if (!m_linkUp || !valid(ch))
    return;
  const Reading before = reading(ch);
  const bool news = missing(ch) & what;
  m_read[ch] |= what;
  if (news)
    m_quietTries = 0;
  for (int bit = 0; bit < 32; ++bit)
    if (what & readBit(bit))
    {
      m_untold.remove(ch * 32 + bit);
      m_toldBefore.insert(ch * 32 + bit);
    }
  const Reading now = reading(ch);
  // slow, but it tells: only a time without any answer counts
  if (news && m_readTimer->isActive())
    m_readTimer->start();
  // read, or another mode with another setpoint
  if (ch == m_readingChannel || (toAsk(ch) && m_readingChannel < 0))
    askNext();
  if (now != before || (news && now != Reading::Waiting))
    Q_EMIT stateChanged(ch);
}

void OutputDevice::forgetRead(int ch)
{
  bool known = false;
  for (int index = 0; index < m_requests; ++index)
    if (Setting *s = settingOf(ch, index))
    {
      known = known || !std::isnan(s->value);
      s->value = kNone;
      if (s->state != SetState::Pending)
        s->requested = kNone;
      if (s->state == SetState::Confirmed)
        s->state = SetState::Idle;
    }
  if (known)
    Q_EMIT setpointChanged(ch);
}

void OutputDevice::channelsResized(int n)
{
  m_channels = n;
  m_deadlines->resize(n * m_requests);
  for (int ch = 0; ch < n; ++ch)
    Q_EMIT settingsChanged(ch);
}
