// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

#include <limits>
#include <optional>

class OffKeeper;
class QTimer;
class RequestDeadlines;

/// What a device with switchable outputs has, whatever it puts out: the
/// base of PowerSupply, FunctionGenerator, ElectronicLoad and RelayCard.
///
/// - **Channels:** a subclass keeps its channel states and settings (which
///   extend ChannelCommon and SettingsCommon) and says how many it has with
///   channelsResized(); valid() and the rest go by that count.
/// - **Outputs:** requestOutput() switches one on (onRequested() first, for
///   the arming); off goes through the OffKeeper, which repeats the command
///   until confirmOutput() reports it, also for allOff(), the emergency off
///   (OutputRegistry), which works even while control is not allowed.
/// - **Requests:** a request is sendable() while the channel is shown,
///   connected and controlAllowed(); one waiting for its read-back fails
///   after confirmTimeout() (deadlines(), the subclass's expired()). A
///   subclass whose channels have several requests under way at once says
///   how many (the constructor).
/// - **Read before on:** a real device may have been switched off and on
///   behind an open port and then has other setpoints than the ones read
///   before. With each loss of its link (setConnected(connected, linkUp))
///   its output and what it puts out count as not read; once it is back
///   they are asked first (askFor()), and requestOutput() takes an "on" only
///   when readFirst() has come: readDone().
/// - **Settings:** the channel settings as JSON (settingsJson()), the part
///   every device has written by SettingsCommon.
///
/// Hooks for what differs: outputsDisarmed() (allOff, disconnected),
/// outputConfirmed(), blocksExternal().
class OutputDevice : public QObject
{
  Q_OBJECT
public:
  static constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
  static constexpr int kDefaultConfirmTimeout = 2000;   ///< ms

  /// Where a request stands.
  enum class SetState
  {
    Idle,       ///< nothing asked yet
    Pending,    ///< sent, not read back yet
    Confirmed,  ///< read back
    Failed      ///< refused or no answer: error says why
  };
  /// One value of a supply or load that can be set, and where its last request stands.
  struct Setting
  {
    double  value = kNone;       ///< as read back
    double  requested = kNone;   ///< sent last
    SetState state = SetState::Idle;
    QString error;               ///< why the last request failed
  };
  /// What every channel's state has.
  struct ChannelCommon
  {
    bool    output = false;      ///< confirmed by the device
    bool    external = false;    ///< set from outside (a logic node): the knobs are locked
    bool    connected = true;
  };
  /// What every channel's settings have.
  struct SettingsCommon
  {
    bool    shown = true;
    QColor  color;               ///< invalid: the device's default colour
    /// "shown" and "color" into @p o.
    void    putJson(QJsonObject &o) const;
    /// The same read back from @p o.
    void    readJson(const QJsonObject &o);
  };

  /// @p requestsPerChannel: how many requests of a channel wait on their own
  explicit OutputDevice(QObject *parent = nullptr, int requestsPerChannel = 1);
  ~OutputDevice() override;

  virtual int channelCount() const = 0;
  /// The settings of all channels, for the workspace.
  QJsonObject settingsJson() const;
  /// Every channel's settings from @p o; a channel not in it gets the defaults.
  void    setSettingsJson(const QJsonObject &o);
  /// The channels the user did not hide.
  QList<int> shownChannels() const;
  /// The channel's colour: the user's, or the device's default.
  QColor  color(int ch) const;

  /// Switches the output of @p ch; false when it may not be sent. An off
  /// goes wherever offReaches(): also while set from outside, not
  /// connected (sent when back) or control not allowed. An on not before
  /// the setpoints are read (Reading); of a device that does not tell them
  /// only for @p person, who sees on the front that they are not known.
  bool    requestOutput(int ch, bool on, bool person = false);
  /// How far reading what @p ch puts out has come since the link is up.
  enum class Reading
  {
    Done,      ///< known, or nothing to read (the simulated devices)
    Waiting,   ///< not connected, or asked and not all answered yet
    Silent     ///< asked kReadTries times, or kQuietTries without any answer: the device does not tell
  };
  Reading reading(int ch) const;
  /// Whether the device answers and a shown channel is still Waiting.
  bool    isReading() const;
  /// Channels are read one after the other: @p ch next (a slow device with
  /// four of them takes its time).
  void    readSoon(int ch);
  static constexpr int kReadAgainMs = 2500;   ///< without any of the answers: asked again
  static constexpr int kReadTries = 3;        ///< of one question
  static constexpr int kQuietTries = 4;       ///< of all of them without one answer; the rest is still asked
  static constexpr int kAwayMs = 5000;        ///< a link lost for longer: what it did not tell is asked anew
  /// Whether the output of @p ch is on, as confirmed.
  bool    outputOn(int ch) const { return valid(ch) && common(ch).output; }
  /// Whether channel @p ch can be reached.
  bool    isConnected(int ch) const { return valid(ch) && common(ch).connected; }
  /// Whether an off reaches @p ch: shown, or hidden but read as on.
  bool    offReaches(int ch) const;
  /// Every output an off reaches (offReaches()) off, also while control is
  /// not allowed; but for those that stay (dropsWithAllOff()), unless
  /// @p everyOne.
  void    allOff(bool everyOne = false);
  /// The output of @p ch off, repeated until confirmed.
  void    switchOff(int ch);
  /// switchOff() by the alarm @p by, which holds: remote control may not
  /// switch @p ch on again (heldOffBy()) until requestOutput() did, for a
  /// person or another alarm, or it was switched on at the device itself.
  /// Also when it was off already.
  void    holdOff(int ch, const QString &by);
  /// The alarm that holds @p ch off, empty for none.
  QString heldOffBy(int ch) const { return m_heldOff.value(ch); }
  /// requestOutput() on for the alarm @p by, remembered: nobody watches over
  /// it once QtDMM is gone, so quitting switches it off (onByAlarm()). Not
  /// remembered when it was on already.
  bool    switchOnBy(int ch, const QString &by);
  /// The channels an alarm switched on, and nobody else since.
  QList<int> onByAlarm() const { return m_onBy.keys(); }
  /// Whether an off waits for its confirmation.
  bool    offPending() const;
  QList<int> offPendingChannels() const;
  /// How long a request waits for its read-back (ms).
  int     confirmTimeout() const;
  void    setConfirmTimeout(int ms);
  /// Whether QtDMM may set this device (the SCPI server's permission).
  virtual bool controlAllowed() const { return true; }

