// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/resultplot.h"

#include "recording/resulttable.h"
#include "ui/views/qcp.h"

#include <cmath>
#include <limits>

ResultPlot::ResultPlot(QWidget *parent) : QcpGraphCommon(parent, tr("No results yet"))
{
  for (QCPAxis *axis : { m_plot->xAxis, m_plot->yAxis })
  {
    axis->setNumberFormat(QStringLiteral("gb"));
    axis->setNumberPrecision(4);
  }
  m_plot->legend->setVisible(false);
  setHoldButtonShown(false);   // a script's table: nothing comes on its own
  refreshPlot();
}

void ResultPlot::setTable(ResultTable *table)
{
  if (m_table)
    disconnect(m_table, nullptr, this, nullptr);
  m_table = table;
  if (table)
  {
    connect(table, &ResultTable::reset, this, &ResultPlot::rebuild);
    connect(table, &ResultTable::rowAdded, this, [this] { scheduleRefresh(); });
    connect(table, &ResultTable::nameChanged, this, &ResultPlot::setTitle);
  }
  rebuild();
}

void ResultPlot::setLogX(bool on)
{
  m_logX = on;
  applyLog(m_plot->xAxis, on);
  refreshPlot();
}

void ResultPlot::setLogY(bool on)
{
  m_logY = on;
  applyLog(m_plot->yAxis, on);
  refreshPlot();
}

void ResultPlot::applyLog(QCPAxis *axis, bool on)
{
  axis->setScaleType(on ? QCPAxis::stLogarithmic : QCPAxis::stLinear);
  if (on)
    axis->setTicker(QSharedPointer<QCPAxisTickerLog>::create());
  else
    axis->setTicker(QSharedPointer<QCPAxisTicker>::create());
}

void ResultPlot::setTheme(const PlotTheme &theme)
{
  const PlotTheme t = theme.resolved(palette());
  m_data = t.data;
  QcpGraphCommon::setTheme(theme);
  // the legend in the plot's colours, not a white box on a dark one
  m_plot->legend->setBrush(t.background.style() == Qt::NoBrush ? palette().base() : t.background);
  m_plot->legend->setBorderPen(QPen(t.grid));
  m_plot->legend->setTextColor(t.labels);
  rebuild();
}

QColor ResultPlot::colorOf(int i) const
{
  // the theme's colour first, then hues far apart from it and each other
  static const QColor others[] = { QColor(0xe0, 0x6c, 0x2b), QColor(0x2a, 0x9d, 0x5c), QColor(0xb0, 0x4a, 0xc8),
                                   QColor(0xd4, 0xa0, 0x17), QColor(0x2f, 0x8f, 0xc8) };
  if (i == 0 && m_data.isValid())
    return m_data;
  return others[(i - (m_data.isValid() ? 1 : 0)) % int(std::size(others))];
}

void ResultPlot::rebuild()
{
  for (QCPGraph *g : std::as_const(m_graphs))
    m_plot->removeGraph(g);
  m_graphs.clear();
  const QStringList columns = m_table ? m_table->columns() : QStringList();
  for (int c = 1; c < columns.size(); ++c)
  {
    QCPGraph *g = m_plot->addGraph(m_plot->xAxis, m_plot->yAxis);
    const QColor color = colorOf(c - 1);
    g->setPen(QPen(color, 1.5));
    g->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, QPen(color), QBrush(color), 5));
    g->setName(columns[c]);
    m_graphs << g;
  }
  m_plot->legend->setVisible(m_graphs.size() > 1);
  setTitle(m_table ? m_table->name() : QString());
  refreshPlot();
}

void ResultPlot::refreshPlot()
{
  const int rows = m_table && !m_graphs.isEmpty() ? m_table->rowCount() : 0;
  setNoDataVisible(rows == 0);
  // the ranges over what the axes can show (log: above 0 only)
  const auto shown = [](double v, bool log) { return std::isfinite(v) && (!log || v > 0); };
  double xmin = std::numeric_limits<double>::max(), xmax = -xmin, ymin = xmin, ymax = -xmin;
  for (int r = 0; r < rows; ++r)
  {
    const QList<double> &row = m_table->row(r);
    if (!shown(row[0], m_logX))
      continue;
    xmin = qMin(xmin, row[0]);
    xmax = qMax(xmax, row[0]);
    for (int c = 1; c < row.size(); ++c)
      if (shown(row[c], m_logY))
      {
        ymin = qMin(ymin, row[c]);
        ymax = qMax(ymax, row[c]);
      }
  }
  if (xmin > xmax)
    xmin = xmax = m_logX ? 1 : 0;
  if (ymin > ymax)
    ymin = ymax = m_logY ? 1 : 0;
  const QStringList columns = m_table ? m_table->columns() : QStringList();
  const QStringList units = m_table ? m_table->units() : QStringList();
  // log axes in the base unit: a prefix would not fit every decade
  const auto range = [](double lo, double hi, const QString &unit, bool log)
  {
    if (!log)
      return PlotAxis::range(lo, hi, unit);
    PlotAxis::Range r;
    r.minimum = lo == hi ? lo / 10 : lo / 1.2;
    r.maximum = lo == hi ? hi * 10 : hi * 1.2;
    r.unit = unit;
    return r;
  };
  PlotAxis::Range xAxis = range(xmin, xmax, units.value(0), m_logX);
  const QStringList yUnits = units.mid(1);
  const bool oneUnit = yUnits.count(yUnits.value(0)) == yUnits.size();
  PlotAxis::Range yAxis = range(ymin, ymax, oneUnit ? yUnits.value(0) : QString(), m_logY);
  const auto label = [](const QString &name, const QString &unit) { return unit.isEmpty() ? name : QString("%1 [%2]").arg(name, unit); };
  xAxis.title = label(columns.value(0), xAxis.unit);
  if (oneUnit)
    yAxis.title = label(columns.mid(1).join(", "), yAxis.unit);
  else
  {
    QStringList names;
    for (int c = 1; c < columns.size(); ++c)
      names << label(columns[c], units.value(c));
    yAxis.title = names.join(", ");
  }
  setAxisRange(m_plot->xAxis, xAxis);
  setAxisRange(m_plot->yAxis, yAxis);
  for (int g = 0; g < m_graphs.size(); ++g)
  {
    QVector<double> xs, ys;
    xs.reserve(rows);
    ys.reserve(rows);
    for (int r = 0; r < rows; ++r)
    {
      const QList<double> &row = m_table->row(r);
      xs << row[0] / xAxis.factor;
      ys << row[g + 1] / yAxis.factor;
    }
    m_graphs[g]->setData(xs, ys);
  }
  m_plot->replot(QCustomPlot::rpQueuedReplot);
}
