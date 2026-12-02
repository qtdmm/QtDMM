// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QWidget>


class QLabel;
class QToolButton;

/// The row above a graph, in the window's colours: on the left the side
/// area's pages Σ (statistics) and ⚙ (display) and ✎ (a note now); on the
/// right what it shows ("Live", "Recording · 0:01:20"), the time buttons -
/// "All" and the last 1, 5 or 30 minutes - and hold. It knows no graph:
/// the window is set and asked for.
class GraphTimeBar : public QWidget
{
  Q_OBJECT
public:
  explicit GraphTimeBar(QWidget *parent = nullptr);

  /// The button of the window shown is down: @p all, else the one of @p seconds if there is one.
  void        setWindow(int seconds, bool all);
  /// The display button (⚙) is down: the side area shows its tab.
  void        setDisplayChecked(bool on);
  /// The statistics button is down.
  void        setStatsChecked(bool on);
  /// The hold button is down (▶), else up (⏸).
  void        setHoldChecked(bool on);
  /// The note button can be clicked.
  void        setNoteEnabled(bool on);
  void        setStateText(const QString &text);
  QString     stateText() const;
  /// The width of the row: margins, the state and all
  /// the buttons (the graph's minimum width builds on it).
  int         fixedWidth() const;
  /// For tests: the button of @p seconds (0: "All"); nullptr without one.
  QToolButton *button(int seconds) const;

Q_SIGNALS:
  /// A time button was clicked: @p seconds, 0 for "All".
  void        windowChosen(int seconds);
  /// The display button (⚙) was clicked.
  void        displayToggled(bool on);
  /// The note button (the pencil) was clicked.
  void        noteClicked();
  /// The statistics button (Σ, at the right end) was clicked.
  void        statsToggled(bool on);
  /// The hold button (⏸ / ▶, at the right end) was clicked.
  void        holdToggled(bool on);

private:
  QLabel     *m_state;
  QList<QToolButton *> m_buttons;
  QToolButton *m_display;
  QToolButton *m_note;
  QToolButton *m_stats;
  QToolButton *m_hold;
  int         m_seconds = 0;
  bool        m_all = false;
};
