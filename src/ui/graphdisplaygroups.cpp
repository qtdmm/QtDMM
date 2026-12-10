// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/graphdisplaygroups.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

#include "core/siprefix.h"
#include "ui/decimalpoint.h"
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
  void later()
  {
    if (!m_quiet)
      m_rebuild.start();
  }
  /// @p change to the model from a field of this group: no new build for it,
  /// the fields stay (the focus goes on to the next one - R22-02)
  void quietly(const std::function<void()> &change)
  {
    m_quiet = true;
    change();
    m_quiet = false;
  }
  /// The group of a field on @p host (the form's widget).
  static Group *of(QWidget *host) { return static_cast<Group *>(host); }
  /// Something that follows the axes (a placeholder), run after each picture while shown.
  void addHint(std::function<void()> hint) { m_hints.push_back(std::move(hint)); }
  void followAxes()
  {
    if (isVisible())
      for (const auto &hint : m_hints)
        hint();
  }

protected:
  void showEvent(QShowEvent *event) override
  {
    QWidget::showEvent(event);
    followAxes();   // opened: the axes as they are now
  }

private:
  void build()
  {
    m_hints.clear();
    delete layout();
    // the widgets and what hangs on them besides (a QButtonGroup - R22-03)
    for (QObject *o : findChildren<QObject *>(Qt::FindDirectChildrenOnly))
      delete o;
    auto *form = new QFormLayout(this);
    form->setContentsMargins(14, 2, 2, 6);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    m_fill(form);
  }

  std::function<void(QFormLayout *)> m_fill;
  std::vector<std::function<void()>> m_hints;
  QTimer m_rebuild;
  bool   m_quiet = false;
};

/// A number in @p unit (base unit) with @p decimals after the point (GraphWidget::decimalsFor()).
QDoubleSpinBox *number(QWidget *parent, double value, const QString &unit, int decimals)
{
  auto *s = new QDoubleSpinBox(parent);
  s->setDecimals(decimals);
  s->setRange(-1e12, 1e12);
  s->setSuffix(unit.isEmpty() || unit == GraphWidget::kNoUnit ? QString() : " " + SiPrefix::displayText(unit));
  s->setValue(value);
  s->setKeyboardTracking(false);
  return s;
}

/// A number field that may be empty (an automatic range shows none).
QLineEdit *numberField(QWidget *parent)
{
  auto *e = new QLineEdit(parent);
  e->setValidator(new DecimalValidator(e));
  e->setMinimumWidth(e->fontMetrics().horizontalAdvance(QStringLiteral("-000.0000")));
  return e;
}

QWidget *axes(GraphModel *model, GraphWidget *graph, const std::function<QString(const ValueRef &)> &valueName)
{
  QPointer<GraphWidget> v(graph);
  auto *group = new Group([v, model, valueName](QFormLayout *form)
  {
    if (!v)
      return;
    QWidget *host = form->parentWidget();
    Group *self = Group::of(host);
    // one row per unit: automatic, or fixed between a minimum and a maximum
    const QMap<QString, GraphModel::Range> ranges = model->fixedRanges();
    const QStringList units = v->axisUnits();
    for (const QString &unit : units)
    {
      const bool fixed = ranges.contains(unit);
      double lo = ranges.value(unit).first, hi = ranges.value(unit).second;
      if (!fixed)
        v->axisRange(unit, lo, hi);
      const int decimals = GraphWidget::decimalsFor(hi - lo);
      auto *mode = new QComboBox(host);
      mode->addItem(Text::tr("Auto"));
      mode->addItem(Text::tr("Fixed"));
      mode->setCurrentIndex(fixed ? 1 : 0);
      auto *low = numberField(host);
      auto *high = numberField(host);
      // automatic: empty fields, the axis' range only as a hint - and it
      // follows the axis
      for (auto [field, value] : { std::pair{ low, lo }, std::pair{ high, hi } })
      {
        const QString text = QString::number(value, 'f', decimals);
        if (fixed)
          field->setText(text);
        else
          field->setPlaceholderText(text);
        field->setEnabled(fixed);
      }
      if (!fixed)
        self->addHint([v, unit, low, high]
        {
          double a = 0, b = 0;
          if (!v || !v->axisRange(unit, a, b))
            return;
          const int d = GraphWidget::decimalsFor(b - a);
          low->setPlaceholderText(QString::number(a, 'f', d));
          high->setPlaceholderText(QString::number(b, 'f', d));
        });
      auto apply = [model, unit, mode, low, high]
      {
        if (mode->currentIndex() == 0)
        {
          model->clearFixedRange(unit);
          return;
        }
        bool okLow = false, okHigh = false;
        const double a = DecimalPoint::toDouble(low->text().isEmpty() ? low->placeholderText() : low->text(), &okLow);
        const double b = DecimalPoint::toDouble(high->text().isEmpty() ? high->placeholderText() : high->text(), &okHigh);
        if (okLow && okHigh && b > a)
          model->setFixedRange(unit, a, b);
      };
      QObject::connect(mode, &QComboBox::activated, model, apply);
      for (QLineEdit *field : { low, high })
        QObject::connect(field, &QLineEdit::editingFinished, model, [self, apply] { self->quietly(apply); });
      auto *row = new QHBoxLayout;
      row->setSpacing(4);
      row->addWidget(mode);
      row->addWidget(low, 1);
      row->addWidget(new QLabel(QStringLiteral("…"), host));
      row->addWidget(high, 1);
      form->addRow(QString("[%1]").arg(GraphWidget::unitText(unit)), row);
    }
    // which axis each value is on: only when there is a choice
    const QList<ValueRef> values = model->values();
    if (values.size() > 1 || units.size() > 1)
    {
      const QString places[] = { Text::tr("Left"), Text::tr("Right"), Text::tr("Third") };
      auto *title = new QLabel(Text::tr("Values on the axes"), host);
      QFont bold = title->font();
      bold.setBold(true);
      title->setFont(bold);
      form->addRow(title);
      for (const ValueRef &value : values)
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
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        form->addRow(label, box);
      }
    }
    if (form->rowCount() == 0)
      form->addRow(new QLabel(Text::tr("No values yet"), host));
  });
  QObject::connect(model, &GraphModel::valuesChanged, group, [group] { group->later(); });
  QObject::connect(model, &GraphModel::valueAxesChanged, group, [group] { group->later(); });
  QObject::connect(model, &GraphModel::fixedRangesChanged, group, [group] { group->later(); });
  QObject::connect(graph, &GraphWidget::axisUnitsChanged, group, [group] { group->later(); });
  QObject::connect(graph, &GraphWidget::pictureDrawn, group, [group] { group->followAxes(); });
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
      double lo = 0, hi = 1;
      graph->axisRange(unit, lo, hi);
      auto *at = number(host, 0, unit, GraphWidget::decimalsFor(hi - lo));   // the digits of the axis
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
    Group *self = Group::of(host);
    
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
    const int decimals = GraphWidget::decimalsFor(hi - lo);   // the digits of the axis
    auto *x = number(host, rule.mode == Jump ? rule.a : (hi - lo) / 4, unit, decimals);
    auto *low = number(host, rule.mode == Limits ? rule.a : lo, unit, decimals);
    auto *high = number(host, rule.mode == Limits ? rule.b : hi, unit, decimals);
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
      QObject::connect(s, &QDoubleSpinBox::editingFinished, model, [self, apply] { self->quietly(apply); });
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
