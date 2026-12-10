// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointer>

#include "ui/outputfront.h"

class PowerSupply;
class PsuLcdWidget;
class QGridLayout;
class QLabel;
class QTimer;
class QDoubleSpinBox;
class QToolButton;
class RotaryKnob;

/// A power supply's front (PowerSupply): its LCD (PsuLcdWidget) with a
/// block per channel shown, below it per channel a knob for the voltage and
/// the OUT key with its LED, both behind the channel's coloured name. One
/// or two channels sit in a row under their blocks, three or four as 2×2,
/// as on the LCD; with more than one, ALL OUT below them at the right. The gear
/// in the LCD's name plate and the handle that folds the controls away come
/// from OutputFront.
///
/// Turning shows the setpoint on the LCD at once; the first turn goes at
/// once, then the turns are collected and only the last value goes, once
/// kSendInterval ms passed and the device answered the one before (a supply
/// does not answer while it settles); until the device read it
/// back the knob shows what was sent, a request the device did not take
/// lights ERR on the block and says why in its tooltip. The knob follows
/// the setpoint read back when nobody turns it. A channel whose setpoint
/// comes from a logic node (EXT) has its knob locked. A channel not shown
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
  QToolButton  *outputKey(int ch) const;
  /// ALL OUT; nullptr with one channel shown.
  QToolButton  *allOffKey() const { return m_allOff; }
  QToolButton  *emergencyStopKey() const { return m_emergencyStop; }
  /// ARM (PowerSupply::armed()); nullptr when the supply does not ask.
  QToolButton  *armKey() const { return m_arm; }
  /// Shows the OVP/OCP thresholds; nullptr when the supply has none.
  QToolButton  *protectionKey() const { return m_protection; }
  QDoubleSpinBox *ovpBox(int ch) const;
  QDoubleSpinBox *ocpBox(int ch) const;

private:
  /// The LCD's channels and the controls anew (channels shown, colours, limits).
  void          rebuild();
  /// Channel @p ch's state on the LCD, knob and key.
  void          showState(int ch);
  /// The knob turned: on the LCD now, to the device soon.
  void          turned(int ch, double value);
  void          sendPending();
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
    bool         startShown = false;   ///< the device's setpoint was shown once after connecting
  };

  QPointer<PowerSupply> m_supply;
  PsuLcdWidget *m_display;
  QGridLayout  *m_grid;
  QToolButton  *m_allOff = nullptr;
  QToolButton  *m_emergencyStop = nullptr;
  QToolButton  *m_arm = nullptr;
  /// Asks before channel @p ch's output goes on (confirmOutputOn(), not ARMed).
  /// Switches channel @p ch on, asked first where the supply wants it. The
  /// question does not block: the panel may go while it is open.
  void          turnOn(int ch);
  QToolButton  *m_protection = nullptr;   ///< shows the OVP/OCP fields
  QWidget      *m_bottomLeft = nullptr;   ///< ARM and m_protection
  /// ARM's look and the OUT keys' frame for @p armed.
  void          showArmed(bool armed);
  QTimer       *m_send;
  QList<Strip>  m_strips;
};
