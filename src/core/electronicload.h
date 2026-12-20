// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "core/outputdevice.h"

/// An electronic load QtDMM operates: a DC sink that draws a constant
/// current (CC), holds a voltage (CV), is a resistance (CR) or takes a
/// power (CP). The simulated one (SimLoadNode) and SCPI loads
/// (ScpiElectronicLoad). Without UI; its front panel works on this and nothing else.
///
/// - **Channels:** channelCount(), most loads have one; each with its
///   ratings and the modes it has (ChannelInfo).
/// - **Mode and setpoints:** each mode has a setpoint of its own (Value);
///   the mode itself is a Value too (Mode as a number). Setting is
///   asynchronous as PowerSupply's: requestValue() sends, the backend
///   answers with confirmValue() when it read the value back, or
///   failValue(); without an answer within confirmTimeout() it fails.
/// - **Input:** on or off per channel - OutputDevice's output, with its ARM
///   and question before on (confirmOutputOn()), allOff() (the emergency
///   off) and off when the connection is lost.
/// - **Measured:** U, I and P of the input (setMeasured()); R is U / I.
class ElectronicLoad : public OutputDevice
{
  Q_OBJECT
public:
  static constexpr int kMaxChannels = 4;
  /// How it loads its source.
  enum class Mode { CC, CV, CR, CP };
  static constexpr int kModes = 4;
  static constexpr std::array<Mode, kModes> kAllModes { Mode::CC, Mode::CV, Mode::CR, Mode::CP };
  /// What requestValue() sets: the setpoint of each mode, and the mode.
  enum class Value { Current, Voltage, Resistance, Power, Mode };
  static constexpr int kValues = 5;
  static constexpr std::array<Value, kValues> kAllValues { Value::Current, Value::Voltage, Value::Resistance,
                                                          Value::Power, Value::Mode };
  /// A channel as the device has it.
  struct ChannelInfo
  {
    QString name;                 ///< "CH1"
    double  iMax = 30;            ///< A
    double  uMax = 150;           ///< V
    double  pMax = 300;           ///< W
    double  rMin = 0.05, rMax = 7500;   ///< Ω
    int     iDecimals = 3;        ///< the resolution it sets and shows
    int     uDecimals = 3;
    int     rDecimals = 2;
    int     pDecimals = 2;
    /// The modes it has (bit 1 << int(Mode)); all four by default.
    int     modes = 0xf;
    bool    has(Mode m) const { return (modes & (1 << int(m))) != 0; }
  };
  /// What a channel is doing; output is the input switched on.
  struct ChannelState : ChannelCommon
  {
    std::array<Setting, kValues> settings;   ///< per Value, see at()
    QString fault;               ///< what the device reports tripped (OCP, OPP, OVP, OTP), empty: none
    QString otherMode;           ///< a mode set on the device that QtDMM does not set (LIST, BATT, LED), empty: none
    double  u = kNone, i = kNone, p = kNone;   ///< measured
    Setting &at(Value v) { return settings[size_t(v)]; }
    const Setting &at(Value v) const { return settings[size_t(v)]; }
    /// The mode as read back, CC while none is known.
    Mode    mode() const;
    /// Whether the mode was read back and is one of these.
    bool    modeKnown() const;
    /// The resistance seen, U / I; none without current.
    double  r() const;
  };
  /// The user's choices for a channel.
  struct ChannelSettings : SettingsCommon   // shown, color
  {
    bool    operator==(const ChannelSettings &o) const { return shown == o.shown && color == o.color; }
    QJsonObject toJson() const;
    static ChannelSettings fromJson(const QJsonObject &o);
  };

  explicit ElectronicLoad(QObject *parent = nullptr);
  ~ElectronicLoad() override;

  virtual ChannelInfo channel(int ch) const = 0;
  ChannelState state(int ch) const;
  ChannelSettings settings(int ch) const;
  void    setSettings(int ch, const ChannelSettings &settings);

  /// The setpoint of @p mode: the Value it sets.
  static Value valueOf(Mode mode);
  /// The unit of @p v ("A", "V", "Ω", "W"), empty for the mode.
  static QString unitOf(Value v);
  /// "CC", "CV", "CR", "CP".
  static QString name(Mode mode);
  /// The range of @p v on channel @p ch, the device's ratings.
  double  minimum(int ch, Value v) const;
  double  maximum(int ch, Value v) const;
  /// @p value of @p v as channel @p ch would set it (clamped, rounded).
  double  limited(int ch, Value v, double value) const;
  /// Whether channel @p ch sets @p v (the setpoint of a mode it has).
  bool    canSet(int ch, Value v) const;
  /// The colour of channel @p ch when none is chosen.
  static QColor defaultColor(int ch);

  /// Sends @p value clamped and rounded; false when not sent (a channel
  /// not shown or external, not connected, not canSet(), no finite
  /// number). @p owner: the one that claimExternal()ed the channel.
  bool    requestValue(int ch, Value v, double value, const void *owner = nullptr);
  /// The mode, as requestValue(ch, Value::Mode, ...).
  bool    requestMode(int ch, Mode mode, const void *owner = nullptr);

  // stateChanged(), settingsChanged(), armedChanged(), setpointChanged()
  // (the setpoint of the mode read back, or the mode, changed) are
  // OutputDevice's.

protected:
  /// @name The backend
  /// @{
  /// Send to the device, only what the channel canSet(); answer with
  /// confirmValue() or failValue() (at once or later).
  virtual void sendValue(int ch, Value v, double value) = 0;
  void    confirmValue(int ch, Value v, double value);
  void    failValue(int ch, Value v, const QString &error);
  /// The measured values of channel @p ch (kNone: none).
  void    setMeasured(int ch, double u, double i, double p = kNone);
  /// What the device reports tripped, empty: none.
  void    setFault(int ch, const QString &fault);
  /// A mode chosen on the device that QtDMM does not set, as the device
  /// names it (LIST, BATT); empty: none. No mode is known meanwhile.
  void    setOtherMode(int ch, const QString &mode);
  /// The channels changed: the states and settings follow.
  void    channelsChanged();
  /// @}

  ChannelCommon &common(int ch) override { return m_states[ch]; }
  const ChannelCommon &common(int ch) const override { return m_states[ch]; }
  const SettingsCommon &commonSettings(int ch) const override { return m_settings[ch]; }
  QJsonObject channelSettingsJson(int ch) const override { return m_settings[ch].toJson(); }
  void    setChannelSettingsJson(int ch, const QJsonObject &o) override;
  QColor  defaultColorOf(int ch) const override { return defaultColor(ch); }
  Setting *settingOf(int ch, int index) override { return &m_states[ch].settings[size_t(index)]; }

private:

  QList<ChannelState> m_states;
  QList<ChannelSettings> m_settings;
};
