// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QPointer>

#include "core/electronicload.h"
#include "ui/outputfront.h"

class LoadLcdWidget;
class QGridLayout;
class QToolButton;
class RotaryKnob;

/// An electronic load's front (ElectronicLoad): its LCD (LoadLcdWidget)
/// with a block per channel shown, below it per channel behind the
/// channel's coloured name the keys CC CV CR CP (the mode, the one in use
/// pressed), a knob for the setpoint of that mode in its unit and IN with
/// its LED. Below the channels the SCPI terminal, ARM where the load asks
/// before IN goes on, and E-Stop (one channel) or All IN off. Gear, handle,
/// name tag and the sending come from OutputFront, as on the supply's front.
///
/// A mode key sends the mode; the knob then sets that mode's setpoint, with
/// its range and digits. A real load drawing (input on) asks before it
/// changes its mode, unless ARMed. Turning shows the setpoint on the LCD at once and
/// sends it as the supply's front does: the first turn at once, then the
/// last value once the load answered the one before. A request the load did
/// not take lights ERR and says why in the LCD's tooltip. A channel set by a
/// logic node (EXT) has its knob and mode keys locked.
class LoadFrontPanel : public OutputFront
{
  Q_OBJECT
public:
  static constexpr int kSendInterval = 300;   ///< ms

  explicit LoadFrontPanel(ElectronicLoad *load, QWidget *parent = nullptr);

  LoadLcdWidget  *display() const { return m_display; }
  ElectronicLoad *load() const { return m_load; }
  /// The setpoint's knob, a mode's key, IN of device channel @p ch; nullptr when not shown.
  RotaryKnob     *knob(int ch) const;
  QToolButton    *modeKey(int ch, ElectronicLoad::Mode mode) const;
  QToolButton    *inputKey(int ch) const;
  QToolButton    *emergencyStopKey() const { return m_emergencyStop; }
  QToolButton    *armKey() const { return m_arm; }

protected:
  void            rebuild() override;
  void            showState(int ch) override;
  bool            sendPending() override;
  void            releaseKnobs() override;

private:
  struct Strip
  {
    int          ch = -1;
    QWidget     *box = nullptr;
    QList<QToolButton *> modes;   ///< by ElectronicLoad::Mode
    RotaryKnob  *knob = nullptr;
    QToolButton *in = nullptr;
    ElectronicLoad::Mode knobMode = ElectronicLoad::Mode::CC;   ///< what the knob is set up for
    bool         turning = false;
    double       pending = 0;
    bool         hasPending = false;
  };
  const Strip    *strip(int ch) const;
  /// The knob of @p s for @p mode: its range, steps, digits and unit.
  void            setUpKnob(Strip &s, ElectronicLoad::Mode mode);
  void            turned(int ch, double value);
  void            turnOn(int ch);
  /// The mode of @p ch to @p mode: a real load whose input is on asks
  /// first, unless ARMed.
  void            changeMode(int ch, ElectronicLoad::Mode mode);
  void            showArmed(bool armed);
  QStringList     problems(int ch) const;
  void            showProblems();

  QPointer<ElectronicLoad> m_load;
  LoadLcdWidget  *m_display;
  QGridLayout    *m_grid;
  QWidget        *m_bottom = nullptr;
  QToolButton    *m_emergencyStop = nullptr;
  QToolButton    *m_arm = nullptr;
  QList<Strip>    m_strips;
};
