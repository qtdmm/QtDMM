// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>

#include <QHash>
#include <QPointer>

#include "core/relaycard.h"
#include "ui/outputfront.h"

class QHBoxLayout;
class QMenu;
class RelayLcdWidget;

/// The front of a relay card (RelayCard): the LCD is the controls - one
/// tile per relay shown (RelayLcdWidget), a click or Space switches it -
/// and below it one row: ARM (while the card asks before on), All off and
/// E-Stop.
///
/// - **On** asks first, unless ARMed or the card or the relay is told not
///   to (RelayCard::asksBeforeOn()); **off** never asks.
/// - **All off** leaves the relays exempted (ChannelSettings::stays) as
///   they are; **E-Stop** switches every relay shown off.
/// - **A tile's menu** (tileMenu(), the LCD's context menu on a tile):
///   rename, exempt from All off, ask before on, hide.
class RelayFrontPanel : public OutputFront
{
  Q_OBJECT
public:
  static constexpr int kSendInterval = 300;   ///< ms; a relay has no knob

  explicit RelayFrontPanel(RelayCard *card, QWidget *parent = nullptr);

  RelayLcdWidget *display() const { return m_display; }
  RelayCard      *card() const { return m_card; }
  QToolButton    *armKey() const { return m_arm; }
  QToolButton    *emergencyStopKey() const { return m_emergencyStop; }
  /// The relay of tile @p k, -1 for none.
  int             channelOf(int k) const;
  /// A click on tile @p k: off at once, on after the question if one is due.
  void            activate(int k);
  /// The menu of the tile at @p pos (the LCD's coordinates), filled and
  /// shown; false when there is no tile there (the LCD's own menu then).
  bool            tileMenu(const QPoint &pos);
  /// The menu of tile @p k, not shown (the tests).
  QMenu          *makeTileMenu(int k, QWidget *parent);
  /// Rename relay @p ch: asks for the name, empty is the card's own.
  void            rename(int ch);

protected:
  void            rebuild() override;
  void            showState(int ch) override;
  bool            sendPending() override { return false; }
  void            releaseKnobs() override {}
  /// E-Stop stays: a low window makes the LCD smaller instead.
  bool            foldsByItself() const override { return false; }

Q_SIGNALS:
  /// A relay did not switch: which and why, for the status bar.
  void    relayFailed(const QString &text);
  /// What relayFailed() said with @p text is over: asked again, or it answers.
  void    relayFailureOver(const QString &text);

private:
  void            showArmed(bool armed);
  /// Relay @p ch on, on a card that has to be started (RelayCard::needsStart()).
  void            askStart(int ch);
  void            changeSettings(int ch, const std::function<void(RelayCard::ChannelSettings &)> &change);

  QPointer<RelayCard> m_card;
  RelayLcdWidget *m_display;
  QHBoxLayout    *m_row;
  QToolButton    *m_arm = nullptr;
  QToolButton    *m_emergencyStop = nullptr;
  void    sayHiddenOn();
  QHash<int, QString> m_failures;   ///< said with relayFailed(), by channel
  QString m_hiddenOn;                ///< said with relayFailed(): relays hidden while on (R31 B1)
  QList<int>      m_shown;   ///< the relay of each tile
};
