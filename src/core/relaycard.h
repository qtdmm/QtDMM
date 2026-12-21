// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/outputdevice.h"

/// A card with relays QtDMM switches. The simulated one (SimRelayNode),
/// later real ones. Without UI; its front panel works on this and nothing
/// else.
///
/// - **Relays:** channelCount(), each on (the coil drawn) or off; an
///   OutputDevice's outputs, so the emergency off, alarms and OUTPut over
///   SCPI reach them. The name is the user's ("Pump"), else the card's ("R1").
/// - **State:** a request is sent and counts when the card gives it back
///   (confirmRelay()); without an answer within confirmTimeout() it failed.
///   Before the first read-back, and without a connection, it is not known.
/// - **All off:** every relay shown goes off, but for those the user
///   exempted (ChannelSettings::stays): off is not the safe state of a fan.
///   The emergency off (OutputRegistry, E-Stop) drops them all the same.
/// - **Before on:** a question or ARM, which the user can turn off for a
///   card (setConfirm()) and for single relays (ChannelSettings::ask).
class RelayCard : public OutputDevice
{
  Q_OBJECT
public:
  static constexpr int kMaxChannels = 32;
  /// What a relay is doing; output is the coil drawn.
  struct ChannelState : ChannelCommon
  {
    Setting relay;               ///< 0 or 1 as read back, and the last request
    bool    known() const { return relay.value == 0 || relay.value == 1; }
  };
  /// The user's choices for a relay.
  struct ChannelSettings : SettingsCommon   // shown, color
  {
    QString name;                ///< empty: the card's
    bool    stays = false;       ///< left as it is by All off
    bool    ask = true;          ///< asked before on while the card asks (confirm())
    bool    operator==(const ChannelSettings &o) const
    { return shown == o.shown && color == o.color && name == o.name && stays == o.stays && ask == o.ask; }
    QJsonObject toJson() const;
    static ChannelSettings fromJson(const QJsonObject &o);
  };

  explicit RelayCard(QObject *parent = nullptr);
  ~RelayCard() override;

  ChannelState state(int ch) const;
  ChannelSettings settings(int ch) const;
  void    setSettings(int ch, const ChannelSettings &settings);
  /// The relay's name: the user's, else the card's.
  QString name(int ch) const;
  /// The card's own name of a relay, "R1".
  virtual QString ownName(int ch) const;

  /// Whether a relay goes on only after a question or with ARM.
  bool    confirm() const { return m_confirm; }
  void    setConfirm(bool confirm);
  bool    confirmOutputOn() const override { return m_confirm; }
  /// Whether relay @p ch is asked before on (unless ARMed): the card asks
  /// and the relay is not exempted.
  bool    asksBeforeOn(int ch) const { return m_confirm && settings(ch).ask; }

  /// Whether the card says how its relays are; false: shown is what was
  /// sent, whether they switched nobody knows (ICStation).
  virtual bool readsBack() const { return true; }
  bool    confirmsOff() const override { return readsBack(); }
  /// Whether the card must be told to listen before a relay goes on, and
  /// only the user knows whether it was powered on since it did (start()).
  virtual bool needsStart() const { return false; }
  /// The user's answer: @p poweredOn, or it runs since before.
  virtual void start(bool poweredOn) { Q_UNUSED(poweredOn); }

  static QColor defaultColor(int ch);

protected:
  /// @name The backend
  /// @{
  /// Switch relay @p ch; answer with confirmRelay() or failRelay().
  virtual void sendRelay(int ch, bool on) = 0;
  /// Relay @p ch off, before anything else; @p dropOthers: All off runs,
  /// requests waiting may go.
  virtual void sendRelayOff(int ch, bool dropOthers) { Q_UNUSED(dropOthers); sendRelay(ch, false); }
  void    confirmRelay(int ch, bool on);
  /// While @p hold, a relay confirmed off is shown so, but its off goes on
  /// being repeated and awaited: another relay of the card, one not shown
  /// here, is still on.
  void    holdOffs(bool hold) { m_offHeld = hold; }
  void    failRelay(int ch, const QString &error);
  /// The number of relays changed: the states and settings follow.
  void    channelsChanged();
  /// @}

  void    sendOutput(int ch, bool on) final;
  void    sendOff(int ch, bool dropOthers) final;
  bool    dropsWithAllOff(int ch) const override;
  void    connectionLost() override;
  ChannelCommon &common(int ch) override { return m_states[ch]; }
  const ChannelCommon &common(int ch) const override { return m_states[ch]; }
  const SettingsCommon &commonSettings(int ch) const override { return m_settings[ch]; }
  QJsonObject channelSettingsJson(int ch) const override { return m_settings[ch].toJson(); }
  void    setChannelSettingsJson(int ch, const QJsonObject &o) override;
  QColor  defaultColorOf(int ch) const override { return defaultColor(ch); }
  Setting *settingOf(int ch, int index) override { Q_UNUSED(index); return &m_states[ch].relay; }

private:
  /// The request @p on under way: shown as sent, a failure of before gone.
  void    startRelay(int ch, bool on);

  QList<ChannelState> m_states;
  QList<ChannelSettings> m_settings;
  bool    m_confirm = true;
  bool    m_offHeld = false;   ///< holdOffs()
};