  /// @name ARM (power supplies, electronic loads)
  /// @{
  /// Whether an output goes on only after the user confirmed it (the front
  /// asks); real supplies and loads, not the simulations.
  virtual bool confirmOutputOn() const { return false; }
  /// Whether an off is confirmed by the device; false: it only was sent
  /// (a relay card that does not say how its relays are).
  virtual bool confirmsOff() const { return true; }
  /// ARM: while on, an output goes on without the question of
  /// confirmOutputOn(). Kept only in memory: off again when the device
  /// is disconnected, after allOff() (the emergency off) and for a new
  /// connection (a new device, as when the bench changes).
  bool    armed() const { return m_armed; }
  void    setArmed(bool armed);
  /// @}

  /// @name Set from outside (a setpoint node)
  /// @{
  /// @p owner takes @p ch: EXT, the knobs and SCPI locked, only @p owner's
  /// requests pass (requestValue(..., owner)). False when another owner
  /// has it, or the channel is not there.
  bool    claimExternal(int ch, const void *owner, const QString &name = QString());
  /// @p owner lets @p ch go again; nothing when it is not the owner.
  void    releaseExternal(int ch, const void *owner);
  /// Who has @p ch, null for nobody.
  const void *externalOwner(int ch) const { return m_owners.value(ch, nullptr); }
  /// The owner's name as it claimed ("Ramp"), for the locked knob's tooltip.
  QString externalName(int ch) const { return m_ownerNames.value(ch); }
  /// @}

Q_SIGNALS:
  void    stateChanged(int ch);
  void    settingsChanged(int ch);
  void    offPendingChanged();
  /// An output is about to be switched on (arming, scripts).
  void    onRequested(int ch);
  /// What the device puts out changed (a set value, the generator's output).
  void    setpointChanged(int ch);
  /// allOff() ran or the connection was lost: whoever sets it from outside
  /// stops until a person switches it on again.
  void    disarmed();
  /// Something was asked of @p ch (a value, a mode, a relay).
  void    settingRequested(int ch);
  /// A request of @p ch failed, once for each reason: refused or no answer.
  void    requestFailed(int ch, const QString &error);
  /// ARM was switched (setArmed(), or off by itself).
  void    armedChanged(bool armed);

protected:
  virtual void sendOutput(int ch, bool on) = 0;
  /// The off command; @p dropOthers: allOff() runs, commands waiting may go.
  virtual void sendOff(int ch, bool dropOthers) { Q_UNUSED(dropOthers); sendOutput(ch, false); }

  /// The device reported the output of @p ch.
  void    confirmOutput(int ch, bool on);
  /// The same, but an off asked for stays offPending().
  void    showOutput(int ch, bool on);
  void    setExternal(int ch, bool external);
  void    setConnected(bool connected);
  /// The same for a real device (DeviceLink): @p linkUp is the link itself,
  /// down also while a supply settles and still counts as connected.
  void    setConnected(bool connected, bool linkUp);
  /// @name Read before on
  /// Bits: kReadOutput and, for the request with index n, 1 << n.
  /// @{
  static constexpr quint32 kReadOutput = 1u << 31;
  static constexpr quint32 readBit(int index) { return 1u << index; }
  /// What must be read of @p ch before it goes on; may grow with what came
  /// (a load's setpoint by its mode). Only what the device tells at all.
  virtual quint32 readFirst(int ch) const { Q_UNUSED(ch); return 0; }
  /// Asks the device for @p what (one bit) of @p ch, before its measurements.
  virtual void askFor(int ch, quint32 what) { Q_UNUSED(ch); Q_UNUSED(what); }
  /// @p what of @p ch came; counts only while the link is up. An answer that
  /// ends a silence may be one from before it and does not.
  void    markRead(int ch, quint32 what);
  /// What was read of @p ch may not hold any more: none of it is known.
  virtual void forgetRead(int ch);
  /// @}
  /// The subclass has @p n channels now (its lists resized): the deadlines
  /// follow, settingsChanged() for each.
  void    channelsResized(int n);
  bool    valid(int ch) const { return ch >= 0 && ch < m_channels; }
  /// Whether a request may go; @p owner: the one asking (a channel set from
  /// outside passes its owner's only, if blocksExternal()).
  bool    sendable(int ch, const void *owner = nullptr) const;
  /// The deadlines of the requests, requestsPerChannel for each channel in
  /// turn (channel * requestsPerChannel + request); a subclass without
  /// settingOf() connects their expiry.
  RequestDeadlines *deadlines() const { return m_deadlines; }

