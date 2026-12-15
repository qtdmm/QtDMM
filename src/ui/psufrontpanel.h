// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointer>

#include "core/powersupply.h"
#include "ui/outputfront.h"

class PsuLcdWidget;
class QGridLayout;
class QDoubleSpinBox;
class QToolButton;
class RotaryKnob;

/// A power supply's front (PowerSupply): its LCD (PsuLcdWidget) with a
/// block per channel shown, below it per channel a knob for the voltage and
/// the OUT key with its LED, both behind the channel's coloured name. One
/// or two channels sit in a row under their blocks, three or four as 2×2,
/// as on the LCD; with more than one, ALL OUT below them at the right. Gear,
/// handle, name tag, OUT, ALL OUT and the sending come from OutputFront.
///
/// Turning shows the setpoint on the LCD at once; the first turn goes at
/// once, then the turns are collected and only the last value goes, once
/// kSendInterval ms passed and the device answered the one before (a supply
/// does not answer while it settles); until the device read it
/// back the knob shows what was sent, a request the device did not take
/// (voltage, current, OVP, OCP) lights ERR on the block and says why in the
/// LCD's tooltip. The knobs follow the setpoints read back when nobody turns
/// them. A channel whose setpoint comes from a logic node (EXT) has its
/// knobs locked. A channel not shown
/// in the settings is not on the front at all.
class PsuFrontPanel : public OutputFront
{
  Q_OBJECT
public:
  static constexpr int kSendInterval = 300;   ///< ms

  explicit PsuFrontPanel(PowerSupply *supply, QWidget *parent = nullptr);

  PsuLcdWidget *display() const { return m_display; }
  PowerSupply  *supply() const { return m_supply; }
  /// The knob, the OUT key of device channel @p ch; nullptr when not shown.
  RotaryKnob   *knob(int ch) const;
  /// The current limit's knob; nullptr when the channel has none.
  RotaryKnob   *currentKnob(int ch) const;
  QToolButton  *outputKey(int ch) const;
  QToolButton  *emergencyStopKey() const { return m_emergencyStop; }
  /// ARM (PowerSupply::armed()); nullptr when the supply does not ask.
  QToolButton  *armKey() const { return m_arm; }
  /// Shows the OVP/OCP thresholds; nullptr when the supply has none.
  QToolButton  *protectionKey() const { return m_protection; }
  QDoubleSpinBox *ovpBox(int ch) const;
  QDoubleSpinBox *ocpBox(int ch) const;

protected:
  void          rebuild() override;
  void          showState(int ch) override;
  bool          sendPending() override;
  void          releaseKnobs() override;

private:
  /// The knob turned: on the LCD now, to the device soon.
  void          turned(int ch, double value);
  void          turnedCurrent(int ch, double value);

  struct Strip
  {
    int          ch = -1;   ///< the device's channel
    QWidget     *box = nullptr;
    RotaryKnob  *knob = nullptr;
    RotaryKnob  *current = nullptr;
    QWidget     *protection = nullptr;   ///< OVP and OCP, shown with m_protection
    QDoubleSpinBox *ovp = nullptr;
    QDoubleSpinBox *ocp = nullptr;
    QToolButton *out = nullptr;
    bool         turning = false;   ///< turned since the last answer: the knob is the user's
    double       pending = 0;       ///< to send
    bool         hasPending = false;
    double       pendingCurrent = 0;   ///< the current limit to send
    bool         hasPendingCurrent = false;
    bool         turningCurrent = false;
    bool         startShown = false;   ///< the device's setpoint was shown once after connecting
  };

  const Strip  *strip(int ch) const;
  /// @p knob at what the device has, unless the user turns it (@p turning).
  void          follow(RotaryKnob *knob, const PowerSupply::Setting &setting, bool hasPending, bool &turning) const;
  /// What went wrong on channel @p ch, a line each: what tripped, what was not set.
  QStringList   problems(int ch) const;
  /// problems() of every channel shown: the LCD has one tooltip for all.
  void          showProblems();

  QPointer<PowerSupply> m_supply;
  PsuLcdWidget *m_display;
  QGridLayout  *m_grid;
  QToolButton  *m_emergencyStop = nullptr;
  QToolButton  *m_arm = nullptr;
  /// Asks before channel @p ch's output goes on (confirmOutputOn(), not ARMed).
  /// Switches channel @p ch on, asked first where the supply wants it. The
  /// question does not block: the panel may go while it is open.
  void          turnOn(int ch);
  QToolButton  *m_protection = nullptr;   ///< shows the OVP/OCP fields
  QWidget      *m_bottom = nullptr;   ///< the row below the channels: the SCPI terminal, m_protection, ARM, what switches off
  /// ARM's look and the OUT keys' frame for @p armed.
  void          showArmed(bool armed);
  QList<Strip>  m_strips;
};
