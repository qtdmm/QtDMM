// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/qcpplotbase.h"
#include "ui/decimalpoint.h"


#include "ui/views/qcp.h"

#include <QVBoxLayout>

namespace
{
/// What the crosshair says, in a box top left of the plot: the first line,
/// below it a row per curve with a piece of its line (as the legend has it).
/// Plot colour mostly covering, a thin frame, the scheme's lettering.
class CrossBox : public QCPAbstractItem
{
public:
  explicit CrossBox(QCustomPlot *plot) : QCPAbstractItem(plot) {}
  double selectTest(const QPointF &, bool, QVariant * = nullptr) const override { return -1; }

  QString head;
  QList<std::pair<QPen, QString>> rows;   ///< a curve's line and its value
  QColor ink;
  QColor fill;
  QColor frame;

protected:
  void draw(QCPPainter *painter) override
  {
    const QRect area = clipRect();
    const QFontMetrics fm(mParentPlot->font());
    const int stroke = fm.height();
    const int pad = 4;
    int w = fm.horizontalAdvance(head);
    for (const auto &r : rows)
      w = qMax(w, stroke + pad + fm.horizontalAdvance(r.second));
    const QRectF box(area.left() + 6.5, area.top() + 6.5, w + 2 * pad, fm.height() * (1 + rows.size()) + 2 * pad);
    painter->setAntialiasing(false);
    painter->setPen(QPen(frame, 1));
    painter->setBrush(fill);
    painter->drawRect(box);
    painter->setAntialiasing(true);
    painter->setFont(mParentPlot->font());
    painter->setPen(ink);
    double y = box.top() + pad;
    painter->drawText(QPointF(box.left() + pad, y + fm.ascent()), head);
    for (const auto &r : rows)
    {
      y += fm.height();
      QPen pen = r.first;
      pen.setWidthF(qMax(2.0, pen.widthF()));
      painter->setPen(pen);
      const double mid = y + fm.height() / 2.0;
      painter->drawLine(QPointF(box.left() + pad, mid), QPointF(box.left() + pad + stroke, mid));
      painter->setPen(ink);
      painter->drawText(QPointF(box.left() + 2 * pad + stroke, y + fm.ascent()), r.second);
    }
  }
};
}

bool QcpPlotBase::s_openGlDefault = false;

QcpPlotBase::QcpPlotBase(QWidget *parent) : GraphCommon(parent)
{
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  m_plot = new QCustomPlot(this);
  layout->addWidget(m_plot);
  m_plot->setLocale(DecimalPoint::locale());   // numbers with the point, as everywhere
#ifdef QCUSTOMPLOT_USE_OPENGL
  m_plot->setOpenGl(s_openGlDefault, 4);
#endif
  // the window's menu: the plot's right click is this widget's
  m_plot->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(m_plot, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos)
  {
    Q_EMIT customContextMenuRequested(mapFromGlobal(m_plot->mapToGlobal(pos)));
  });

  // the crosshair on a layer of its own: a mouse move replots only that
  // (NeoQCP wants the result looked at; the layer is fetched right below)
  [[maybe_unused]] const bool added = m_plot->addLayer(QStringLiteral("crosshair"), m_plot->layer(QStringLiteral("overlay")),
                                                       QCustomPlot::limBelow);
  m_crossLayer = m_plot->layer(QStringLiteral("crosshair"));
  m_crossLayer->setMode(QCPLayer::lmBuffered);
  m_crossX = new QCPItemStraightLine(m_plot);
  m_crossY = new QCPItemStraightLine(m_plot);
  m_crossText = new CrossBox(m_plot);
  for (QCPAbstractItem *item : std::initializer_list<QCPAbstractItem *>{ m_crossX, m_crossY, m_crossText })
  {
    item->setLayer(m_crossLayer);
    item->setSelectable(false);
    item->setVisible(false);
  }
  m_plot->setMouseTracking(true);
  m_plot->installEventFilter(this);
  connect(m_plot, &QCustomPlot::mouseMove, this, &QcpPlotBase::moveCrosshair);

  m_refreshTimer.setSingleShot(true);
  connect(&m_refreshTimer, &QTimer::timeout, this, &QcpPlotBase::refreshPlot);
}

