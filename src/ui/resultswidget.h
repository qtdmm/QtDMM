// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QWidget>

#include <functional>

class QMenu;
class QSplitter;
class QTableView;
class ResultPlot;
class ResultTable;
class ResultsModel;

/// The window of the results a script sends (QTDMM:RESult): the table on
/// the left, its XY graph on the right - one above the other when the
/// window is too narrow for both side by side; the menu switches the axes
/// to log, exports and clears.
class ResultsWidget : public QWidget
{
  Q_OBJECT
public:
  ResultsWidget(ResultTable *table, QWidget *parent = nullptr);

  ResultPlot *plot() const { return m_plot; }
  QTableView *table() const { return m_view; }
  /// Side by side (Horizontal) or one above the other (tests).
  Qt::Orientation orientation() const;
  /// Asks for a file and writes the table (CSV, xlsx, ods).
  void        exportTable();
  /// The start of a file's name: the table's name, else "results".
  QString     fileBase() const;
  /// Writes the table into @p file, the format by its suffix.
  bool        writeTable(const QString &file, QString *error) const;
  /// The window's own entries for its menu: log axes and "Data" with save
  /// (@p save, left out when empty: no project open), export, clear.
  void        addMenuActions(QMenu *menu, const std::function<void()> &save);

Q_SIGNALS:
  /// A right click in the table or the graph: the window's menu (MainWindow).
  void        menuRequested(const QPoint &globalPos);

protected:
  void        resizeEvent(QResizeEvent *event) override;

private:
  /// The width the table needs to show its columns whole.
  int         tableWidth() const;
  void        updateOrientation();

  QPointer<ResultTable> m_table;
  ResultsModel *m_model;
  QTableView *m_view;
  ResultPlot *m_plot;
  QSplitter  *m_split;
};
