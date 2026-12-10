// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/views/plottheme.h"

#include <QWidget>

class QIcon;
class QPrinter;
class QToolButton;

/// What every side plot has, whatever draws it: the design's colours, a
/// title and hold. The plots keep and draw their samples themselves; the
/// ones on QCustomPlot build on QcpGraphCommon, the Poincaré plot paints
/// with QPainter (QCustomPlot does not suit it).
///
/// Hold has the same face in every graph: a button ⏸ / ▶ at the top right
/// (the main graph has it in its time bar instead),, ▶ while the picture stands.
class GraphCommon : public QWidget
{
  Q_OBJECT
public:
  explicit GraphCommon(QWidget *parent = nullptr);

  /// The window design's colours; @p data may be invalid (a plot with colours of its own).
  void             setThemeColors(const QBrush &background, const QColor &grid, const QColor &labels,
                                  const QColor &data = QColor());
  virtual void     setTheme(const PlotTheme &theme);
  const PlotTheme &theme() const { return m_theme; }
  virtual void     setTitle(const QString &title);
  const QString   &title() const { return m_title; }
  /// Freezes the picture; readings still come in and show once it is released.
  virtual void     setHold(bool hold);
  bool             hold() const { return m_hold; }
  virtual void     clear() = 0;
  /// The picture as it is, without the hold button.
  QPixmap          picture();
  /// The picture as a file, by its suffix (png, jpg; svg where exportsSvg()). False: not written.
  virtual bool     exportImageFile(const QString &fileName);
  virtual bool     exportsSvg() const { return false; }
  /// The picture on the clipboard.
  virtual void     copyImage();
  /// A page: @p title, @p comment, the picture below.
  virtual void     print(QPrinter *printer, const QString &title, const QString &comment);
  /// Pause, or play while @p held (the readings table's icons).
  static QIcon     holdIcon(bool held);
  /// For tests: the hold button.
  QToolButton     *holdButton() const { return m_holdButton; }

Q_SIGNALS:
  /// Hold went on or off (button or menu).
  void             holdToggled(bool hold);

protected:
  /// The main graph: the button is in its time bar.
  void             setHoldButtonShown(bool shown);
  void             resizeEvent(QResizeEvent *event) override;

private:
  QToolButton *m_holdButton;

  PlotTheme m_theme;
  QString   m_title;
  bool      m_hold = false;
};
