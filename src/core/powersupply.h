// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "core/outputdevice.h"

/// A power supply QtDMM operates: the simulated one (SimPsuNode), later
/// real ones (OWON SPM6103, SCPI-client supplies). Without UI; the front
/// panel (PsuFrontPanel) works on this and nothing else.
///
/// - **Channels:** channelCount(), each with a name, its limits and what it
///   can (ChannelInfo). The measured values stay ordinary values of the
///   source (graph, table, limit test, logic nodes as usual); the backend
///   also hands them to setMeasured() for the front panel.
/// - **Setting is asynchronous:** requestValue() sends a voltage, a current
///   limit or a protection threshold (Value), the backend answers with
///   confirmValue() when it read the value back, or failValue(). Without an
///   answer within confirmTimeout() the request fails ("No answer"). Until
///   then the value's Setting says Pending and the front shows the value
///   sent; a failed one has its error. Each value stands for itself: one
///   confirmed leaves the others waiting or failed. The simulation confirms
///   at once.
/// - **Output:** on or off per channel (requestOutput(), confirmOutput()),
///   allOff() for every channel shown.
/// - **Settings per channel** (ChannelSettings, stored by the backend with
///   its entry): shown or not, colour, voltage limits within the device's,
///   steps of the knob. A channel not shown is not on the front, not
///   recorded, and QtDMM never touches its output (allOff() and the
///   requests leave it alone).
/// - **Prepared, not used yet:** a setpoint from a logic node (EXT, the
///   knob locked), the confirmation before an output goes on and the
///   project's control release for real devices, the output off when
///   QtDMM disconnects.
class PowerSupply : public OutputDevice
{
  Q_OBJECT
public:
  static constexpr int kMaxChannels = 4;

  /// What a channel can do.
  enum Capability
  {
    SetVoltage = 0x01,
    MeasureCurrent = 0x02,   ///< I and so P on the front
    SetCurrent = 0x04,       ///< sets the current limit
    Regulation = 0x08,       ///< later: reports CV/CC
    Protection = 0x10,       ///< sets the OVP and OCP thresholds
  };
  Q_DECLARE_FLAGS(Capabilities, Capability)

  /// What requestValue() sets: the voltage, the current limit, the
  /// thresholds of the over-voltage and over-current protection.
  enum class Value { Voltage, Current, Ovp, Ocp };
  static constexpr int kValues = 4;
  static constexpr std::array<Value, kValues> kAllValues { Value::Voltage, Value::Current, Value::Ovp, Value::Ocp };

  /// A channel as the device has it.
  struct ChannelInfo
  {
    QString name;                 ///< "CH1"
    double  uMin = 0, uMax = 30;  ///< what the device can set (V)
    double  iMax = 5;             ///< for the display's digits (A)
    int     uDecimals = 2;        ///< the resolution it sets and shows
    int     iDecimals = 3;
    Capabilities caps = SetVoltage;
  };

  enum class Mode { None, CV, CC };

  /// One value that can be set, and where its last request stands.
  struct Setting
  {
    double  value = kNone;       ///< as read back
    double  requested = kNone;   ///< sent last
    SetState state = SetState::Idle;
    QString error;               ///< why the last request failed
  };

  /// What a channel is doing.
  struct ChannelState : ChannelCommon   // output, external (the knob locked), connected
  {
    Mode    mode = Mode::None;
    std::array<Setting, kValues> settings;   ///< per Value, see at()
    QString fault;               ///< what the device reports tripped (OVP, OCP ...), empty: none
    double  u = kNone, i = kNone, p = kNone;   ///< measured
    Setting &at(Value v) { return settings[size_t(v)]; }
    const Setting &at(Value v) const { return settings[size_t(v)]; }
  };

  /// The user's choices for a channel.
  struct ChannelSettings : SettingsCommon   // shown, color (invalid: defaultColor())
  {
    double  uMin = kNone;          ///< NaN: the device's
    double  uMax = kNone;
    double  stepCoarse = 0.1;      ///< V per wheel step or drag step
    double  stepFine = 0.01;       ///< with Shift
    bool    operator==(const ChannelSettings &o) const;
    QJsonObject toJson() const;
    static ChannelSettings fromJson(const QJsonObject &o);
  };

  explicit PowerSupply(QObject *parent = nullptr);
  ~PowerSupply() override;

