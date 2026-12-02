// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/graphdisplaygroups.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "core/siprefix.h"
#include "ui/graphdisplaypanel.h"
#include "ui/graphmodel.h"
#include "ui/views/graphwidget.h"

namespace
{
/// The words of the groups (context GraphDisplayGroups).
struct Text
{
  Q_DECLARE_TR_FUNCTIONS(GraphDisplayGroups)
};

QString word(const char *text)
{
  return QCoreApplication::translate("GraphWidget", text);
}

/// A group's content: built again from the model, a moment after a change
/// (not inside the signal of a widget it deletes).
class Group : public QWidget
{
public:
  explicit Group(std::function<void(QFormLayout *)> fill) : m_fill(std::move(fill))
  {
    m_rebuild.setSingleShot(true);
    m_rebuild.setInterval(0);
    QObject::connect(&m_rebuild, &QTimer::timeout, this, [this] { build(); });
    build();
  }
  void later() { m_rebuild.start(); }

private:
  void build()
  {
    delete layout();
    for (QWidget *w : findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
      delete w;
    auto *form = new QFormLayout(this);
    form->setContentsMargins(14, 2, 2, 6);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_fill(form);
  }

  std::function<void(QFormLayout *)> m_fill;
  QTimer m_rebuild;
};

/// A number in @p unit (base unit), as the fixed-range dialog has it.
QDoubleSpinBox *number(QWidget *parent, double value, const QString &unit)
{
  auto *s = new QDoubleSpinBox(parent);
  s->setDecimals(6);
  s->setRange(-1e12, 1e12);
  s->setSuffix(unit.isEmpty() || unit == GraphWidget::kNoUnit ? QString() : " " + SiPrefix::displayText(unit));
  s->setValue(value);
  s->setKeyboardTracking(false);
  return s;
}

QWidget *axes(GraphModel *model, GraphWidget *graph, const std::function<QString(const ValueRef &)> &valueName)
{
  QPointer<GraphWidget> v(graph);
  auto *group = new Group([v, model, valueName](QFormLayout *form)
  {
    if (!v)
      return;
    QWidget *host = form->parentWidget();
    
    // each value's axis
    const QString places[] = { Text::tr("Left"), Text::tr("Right"), Text::tr("Third") };
    for (const ValueRef &value : model->values())
    {
      const QString name = valueName(value);
      if (name.isEmpty())
        continue;
      auto *box = new QComboBox(host);
      box->addItem(Text::tr("Automatic"), GraphModel::kAxisAuto);
      for (int axis = 0; axis < GraphWidget::kMaxAxes; ++axis)
        box->addItem(axis < 3 ? places[axis] : Text::tr("Axis %1").arg(axis + 1), axis);
      box->setCurrentIndex(qMax(0, box->findData(model->valueAxis(value))));
      QObject::connect(box, &QComboBox::activated, model, [model, value, box] { model->setValueAxis(value, box->currentData().toInt()); });
      auto *label = new QLabel(name, host);
      label->setWordWrap(true);
      form->addRow(label, box);
    }
    // each unit's range: automatic, or fixed between two numbers
    const QMap<QString, GraphModel::Range> ranges = model->fixedRanges();
    for (const QString &unit : v.data()->axisUnits())
    {
      const bool fixed = ranges.contains(unit);
      double lo = ranges.value(unit).first, hi = ranges.value(unit).second;
      if (!fixed)
        v.data()->axisRange(unit, lo, hi);
      auto *check = new QCheckBox(Text::tr("Fixed [%1]").arg(GraphWidget::unitText(unit)), host);
      check->setChecked(fixed);
      auto *low = number(host, lo, unit);
      auto *high = number(host, hi, unit);
      low->setEnabled(fixed);
      high->setEnabled(fixed);
      auto apply = [model, unit, check, low, high]
      {
        if (!check->isChecked())
          model->clearFixedRange(unit);
        else if (high->value() > low->value())
          model->setFixedRange(unit, low->value(), high->value());
      };
      QObject::connect(check, &QCheckBox::toggled, model, apply);
      QObject::connect(low, &QDoubleSpinBox::editingFinished, model, apply);
      QObject::connect(high, &QDoubleSpinBox::editingFinished, model, apply);
      form->addRow(check);
      form->addRow(word("M&inimum:"), low);
      form->addRow(word("M&aximum:"), high);
    }
    if (form->rowCount() == 0)
      form->addRow(new QLabel(Text::tr("No values yet"), host));
  });
  QObject::connect(model, &GraphModel::valuesChanged, group, [group] { group->later(); });
  QObject::connect(model, &GraphModel::valueAxesChanged, group, [group] { group->later(); });
  QObject::connect(model, &GraphModel::fixedRangesChanged, group, [group] { group->later(); });
  QObject::connect(graph, &GraphWidget::axisUnitsChanged, group, [group] { group->later(); });
  return group;
}

QWidget *reference(GraphModel *model, GraphWidget *graph)
{
  QPointer<GraphWidget> v(graph);
  auto *group = new Group([v, model](QFormLayout *form)
  {
    if (!v)
      return;
    using namespace GraphReference;
    QWidget *host = form->parentWidget();
    
    const GraphWidget *graph = v.data();
    // the line
    auto *box = new QComboBox(host);
    QList<Line> lines;
    auto entry = [&](const QString &text, const Line &l)
    {
      box->addItem(text);
      lines << l;
    };
    entry(Text::tr("Off"), line(Off));
    entry(Text::tr("At 0"), line(Zero));
    entry(Text::tr("Mean of the window"), line(Mean));
    entry(Text::tr("Minimum of the window"), line(Min));
    entry(Text::tr("Maximum of the window"), line(Max));
    for (double a : graph->alarmThresholds())
      entry(word("Alarm threshold %1").arg(graph->levelText(a)), line(Alarm, a));
    const Line now = model->reference();
    if (now.kind == Value)
      entry(word("At %1 (dragged)").arg(graph->levelText(now.value)), now);
    box->setCurrentIndex(qMax(0, int(lines.indexOf(now))));
    QObject::connect(box, &QComboBox::activated, model, [model, lines](int i) { model->setReference(lines.value(i)); });
    form->addRow(Text::tr("Line:"), box);
    // further lines at fixed values
    const QList<double> added = model->referenceLines();
    const QStringList units = graph->axisUnits();
    const QString unit = units.isEmpty() ? QString() : units.first();
    for (int i = 0; i < added.size(); ++i)
    {
      auto *remove = new QToolButton(host);
      remove->setText(QString(QChar(0x2715)));   // ✕
      remove->setAutoRaise(true);
      remove->setToolTip(word("Remove the line at %1").arg(graph->levelText(added.at(i))));
      QObject::connect(remove, &QToolButton::clicked, model, [model, added, i]
      {
        QList<double> rest = added;
        rest.removeAt(i);
        model->setReferenceLines(rest);
      });
      auto *row = new QHBoxLayout;
      row->addWidget(new QLabel(graph->levelText(added.at(i)), host), 1);
      row->addWidget(remove);
      form->addRow(i == 0 ? Text::tr("Lines:") : QString(), row);
    }
    if (added.size() < kMaxLines && graph->leftValue().id >= 0)
    {
      auto *at = number(host, 0, unit);
      auto *add = new QPushButton(Text::tr("Add"), host);
      QObject::connect(add, &QPushButton::clicked, model, [model, added, at] { model->setReferenceLines(added + QList<double>{ at->value() }); });
      auto *row = new QHBoxLayout;
      row->addWidget(at, 1);
      row->addWidget(add);
      form->addRow(added.isEmpty() ? Text::tr("Lines:") : QString(), row);
    }
    auto *crossings = new QCheckBox(Text::tr("Mark the crossings"), host);
    crossings->setChecked(model->crossingsVisible());
    QObject::connect(crossings, &QCheckBox::toggled, model, &GraphModel::setCrossingsVisible);
    form->addRow(crossings);
  });
  QObject::connect(model, &GraphModel::referenceChanged, group, [group] { group->later(); });
  QObject::connect(graph, &GraphWidget::axisUnitsChanged, group, [group] { group->later(); });
  QObject::connect(graph, &GraphWidget::leftValueChanged, group, [group] { group->later(); });
  return group;
}

QWidget *outliers(GraphModel *model, GraphWidget *graph)
{
  QPointer<GraphWidget> v(graph);
  auto *group = new Group([v, model](QFormLayout *form)
  {
    if (!v)
      return;
    using namespace GraphOutliers;
    QWidget *host = form->parentWidget();
    
    const Rule rule = model->outliers();
    const QStringList units = v.data()->axisUnits();
    const QString unit = rule.mode == Jump || rule.mode == Limits ? rule.unit : units.isEmpty() ? QString() : units.first();
    double lo = 0, hi = 1;
    v.data()->axisRange(unit, lo, hi);
    auto *buttons = new QButtonGroup(host);
    auto *shown = new QRadioButton(Text::tr("Show all"), host);
    auto *sigma = new QRadioButton(Text::tr("More than n σ from their neighbours"), host);
    auto *jump = new QRadioButton(Text::tr("Spikes larger than"), host);
    auto *limits = new QRadioButton(Text::tr("Outside limits"), host);
    auto *n = new QDoubleSpinBox(host);
    n->setRange(1, 20);
    n->setDecimals(1);
    n->setPrefix("n = ");
    n->setKeyboardTracking(false);
    n->setValue(rule.mode == Sigma ? rule.a : 3.0);
    auto *x = number(host, rule.mode == Jump ? rule.a : (hi - lo) / 4, unit);
    auto *low = number(host, rule.mode == Limits ? rule.a : lo, unit);
    auto *high = number(host, rule.mode == Limits ? rule.b : hi, unit);
    const std::pair<QRadioButton *, Mode> modes[] = { { shown, Shown }, { sigma, Sigma }, { jump, Jump }, { limits, Limits } };
    for (const auto &[b, m] : modes)
    {
      buttons->addButton(b, int(m));
      b->setChecked(rule.mode == m);
    }
    auto apply = [model, buttons, n, x, low, high, unit]
    {
      switch (Mode(buttons->checkedId()))
      {
        case Shown: model->setOutliers({}); break;
        case Sigma: model->setOutliers({ Sigma, n->value(), 0, QString() }); break;
        case Jump:
          if (x->value() > 0)
            model->setOutliers({ Jump, x->value(), 0, unit });
          break;
        case Limits:
          if (high->value() > low->value())
            model->setOutliers({ Limits, low->value(), high->value(), unit });
          break;
      }
    };
    QObject::connect(buttons, &QButtonGroup::idClicked, model, apply);
    for (QDoubleSpinBox *s : { n, x, low, high })
      QObject::connect(s, &QDoubleSpinBox::editingFinished, model, apply);
    form->addRow(shown);
    form->addRow(sigma);
    form->addRow(QString(), n);
    form->addRow(jump);
    form->addRow(QString(), x);
    form->addRow(limits);
    form->addRow(word("M&inimum:"), low);
    form->addRow(word("M&aximum:"), high);
  });
  QObject::connect(model, &GraphModel::outliersChanged, group, [group] { group->later(); });
  QObject::connect(graph, &GraphWidget::axisUnitsChanged, group, [group] { group->later(); });
  return group;
}
}   // namespace

void GraphDisplayGroups::add(GraphDisplayPanel *panel, GraphModel *model, GraphWidget *graph,
                             const std::function<QString(const ValueRef &)> &valueName)
{
  panel->addGroup(Text::tr("Axes"), axes(model, graph, valueName));
  panel->addGroup(Text::tr("Reference line"), reference(model, graph));
  panel->addGroup(Text::tr("Outliers"), outliers(model, graph));
}
