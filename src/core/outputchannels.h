// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>

#include <type_traits>

#include "core/outputdevice.h"

/// The channel storage that PowerSupply, ElectronicLoad, FunctionGenerator
/// and RelayCard share (R34 K2): a state and the user's settings per
/// channel, as many as the device has (at most D::kMaxChannels).
///
/// @p D is the device class itself (CRTP). It keeps its nested
/// ChannelState and ChannelSettings and the two lists
/// `QList<ChannelState> m_states` and `QList<ChannelSettings> m_settings`,
/// and makes this class a friend; everything that works on them is here,
/// but for its one-line setSettings() (see storeSettings()).
/// The functions are instantiated only where they are used, when @p D is
/// complete, which is why state() and settings() deduce their type.
template <class D>
class OutputChannels : public OutputDevice
{
public:
  using OutputDevice::OutputDevice;

  /// What channel @p ch is doing; a default state for one that is not there.
  auto state(int ch) const { return valid(ch) ? self().m_states[ch] : typename D::ChannelState(); }
  /// The user's choices for channel @p ch; the defaults for one that is not there.
  auto settings(int ch) const { return valid(ch) ? self().m_settings[ch] : typename D::ChannelSettings(); }

protected:
  /// Sets the user's choices for channel @p ch; settingsChanged() when they
  /// changed. @p D's setSettings() passes them on: its own type there takes
  /// a braced list as well.
  template <class S>
  void storeSettings(int ch, const S &settings)
  {
    static_assert(std::is_same_v<S, typename D::ChannelSettings>, "the device's own ChannelSettings");
    if (!valid(ch) || self().m_settings[ch] == settings)
      return;
    self().m_settings[ch] = settings;
    Q_EMIT settingsChanged(ch);
  }

  /// The channels changed (count, names): the states and settings follow.
  /// A backend calls it once its channels are known (its constructor).
  void channelsChanged()
  {
    const int n = qBound(0, channelCount(), D::kMaxChannels);
    self().m_states.resize(n);
    self().m_settings.resize(n);
    channelsResized(n);
  }

  ChannelCommon &common(int ch) override { return self().m_states[ch]; }
  const ChannelCommon &common(int ch) const override { return self().m_states[ch]; }
  const SettingsCommon &commonSettings(int ch) const override { return self().m_settings[ch]; }
  QJsonObject channelSettingsJson(int ch) const override { return self().m_settings[ch].toJson(); }
  void setChannelSettingsJson(int ch, const QJsonObject &o) override
  {
    using Settings = typename D::ChannelSettings;
    storeSettings(ch, o.isEmpty() ? Settings() : Settings::fromJson(o));
  }

private:
  D &self() { return static_cast<D &>(*this); }
  const D &self() const { return static_cast<const D &>(*this); }
};
