// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/resultplot.h"

#include "recording/resulttable.h"
#include "ui/views/qcp.h"

#include <QHash>

#include <algorithm>
#include <cmath>
#include <limits>

ResultPlot::ResultPlot(QWidget *parent) : QcpGraphCommon(parent, tr("No results yet"))
{
  for (QCPAxis *axis : { m_plot->xAxis, m_plot->yAxis, m_plot->yAxis2 })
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
    connect(table, &ResultTable::axesChanged, this, &ResultPlot::applyAxes);
  }
  rebuild();
}

void ResultPlot::setLogX(bool on)
{
  if (m_table)
    m_table->setLogX(on);
}

void ResultPlot::setLogY(bool on)
{
  if (m_table)
    m_table->setLogY(on);
}

bool ResultPlot::logX() const
{
  return m_table && m_table->logX();
}

bool ResultPlot::logY() const
{
  return m_table && m_table->logY();
}

int ResultPlot::rightCurveCount() const
{
  return int(std::count_if(m_graphs.cbegin(), m_graphs.cend(),
                           [this](const QCPGraph *g) { return g->valueAxis() == m_plot->yAxis2; }));
}

void ResultPlot::applyAxes()
{
  m_shownLogX = logX();
  m_shownLogY = logY();
  applyLog(m_plot->xAxis, m_shownLogX);
  applyLog(m_plot->yAxis, m_shownLogY);
  applyLog(m_plot->yAxis2, m_shownLogY);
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
  const QStringList units = m_table ? m_table->units() : QStringList();
  for (int c = 1; c < columns.size(); ++c)
  {
    // the first curve's unit on the left, the others on the right
    QCPAxis *axis = units.value(c) == units.value(1) ? m_plot->yAxis : m_plot->yAxis2;
    QCPGraph *g = m_plot->addGraph(m_plot->xAxis, axis);
    const QColor color = colorOf(c - 1);
    g->setPen(QPen(color, 1.5));
    g->setScatterStyle(QCPScatterStyle(QCPScatterStyle::ssCircle, QPen(color), QBrush(color), 5));
    g->setName(columns[c]);
    m_graphs << g;
  }
  m_plot->legend->setVisible(m_graphs.size() > 1);
  m_plot->yAxis2->setVisible(rightCurveCount() > 0);
  m_plot->yAxis2->setTickLabels(rightCurveCount() > 0);
  setTitle(m_table ? m_table->name() : QString());
  applyAxes();
}

void ResultPlot::refreshPlot()
{
  const int rows = m_table && !m_graphs.isEmpty() ? m_table->rowCount() : 0;
  setNoDataVisible(rows == 0);
  const QStringList columns = m_table ? m_table->columns() : QStringList();
  const QStringList units = m_table ? m_table->units() : QStringList();
  // the ranges over what the axes can show (log: above 0 only)
  const auto shown = [](double v, bool log) { return std::isfinite(v) && (!log || v > 0); };
  struct Span
  {
    double lo = std::numeric_limits<double>::max(), hi = -std::numeric_limits<double>::max();
    void add(double v) { lo = qMin(lo, v); hi = qMax(hi, v); }
  };
  Span x;
  QHash<const QCPAxis *, Span> y;
  for (int r = 0; r < rows; ++r)
  {
    const QList<double> &row = m_table->row(r);
    if (!shown(row[0], m_shownLogX))
      continue;
    x.add(row[0]);
    for (int g = 0; g < m_graphs.size(); ++g)
      if (shown(row[g + 1], m_shownLogY))
        y[m_graphs[g]->valueAxis()].add(row[g + 1]);
  }
  // log axes in the base unit: a prefix would not fit every decade
  const auto range = [](Span s, const QString &unit, bool log)
  {
    if (s.lo > s.hi)
      s.lo = s.hi = log ? 1 : 0;
    if (!log)
      return PlotAxis::range(s.lo, s.hi, unit);
    PlotAxis::Range r;
    r.minimum = s.lo == s.hi ? s.lo / 10 : s.lo / 1.2;
    r.maximum = s.lo == s.hi ? s.hi * 10 : s.hi * 1.2;
    r.unit = unit;
    return r;
  };
  const auto label = [](const QString &name, const QString &unit) { return unit.isEmpty() ? name : QString("%1 [%2]").arg(name, unit); };
  PlotAxis::Range xAxis = range(x, units.value(0), m_shownLogX);
  xAxis.title = label(columns.value(0), xAxis.unit);
  setAxisRange(m_plot->xAxis, xAxis);
  // each Y axis: its unit when all its curves share one, the names of its curves
  QHash<const QCPAxis *, PlotAxis::Range> yRange;
  for (QCPAxis *axis : { m_plot->yAxis, m_plot->yAxis2 })
  {
    QStringList axisUnits, names;
    for (int g = 0; g < m_graphs.size(); ++g)
      if (m_graphs[g]->valueAxis() == axis)
        axisUnits << units.value(g + 1);
    const bool oneUnit = !axisUnits.isEmpty() && axisUnits.count(axisUnits.first()) == axisUnits.size();
    PlotAxis::Range r = range(y.value(axis), oneUnit ? axisUnits.first() : QString(), m_shownLogY);
    for (int g = 0; g < m_graphs.size(); ++g)
      if (m_graphs[g]->valueAxis() == axis)
        names << (oneUnit ? columns.value(g + 1) : label(columns.value(g + 1), units.value(g + 1)));
    r.title = oneUnit ? label(names.join(", "), r.unit) : names.join(", ");
    setAxisRange(axis, r);
    yRange.insert(axis, r);
  }
  for (int g = 0; g < m_graphs.size(); ++g)
  {
    const double yFactor = yRange.value(m_graphs[g]->valueAxis()).factor;
    QVector<double> xs, ys;
    xs.reserve(rows);
    ys.reserve(rows);
    for (int r = 0; r < rows; ++r)
    {
      const QList<double> &row = m_table->row(r);
      xs << row[0] / xAxis.factor;
      ys << row[g + 1] / yFactor;
    }
    m_graphs[g]->setData(xs, ys);
  }
  m_plot->replot(QCustomPlot::rpQueuedReplot);
}
