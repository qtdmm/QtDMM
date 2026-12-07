// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/views/qcpgraphcommon.h"

#include <QPointer>

class QCPGraph;
class ResultTable;

/// The XY graph of a ResultTable: the first column across, every other one
/// a curve of points joined by lines; each axis linear or logarithmic.
class ResultPlot : public QcpGraphCommon
{
  Q_OBJECT
public:
  explicit ResultPlot(QWidget *parent = nullptr);

  void        setTable(ResultTable *table);
  void        setLogX(bool on);
  void        setLogY(bool on);
  bool        logX() const { return m_logX; }
  bool        logY() const { return m_logY; }
  void        setTheme(const PlotTheme &theme) override;
  /// The curves drawn (tests): one per column after the first.
  int         curveCount() const { return int(m_graphs.size()); }

private:
  void        refreshPlot() override;
  void        holdChanged(bool) override {}
  void        clearSamples() override {}
  void        rebuild();
  void        applyLog(QCPAxis *axis, bool on);
  QColor      colorOf(int i) const;

  QPointer<ResultTable> m_table;
  QList<QCPGraph *> m_graphs;
  QColor      m_data;
  bool        m_logX = false;
  bool        m_logY = false;
};
