// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>

#include <QList>
#include <QPointer>
#include <QToolButton>
#include <QWidget>

#include "core/outputdevice.h"

class QMessageBox;
class FoldButton;
class LcdPanel;
class PanelGear;
class QLabel;
class QTimer;

/// What the fronts of devices with outputs share (PsuFrontPanel,
/// GenFrontPanel): their LCD on top with the gear in its name plate, the
/// controls below it, the handle that folds the controls away (as on the
/// meters' fronts, FrontPanel), a channel's name tag, its OUT key with the
/// LED and ALL OUT, and when a turned knob is sent: the first turn at once,
/// the next at most every sendInterval ms, the last one always.
///
/// A subclass creates its LCD, hands it to setDisplay(), fills controls()
/// in rebuild() (called by its own constructor, then whenever the settings
/// change) and shows a channel's state in showState(). Its knobs note what
/// is to be sent and call sendSoon().
class OutputFront : public QWidget
{
  Q_OBJECT
public:
  /// The device's name on the LCD's bezel.
  void    setCaption(const QString &caption);
  /// The controls folded away by the person (the handle); what is kept.
  void    setFolded(bool folded);
  bool    isFolded() const { return m_userFolded; }
  /// The controls shown: not folded by the person, and the window has room
  /// for them (too low it folds them itself, back with room).
  bool    controlsShown() const { return !m_userFolded && !m_autoFolded; }
  /// Pixels the controls and the handle take below the LCD, the controls'
  /// also while folded by itself for want of room: the window is asked
  /// for it (not while the person folded them).
  int     controlsHeight() const;
  /// The part of it that goes while folded for want of room.
  int     foldHeight() const;
  /// An OUT key's LED: green while the output is on; amber while an off
  /// waits for the device to be back.
  static QIcon led(bool on, bool offWaiting = false);
  /// The OUT/IN @p key of @p ch: its LED, and in its tooltip an off that
  /// waits for the device to be back (R33 C1).
  void    showOutputKey(QToolButton *key, int ch, bool on);
  /// Whether the key of channel @p ch may switch on: its setpoints are read,
  /// or the device does not tell them (the question says so).
  bool    onKnown(int ch) const;
  /// The LCD on top (the subclass's, as an LcdPanel).
  LcdPanel *lcd() const { return m_lcd; }
  /// ALL OUT; nullptr with one channel shown.
  QToolButton *allOffKey() const { return m_allOff; }
  /// The device speaks SCPI: the key of its SCPI terminal among the controls.
  void    setTerminal(bool available);
  /// The key of the SCPI terminal only while the device is connected.
  void    setTerminalEnabled(bool enabled);

Q_SIGNALS:
  /// The gear: the device's settings.
  void    settingsRequested();
  void    foldToggled(bool folded);
  /// The SCPI terminal for this device.
  void    terminalRequested();
  /// controlsShown() changed by the room the window has.
  void    controlsShownChanged();

protected:
  OutputFront(OutputDevice *device, int sendInterval, QWidget *parent = nullptr);
  /// Opens @p question (Yes and No, or Cancel) on channel @p ch without
  /// waiting for it; @p answered gets the button. The window is not
  /// blocked: E-Stop takes a click all the while. Answered with No by the
  /// emergency off and a lost connection (a Yes after them would switch on
  /// again), when something else is set on the channel (it asked for the
  /// values of before) and by the next question of any front.
  void    ask(int ch, QMessageBox *question, const std::function<void(int button)> &answered);
  /// Whether too low a window folds the controls away.
  virtual bool foldsByItself() const { return true; }
  /// The LCD on top (a child of this front); once, in the constructor.
  void    setDisplay(LcdPanel *display);
  /// The widget the controls go into, below the LCD.
  QWidget *controls() const { return m_controls; }

  /// The LCD's channels and the controls anew (channels shown, colours, limits).
  virtual void rebuild() = 0;
  /// Channel @p ch's state on the LCD, its knobs and keys.
  virtual void showState(int ch) = 0;
  /// Sends what was turned; true while something went or still waits.
  virtual bool sendPending() = 0;
  /// Nothing more to send: the knobs follow the device again.
  virtual void releaseKnobs() = 0;

  /// A knob was turned: sendPending() now, or when the interval is over.
  void    sendSoon();
  /// Whether the interval after the last send still runs.
  bool    isSending() const;
  void    stopSending();

  /// The style of the dark keys.
  static QString keyStyle();
  /// A channel's name on its colour, as on the LCD.
  static QLabel *nameTag(const QString &name, const QColor &color, QWidget *parent);
  /// The OUT key of the channel @p name; the subclass connects it.
  static QToolButton *makeOutKey(const QString &name, QWidget *parent);
  /// ALL OUT, connected; the subclass places it.
  QToolButton *makeAllOffKey();
  void    removeAllOffKey();
  bool    hasTerminal() const { return m_hasTerminal; }
  /// The key of the SCPI terminal, connected; the subclass places it (hasTerminal()).
  QToolButton *makeTerminalKey(QWidget *parent);
  /// ARM, a toggle switch connected to the device's setArmed(), with
  /// @p tip; the subclass places it and shows the device's ARM (showArmKey()).
  QToolButton *makeArmKey(QWidget *parent, const QString &tip);
  /// @p arm (may be null) as @p armed: the lever and the check, without a signal.
  void    showArmKey(QToolButton *arm, bool armed) const;
  /// An OUT (or IN) key's style: framed red while ARMed, a click switches at once.
  static QString outKeyStyle(bool armed);
  /// E-Stop, red: the subclass connects it (its pending values dropped, allOff()).
  static QToolButton *makeEmergencyStopKey(QWidget *parent);
  /// @p w locked by a setpoint node (@p external) says by whom (@p owner);
  /// its own tooltip back after.
  static void lockedTip(QWidget *w, bool external, const QString &owner);

  /// Where the strip of device channel @p ch is in @p strips; -1 without one.
  template <typename Strip>
  static int indexOf(const QList<Strip> &strips, int ch)
  {
    for (int k = 0; k < int(strips.size()); ++k)
      if (strips[k].ch == ch)
        return k;
    return -1;
  }

  bool    eventFilter(QObject *watched, QEvent *event) override;
  void    resizeEvent(QResizeEvent *event) override;
  /// The LCD at its smallest and the handle: lower, the controls fold. As
  /// wide as the controls need unless the person folded them.
  QSize   minimumSizeHint() const override;

private:
  void    sendNow();
  void    placeCorner();
  /// The controls and the handle as controlsShown() says.
  void    showControls();
  /// Folded by itself while the LCD would get less than its smallest size.
  void    fitControls();

  QPointer<OutputDevice> m_device;
  QTimer     *m_send;
  QToolButton *m_allOff = nullptr;
  QPointer<QToolButton> m_terminal;   ///< gone with the subclass's controls
  bool        m_hasTerminal = false;
  bool        m_terminalEnabled = true;
  LcdPanel   *m_lcd = nullptr;
  QWidget    *m_controls;
  FoldButton *m_fold;
  PanelGear  *m_gear = nullptr;
  bool        m_userFolded = false;
  bool        m_autoFolded = false;
};
