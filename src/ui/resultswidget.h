// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QWidget>

class QMenu;
class QTableView;
class ResultPlot;
class ResultTable;
class ResultsModel;

/// The window of the results a script sends (QTDMM:RESult): the table on
/// the left, its XY graph on the right; the menu switches the axes to log,
/// exports and clears.
class ResultsWidget : public QWidget
{
  Q_OBJECT
public:
  ResultsWidget(ResultTable *table, QWidget *parent = nullptr);

  ResultPlot *plot() const { return m_plot; }
  QTableView *table() const { return m_view; }
  /// Asks for a file and writes the table (CSV, xlsx, ods).
  void        exportTable();
  /// The window's own entries for its menu: log axes, export, clear.
  void        addMenuActions(QMenu *menu);

Q_SIGNALS:
  /// A right click in the table or the graph: the window's menu (MainWindow).
  void        menuRequested(const QPoint &globalPos);

private:

  QPointer<ResultTable> m_table;
  ResultsModel *m_model;
  QTableView *m_view;
  ResultPlot *m_plot;
};