  virtual ChannelInfo channel(int ch) const = 0;
  ChannelState state(int ch) const;

  /// @name The user's choices
  /// @{
  ChannelSettings settings(int ch) const;
  void    setSettings(int ch, const ChannelSettings &settings);
  /// The range of @p v on channel @p ch: the voltage's is the settings'
  /// limits within the device's; a protection threshold goes a tenth above
  /// the rating, just over the highest setting.
  double  minimum(int ch, Value v) const;
  double  maximum(int ch, Value v) const;
  /// @p value of @p v as channel @p ch would set it (clamped, rounded).
  double  limited(int ch, Value v, double value) const;
  /// Whether channel @p ch can set @p v (its Capabilities).
  bool    canSet(int ch, Value v) const;
  /// The colour of channel @p ch (0-based) when none is chosen: amber,
  /// blue, magenta, green - one for each of four, readable on every LCD.
  static QColor defaultColor(int ch);
  /// @}

  /// @name Asking the device
  /// @{
  /// Sends @p value clamped to minimum()..maximum() and rounded to the
  /// channel's resolution; false when not sent (a channel not shown or
  /// external, not connected, not canSet(), no finite number).
  /// @p owner: the one that claimExternal()ed the channel, which alone
  /// sets it then.
  bool    requestValue(int ch, Value v, double value, const void *owner = nullptr);
  /// The output (requestOutput()), allOff(), switchOff() and the timeout
  /// of a request (confirmTimeout()) are OutputDevice's; allOff() and a
  /// lost connection drop ARM too.
  /// For real devices later: an output goes on only after the user
  /// confirmed it (the front asks), and only while the project lets QtDMM
  /// control devices. The simulation needs neither.
  virtual bool confirmOutputOn() const { return false; }
  /// ARM: while on, an output goes on without the question of
  /// confirmOutputOn(). Kept only in memory: off again when the device
  /// is disconnected, after allOff() (the emergency off) and for a new
  /// connection (a new supply, as when the bench changes).
  bool    armed() const { return m_armed; }
  void    setArmed(bool armed);
  /// @}

Q_SIGNALS:
  // stateChanged(), settingsChanged(), offPendingChanged(), onRequested()
  // and setpointChanged() (the voltage read back changed) are OutputDevice's.
  /// ARM was switched (setArmed(), or off by itself).
  void    armedChanged(bool armed);

protected:
  /// @name The backend
  /// @{
  /// Send to the device, only what the channel canSet(); answer with
  /// confirmValue() or failValue() (at once or later).
  virtual void sendValue(int ch, Value v, double value) = 0;
  // sendOutput(), sendOff(), confirmOutput(), setExternal(), setConnected(): OutputDevice
  void    confirmValue(int ch, Value v, double value);
  void    failValue(int ch, Value v, const QString &error);
  /// The measured values of channel @p ch (kNone: none).
  void    setMeasured(int ch, double u, double i = kNone, double p = kNone);
  void    setMode(int ch, Mode mode);
  /// What the device reports tripped (ChannelState::fault), empty: none.
  void    setFault(int ch, const QString &fault);
  /// The channels changed (count, names): the states and settings follow.
  /// A backend calls it once its channels are known (its constructor).
  void    channelsChanged();
  /// @}

  ChannelCommon &common(int ch) override { return m_states[ch]; }
  const ChannelCommon &common(int ch) const override { return m_states[ch]; }
  const SettingsCommon &commonSettings(int ch) const override { return m_settings[ch]; }
  QJsonObject channelSettingsJson(int ch) const override { return m_settings[ch].toJson(); }
  void    setChannelSettingsJson(int ch, const QJsonObject &o) override;
  QColor  defaultColorOf(int ch) const override { return defaultColor(ch); }
  void    outputsDisarmed() override { setArmed(false); }
  /// What failed before says nothing of the next connection.
  void    connectionLost() override;

private:
  /// The place of @p v's request among the deadlines, and its expiry.
  static int slot(int ch, Value v) { return ch * kValues + int(v); }
  void    expired(int slot);

  QList<ChannelState> m_states;
  QList<ChannelSettings> m_settings;
  bool    m_armed = false;                ///< armed()
};

Q_DECLARE_OPERATORS_FOR_FLAGS(PowerSupply::Capabilities)