  /// @name Values set and read back (PowerSupply, ElectronicLoad)
  /// @{
  /// The Setting of request @p index (0 .. requestsPerChannel - 1) of
  /// channel @p ch, null when the device keeps none (FunctionGenerator).
  /// With it the device does the rest: no answer in time fails it ("No
  /// answer"), a lost connection forgets what failed.
  virtual Setting *settingOf(int ch, int index) { Q_UNUSED(ch); Q_UNUSED(index); return nullptr; }
  /// @p requested sent for request @p index of @p ch: pending, its deadline runs.
  void    startSetting(int ch, int index, double requested);
  /// @p value read back for request @p index of @p ch: confirmed. Nothing
  /// when it is the old value read back after a refusal (the reason
  /// stays); else whether the value changed.
  std::optional<bool> confirmSetting(int ch, int index, double value);
  /// Request @p index of @p ch refused or not answered: failed with @p error.
  void    failSetting(int ch, int index, const QString &error);
  /// @}

  virtual ChannelCommon &common(int ch) = 0;
  virtual const ChannelCommon &common(int ch) const = 0;
  virtual const SettingsCommon &commonSettings(int ch) const = 0;
  virtual QJsonObject channelSettingsJson(int ch) const = 0;
  /// The settings of @p ch from @p o (empty: the defaults).
  virtual void setChannelSettingsJson(int ch, const QJsonObject &o) = 0;
  virtual QColor defaultColorOf(int ch) const = 0;

  /// Whether the emergency off switches @p ch off (a relay may be exempted).
  virtual bool dropsWithAllOff(int ch) const { Q_UNUSED(ch); return true; }
  /// allOff() or the connection lost, after ARM went off.
  virtual void outputsDisarmed() {}
  /// The connection was lost, before stateChanged().
  virtual void connectionLost() {}
  /// The output of @p ch changed, after stateChanged().
  virtual void outputConfirmed(int ch) { Q_UNUSED(ch); }
  /// Whether a channel set from outside takes no requests at all.
  virtual bool blocksExternal() const { return false; }

  /// NaN as no entry: JSON has no NaN.
  static void   putNumber(QJsonObject &o, const char *key, double v);
  static double number(const QJsonObject &o, const char *key, double fallback);
  /// Equal, NaN equal to NaN.
  static bool   same(double a, double b);

private:
  quint32 missing(int ch) const;
  quint32 untold(int ch) const;
  quint32 toAsk(int ch) const;
  quint32 underWay() const;
  void    countUntold(quint32 what);
  void    askNext();
  void    ask(int ch, quint32 what);
  void    linkLost();
  void    linkBack();
  void    readAgain();

  OffKeeper *m_off;
  QTimer *m_readTimer;
  QHash<int, quint32> m_read;         ///< markRead() since the link is up
  QHash<int, quint32> m_askedFor;     ///< ask()'s question under way, one at a time
  /// Channel * 32 + bit: times asked for nothing. Kept over a link lost, which
  /// questions without an answer may bring about themselves. An answer ends
  /// it, a link lost for longer than kAwayMs, and for what it told before
  /// (m_toldBefore) one lost with nothing asked.
  QHash<int, int> m_untold;
  QSet<int> m_toldBefore;             ///< the same keys: read at least once, on any link
  int     m_quietTries = 0;           ///< times asked since the last answer to any of them
  QElapsedTimer m_away;               ///< since the link was lost
  int     m_readingChannel = -1;      ///< its questions are out
  int     m_readSoon = -1;
  bool    m_readsFirst = false;       ///< a real device
  bool    m_linkUp = false;
  QHash<int, const void *> m_owners;   ///< claimExternal()
  QHash<int, QString> m_ownerNames;
  QHash<int, QString> m_heldOff;      ///< holdOff(): the alarm's title
  QHash<int, QString> m_onBy;         ///< switchOnBy(): the alarm's title
  RequestDeadlines *m_deadlines;
  bool    m_dropOthers = false;   ///< allOff() runs: for sendOff()
  bool    m_armed = false;        ///< armed()
  int     m_channels = 0;
  const int m_requests;           ///< per channel
};