void QcpPlotBase::setOpenGlEnabledDefault(bool enabled)
{
  s_openGlDefault = enabled;
}

void QcpPlotBase::setTheme(const PlotTheme &theme)
{
  GraphCommon::setTheme(theme);
  theme.applyTo(m_plot);
  const QColor labels = theme.resolved(palette()).labels;
  auto *box = static_cast<CrossBox *>(m_crossText);
  const PlotTheme look = theme.resolved(palette());
  const QBrush back = look.background;
  QColor fill = back.gradient() && !back.gradient()->stops().isEmpty() ? back.gradient()->stops().constFirst().second : back.color();
  fill.setAlphaF(0.85);
  box->ink = labels;
  box->fill = fill;
  box->frame = look.grid;
  const QPen cross(labels, 1, Qt::DotLine);
  m_crossX->setPen(cross);
  m_crossY->setPen(cross);
  m_plot->replot(QCustomPlot::rpQueuedReplot);
}

void QcpPlotBase::scheduleRefresh()
{
  if (!hold() && !m_refreshTimer.isActive())
    m_refreshTimer.start(kRefreshMs);
}

void QcpPlotBase::cancelRefresh()
{
  m_refreshTimer.stop();
}

void QcpPlotBase::setCrosshairEnabled(bool enabled)
{
  m_crosshairEnabled = enabled;
  if (!enabled)
    hideCrosshair();
}

void QcpPlotBase::setAxisRange(QCPAxis *axis, const PlotAxis::Range &range)
{
  if (!axis)
    return;
  axis->setRange(range.minimum / range.factor, range.maximum / range.factor);
  axis->setLabel(range.title);
  m_axisUnits.insert(axis, range.unit);
}

QString QcpPlotBase::axisValueText(QCPAxis *axis, double value) const
{
  const QString unit = m_axisUnits.value(axis);
  const QString number = QString::number(value, 'g', 4);
  return unit.isEmpty() ? number : QString("%1 %2").arg(number, unit);
}

QString QcpPlotBase::crosshairText(double x, double y) const
{
  return QString("%1   %2").arg(axisValueText(m_plot->xAxis, x), axisValueText(m_plot->yAxis, y));
}

QcpPlotBase::CrosshairAt QcpPlotBase::crosshairAt(double x, double y)
{
  return { x, y, true, crosshairText(x, y) };
}

void QcpPlotBase::setCrosshairPen(const QPen &pen)
{
  m_crossX->setPen(pen);
  m_crossY->setPen(pen);
}

void QcpPlotBase::moveCrosshair(QMouseEvent *event)
{
  const QPointF pos = event->position();
  if (!m_crosshairEnabled || !m_plot->axisRect()->rect().contains(pos.toPoint()))
  {
    hideCrosshair();
    return;
  }
  const CrosshairAt at = crosshairAt(m_plot->xAxis->pixelToCoord(pos.x()), m_plot->yAxis->pixelToCoord(pos.y()));
  m_crossX->point1->setCoords(at.x, 0);
  m_crossX->point2->setCoords(at.x, 1);
  m_crossY->point1->setCoords(0, at.y);
  m_crossY->point2->setCoords(1, at.y);
  auto *box = static_cast<CrossBox *>(m_crossText);
  box->head = at.head.isEmpty() ? at.text : at.head;
  box->rows.clear();
  for (const auto &r : at.rows)
    box->rows.append({ r.pen, r.text });
  m_crossX->setVisible(true);
  m_crossText->setVisible(true);
  m_crossY->setVisible(at.horizontal);
  m_crossLayer->replot();
}

QString QcpPlotBase::crosshairShown() const
{
  const auto *box = static_cast<const CrossBox *>(m_crossText);
  if (!box->visible())
    return QString();
  QStringList lines{ box->head };
  for (const auto &r : box->rows)
    lines << r.second;
  return lines.join('\n');
}

void QcpPlotBase::hideCrosshair()
{
  if (!m_crossText->visible())
    return;
  for (QCPAbstractItem *item : std::initializer_list<QCPAbstractItem *>{ m_crossX, m_crossY, m_crossText })
    item->setVisible(false);
  m_crossLayer->replot();
}

bool QcpPlotBase::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == m_plot && event->type() == QEvent::Leave)
    hideCrosshair();
  return GraphCommon::eventFilter(watched, event);
}
