// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/views/qcpgraphcommon.h"

#include <QPointer>

class QCPGraph;
class ResultTable;

/// The XY graph of a ResultTable: the first column across, every other one
/// a curve of points joined by lines. The curves in the unit of the first
/// one are on the left axis, those in other units on the right one; each
/// axis linear or logarithmic, as the table says (the script or the menu).
class ResultPlot : public QcpGraphCommon
{
  Q_OBJECT
public:
  explicit ResultPlot(QWidget *parent = nullptr);

  void        setTable(ResultTable *table);
  void        setLogX(bool on);
  void        setLogY(bool on);
  bool        logX() const;
  bool        logY() const;
  void        setTheme(const PlotTheme &theme) override;
  /// The curves drawn (tests): one per column after the first.
  int         curveCount() const { return int(m_graphs.size()); }
  /// The curves on the right axis (tests).
  int         rightCurveCount() const;

private:
  void        refreshPlot() override;
  void        holdChanged(bool) override {}
  void        clearSamples() override {}
  void        rebuild();
  void        applyLog(QCPAxis *axis, bool on);
  void        applyAxes();
  QColor      colorOf(int i) const;

  QPointer<ResultTable> m_table;
  QList<QCPGraph *> m_graphs;
  QColor      m_data;
  bool        m_shownLogX = false;
  bool        m_shownLogY = false;
};
