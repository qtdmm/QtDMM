// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/outputdevice.h"

class RequestDeadlines;

/// A power supply QtDMM operates: the simulated one (SimPsuNode), later
/// real ones (OWON SPM6103, SCPI-client supplies). Without UI; the front
/// panel (PsuFrontPanel) works on this and nothing else.
///
/// - **Channels:** channelCount(), each with a name, its limits and what it
///   can (ChannelInfo). The measured values stay ordinary values of the
///   source (graph, table, limit test, logic nodes as usual); the backend
///   also hands them to setMeasured() for the front panel.
/// - **Setting is asynchronous:** requestVoltage() sends, the backend
///   answers with confirmVoltage() when it read the value back, or
///   failVoltage(). Without an answer within confirmTimeout() the request
///   fails ("No answer"). Until then the channel's state says Pending and
///   the front shows the value sent; a failed one shows its error. The
///   simulation confirms at once.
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

  /// What a channel is doing.
  struct ChannelState : ChannelCommon   // output, external (the knob locked), connected, error
  {
    Mode    mode = Mode::None;
    double  setpoint = kNone;    ///< the voltage set, as read back
    double  requested = kNone;   ///< the voltage sent last
    double  currentSetpoint = kNone;
    double  currentRequested = kNone;
    SetState currentSetState = SetState::Idle;
    SetState setState = SetState::Idle;
    double  ovp = kNone, ocp = kNone;   ///< the protection thresholds, as read back
    SetState protectionSetState = SetState::Idle;
    QString fault;               ///< what the device reports tripped (OVP, OCP ...), empty: none
    double  u = kNone, i = kNone, p = kNone;   ///< measured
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
  /// The range the knob may set: the settings' limits within the device's.
  double  minVoltage(int ch) const;
  double  maxVoltage(int ch) const;
  /// The colour of channel @p ch (0-based) when none is chosen: amber,
  /// blue, magenta, green - one for each of four, readable on every LCD.
  static QColor defaultColor(int ch);
  /// @}

  /// @name Asking the device
  /// @{
  /// Sends voltage @p u (clamped to minVoltage()..maxVoltage(), rounded
  /// to the channel's resolution); false when not sent (a channel not
  /// shown or external, no SetVoltage, not connected).
  bool    requestVoltage(int ch, double u);
  /// Sets the current limit, bounded by the channel's rated maximum.
  bool    requestCurrent(int ch, double i);
  /// Over-voltage / over-current protection: the thresholds.
  enum class Limit { Ovp, Ocp };
  /// Sets threshold @p which (Limit), bounded by the channel's
  /// rating; false when not sent (as requestVoltage()).
  bool    requestProtection(int ch, Limit which, double value);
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
  /// Send the voltage / the output to the device; answer with confirm...()
  /// or fail...() (at once or later).
  virtual void sendVoltage(int ch, double u) = 0;
  virtual void sendCurrent(int ch, double i) { Q_UNUSED(ch); Q_UNUSED(i); }
  virtual void sendProtection(int ch, Limit which, double value) { Q_UNUSED(ch); Q_UNUSED(which); Q_UNUSED(value); }
  // sendOutput(), sendOff(), confirmOutput(), setExternal(), setConnected(): OutputDevice
  void    confirmVoltage(int ch, double u);
  void    failVoltage(int ch, const QString &error);
  void    confirmCurrent(int ch, double i);
  void    failCurrent(int ch, const QString &error);
  void    confirmProtection(int ch, Limit which, double value);
  void    failProtection(int ch, const QString &error);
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
  void    confirmTimeoutChanged(int ms) override;

private:
  void    expired(int ch);
  void    currentExpired(int ch);
  void    protectionExpired(int ch);

  QList<ChannelState> m_states;
  QList<ChannelSettings> m_settings;
  RequestDeadlines *m_currentDeadlines;   ///< the same for the current limit
  RequestDeadlines *m_protectionDeadlines;   ///< and for OVP/OCP
  bool    m_armed = false;                ///< armed()
};

Q_DECLARE_OPERATORS_FOR_FLAGS(PowerSupply::Capabilities)
