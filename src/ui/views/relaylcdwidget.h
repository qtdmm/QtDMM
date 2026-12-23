// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QSize>

#include "ui/views/channellcdpanel.h"

/// The display of a relay card, and its controls at once: one tile per
/// relay shown, a click on it (or Space on the one with the focus frame,
/// the arrow keys move it) asks to switch it (tileActivated()); the front
/// decides whether to ask first.
///
/// - **Grid:** by the number of tiles only, so it does not jump: up to 4
///   in one row, then 2×4, 3×4 and 4×5 (rows × columns). Too narrow, the
///   LCD gets smaller instead of breaking the rows.
/// - **A tile:** the relay's number and name above, its state below: ON lit,
///   OFF as a ghost; from 9 tiles a dot instead of the word, from 13 the
///   name only where it fits (else in the tooltip). Unknown is "? --" in a
///   dashed frame, so it is not taken for off without colour either; a
///   request sent and not confirmed blinks, at most kPendingBlink; ERR in
///   the tile when it failed; ⊘ before the state when All off leaves it.
/// - **Status row:** ARM, the errors (ERR n), the exempted relays (⊘ n) and NO ACK,
///   readable with 20 small tiles too.
class RelayLcdWidget : public ChannelLcdPanel
{
  Q_OBJECT
public:
  static constexpr int kPendingBlink = 2000;   ///< ms
  enum class State { Off, On, Unknown };
  /// A tile as the display shows it.
  struct Tile
  {
    int     number = 1;   ///< the relay's, from 1
    QString name;
  };

  explicit RelayLcdWidget(QWidget *parent = nullptr);

  void setTiles(const QList<Tile> &tiles);
  int  channelCount() const override { return int(m_tiles.size()); }
  /// Rows × columns for @p tiles (QSize: width columns, height rows).
  static QSize grid(int tiles);
  /// The arrangement now: grid(int), but 3 and 4 tiles two by two when the
  /// display is not wide enough for a row of them.
  QSize grid() const;

  void setState(int k, State state);
  /// A request sent and not confirmed yet: the state blinks, at most kPendingBlink.
  void setPending(int k, bool pending);
  void setError(int k, const QString &error);
  /// Left on by All off: ⊘ before the state.
  void setExempt(int k, bool exempt);
  /// An off waits for the card to be back: the tile blinks and says so.
  void setOffWaiting(int k, bool waiting);
  /// The alarm that switched it off and holds it (OutputDevice::heldOffBy()), empty: none.
  void    setHeldBy(int k, const QString &alarm);
  void setArmed(bool armed);
  /// The card does not say how its relays are: NO ACK in the status row
  /// once something was sent.
  void setNoAck(bool noAck);

  /// The tile at @p pos (widget coordinates), -1 for none.
  int  tileAt(const QPointF &pos) const;
  QRectF tileRect(int k) const;
  /// The tile with the focus frame (the keyboard's), -1 without tiles.
  int  current() const { return m_current; }
  void setCurrent(int k);

  /// For the tests: the state as shown ("ON", "OFF", "?", "ERR"), with "⊘ "
  /// before it when exempted; the status row ("ARM ERR 1 ⊘ 2"); whether
  /// the tile's name is written in it, and whether it blinks now.
  QString stateText(int k) const;
  QString statusText() const;
  bool    namesShown() const;
  bool    blinking(int k) const;
  double  stateFontPx() const { return m_tiles.isEmpty() ? 0 : stateFont(tileRect(0)); }

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

Q_SIGNALS:
  /// Tile @p k clicked, or Space/Enter on it.
  void tileActivated(int k);
  /// F2 on tile @p k: rename it (not a double click: its first click
  /// would switch the relay).
  void tileRenameRequested(int k);

protected:
  double minAspect() const override;
  double maxAspect() const override;
  bool   setLit(int ch) const override;
  void   paintContent(QPainter &p) override;
  bool   event(QEvent *e) override;
  void   mouseMoveEvent(QMouseEvent *e) override;
  void   mouseReleaseEvent(QMouseEvent *e) override;
  void   leaveEvent(QEvent *e) override;
  void   keyPressEvent(QKeyEvent *e) override;
  void   focusInEvent(QFocusEvent *e) override;
  void   focusOutEvent(QFocusEvent *e) override;

private:
  struct Shown
  {
    Tile    tile;
    State   state = State::Unknown;
    qint64  pendingUntil = -1;   ///< startSet()'s, -1: not pending
    QString error;
    bool    exempt = false;
    bool    offWaiting = false;   ///< setOffWaiting()
    QString heldBy;               ///< setHeldBy()
  };
  /// Shown is what was sent, not what the card said.
  bool   sentOnly() const;
  bool   valid(int k) const { return k >= 0 && k < int(m_tiles.size()); }
  /// The status row and the tiles' area within the face.
  QRectF statusRow() const;
  QRectF tilesArea() const;
  void   drawTile(QPainter &p, int k) const;
  void   drawStatus(QPainter &p) const;
  /// The name fits in a tile of @p r at @p fontPx.
  bool   nameFits(const QRectF &r) const;
  static double tileFont(const QRectF &r);
  /// Where a tile's state goes, and its font: the same in every tile.
  static QRectF stateArea(const QRectF &r);
  double stateFont(const QRectF &r) const;
  static double compactFont(const QRectF &r);
  static double compactNameFont(const QRectF &r);
  void   drawCompact(QPainter &p, int k, const QRectF &tile) const;
  void   drawDot(QPainter &p, const QRectF &circle, bool on) const;

  QList<Shown> m_tiles;
  bool m_armed = false;
  bool m_noAck = false;
  int  m_current = -1;
  int  m_hover = -1;
};
