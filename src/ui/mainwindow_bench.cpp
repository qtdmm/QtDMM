// Copyright (c) 2001 Matthias Toussaint
// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// MainWindow: the bench (workspace) and the project - restore, store, open, close.

#include "ui/mainwindow.h"
#include "ui/mainwindow_p.h"

#include "core/alarm.h"
#include "core/devicelibrary.h"
#include "core/photostore.h"
#include "core/powersupply.h"
#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/sampletypes.h"
#include "core/settings.h"
#include "core/workspacefile.h"
#include "device/devicetype.h"
#include "recording/readingsmodel.h"
#include "recording/recordingfile.h"
#include "recording/recordingstore.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/profiles.h"
#include "ui/designs.h"
#include "ui/devicesidebar.h"
#include "ui/dialogs/exportdlg.h"
#include "ui/dialogs/limitdlg.h"
#include "ui/dialogs/sourcesdlg.h"
#include "ui/dialogs/workspacedlg.h"
#include "ui/frontpanel.h"
#include "ui/graphdisplaygroups.h"
#include "ui/graphmodel.h"
#include "ui/graphview.h"
#include "ui/heatmapview.h"
#include "ui/histogramview.h"
#include "ui/instancewidget.h"
#include "ui/labplot.h"
#include "ui/mdiarranger.h"
#include "ui/meterview.h"
#include "ui/outputguard.h"
#include "ui/plaintext.h"
#include "ui/poincareview.h"
#include "ui/settings/alarmprefs.h"
#include "ui/settings/graphprefs.h"
#include "ui/settings/settingsdialog.h"
#include "ui/valuemenu.h"
#include "ui/views/basketwidget.h"
#include "ui/views/colormap.h"
#include "ui/views/graphautofill.h"
#include "ui/views/heatmapplot.h"
#include "ui/views/lcdwidget.h"
#include "ui/views/readingswidget.h"
#include "ui/xyview.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QMdiSubWindow>
#include <QMenu>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QtGui>
#include <QtWidgets>

#include <algorithm>
#include <memory>

// the project's window shown: kept with the window, not in a bench file
static const char *kBasketKey = "Windows/basket";

namespace
{
/// What the workspace keeps of @p panel's keys folded away; invalid: not chosen.
QVariant foldedKey(const FrontPanel *panel)
{
  const std::optional<bool> folded = panel->foldChosen();
  return folded ? QVariant(*folded) : QVariant();
}
}   // namespace

QString MainWindow::projectTip() const
{
  return tr("Show or hide the project's window; without a project: a new one. The arrow: new, open, the last ones");
}

// Which windows are shown, the mode and - in Free mode - where
// they are. The display's visibility is the old Display/show key.
void MainWindow::restoreWindows()
{
  Settings *cfg = m_wid->settings();
  applyWorkspace([cfg](const QString &key, const QVariant &def) -> QVariant
  {
    if (def.typeId() == QMetaType::Bool)
      return cfg->getBool(key, def.toBool());
    return cfg->getString(key, def.toString());
  });
  m_startDisplay = m_displayAction->isChecked();
}

bool MainWindow::autoSaveBench() const
{
  return m_wid->settings()->getBool("Windows/auto-save", true);
}

void MainWindow::saveWindows(bool always)
{
  Settings *cfg = m_wid->settings();
  // without auto-save the layout stays as last saved (or loaded)
  if (!always && !autoSaveBench())
    return;
  storeWorkspace([cfg](const QString &key, const QVariant &value)
  {
    if (!value.isValid())
      cfg->remove(key);   // not chosen: none from before either
    else if (value.typeId() == QMetaType::Bool)
      cfg->setBool(key, value.toBool());
    else
      cfg->setString(key, value.toString());
  });
  cfg->setBool("Windows/user-sized", m_userSized);
  // the rack of 27.1's first logic nodes is gone: their front panels took over
  for (const char *key : { "Windows/rack-order", "Windows/rack-geometry", "Windows/rack-open" })
    cfg->remove(key);
  // the front panels of devices no longer connected: their keys go
  // (an id may have '-' in it: those kept are compared whole)
  const QStringList open = cfg->getString("Windows/open-devices").split(' ', Qt::SkipEmptyParts);
  auto kept = [&open](const QString &key)
  {
    return std::any_of(open.cbegin(), open.cend(), [&key](const QString &id)
    { return key.startsWith("Windows/panel-" + id + '-') || key.startsWith("Windows/panel-" + id + '.')
             || key == "Windows/geometry-panel-" + id || key.startsWith("Windows/geometry-panel-" + id + '.'); });
  };
  for (const QString &key : cfg->keysIn("Windows"))
    if ((key.startsWith(QLatin1String("Windows/panel-")) || key.startsWith(QLatin1String("Windows/geometry-panel-")))
        && !kept(key))
      cfg->remove(key);
}

void MainWindow::applyWorkspace(const WorkspaceGet &get)
{
  setDesign(Designs::fromName(get("Windows/design", QString("dark-metal")).toString()));
  m_restoring = true;
  const QString arrange = get("Windows/arrange", QString("top")).toString();
  const bool free = arrange == "free";
  const MdiArranger::Mode mode = free ? MdiArranger::Free : arrange == "left" ? MdiArranger::DisplaysOnLeft
                                 : arrange == "fixed" ? MdiArranger::Fixed : MdiArranger::DisplaysOnTop;
  // Fixed gets its tree first: switching to it from Free would derive one
  // from the positions
  if (mode == MdiArranger::Fixed)
    m_arranger->setMode(MdiArranger::DisplaysOnTop);
  m_arranger->setMode(mode);
  // the layout the user made (dividers, swaps); none or a broken one: the rule
  // the meters the workspace had connected, with their panels: opened now,
  // at the start a second later (openPending()); the window's meter before
  // 26.4 first, its values by an empty source
  m_pendingOpen = get("Windows/open-devices", QString()).toString().split(' ', Qt::SkipEmptyParts);
  const QString old = std::exchange(m_oldDevice, QString());
  if (!old.isEmpty() && !m_pendingOpen.contains(old))
    m_pendingOpen.prepend(old);
  auto valueOf = [old](const QString &text)
  {
    const ValueRef v = ValueRef::fromString(text);
    return v.source.isEmpty() && !old.isEmpty() ? ValueRef(v.id, "device:" + old) : v;
  };
  for (const QString &id : std::as_const(m_pendingOpen))
  {
    const QString key = "Windows/panel-" + id;
    PanelState state;
    state.value = ValueRef::fromString(get(key + "-value", QString("0")).toString());
    if (const QString folded = get(key + "-folded", QString()).toString(); !folded.isEmpty())
      state.folded = QVariant(folded).toBool();
    const QString small = get(key + "-secondary-values", QStringLiteral("-")).toString();
    if (small != QLatin1String("-"))
    {
      state.secondaries = QList<int>();
      for (const QString &v : small.split(' ', Qt::SkipEmptyParts))
        state.secondaries->append(v.toInt());
    }
    state.shown = get(key + "-shown", true).toBool();
    if (const QString lcd = get(key + "-lcd", QString()).toString(); !lcd.isEmpty())
      state.lcdVariant = LcdWidget::lcdVariantFromName(lcd);
    state.geometry = get("Windows/geometry-panel-" + id, QString()).toString();
    if (QMdiSubWindow *win = m_panelWins.value("device:" + id))
      applyPanelState(win, state);
    else
      m_panelStates.insert(id, state);
    // the windows of an "x in 1" device's further functions
    for (const QString &fn : get(key + "-functions", QString()).toString().split(' ', Qt::SkipEmptyParts))
    {
      const QString fkey = key + '.' + fn;
      PanelState f;
      f.value = ValueRef::fromString(get(fkey + "-value", QString("0")).toString());
      if (const QString folded = get(fkey + "-folded", QString()).toString(); !folded.isEmpty())
        f.folded = QVariant(folded).toBool();
      f.shown = get(fkey + "-shown", true).toBool();
      if (const QString lcd = get(fkey + "-lcd", QString()).toString(); !lcd.isEmpty())
        f.lcdVariant = LcdWidget::lcdVariantFromName(lcd);
      f.geometry = get("Windows/geometry-panel-" + id + '.' + fn, QString()).toString();
      QMdiSubWindow *fwin = nullptr;
      for (QMdiSubWindow *w : m_functionWins.values("device:" + id))
        if (w->objectName() == "panel-" + id + '.' + fn)
          fwin = w;
      if (fwin)
        applyPanelState(fwin, f);
      else
        m_panelStates.insert(id + '.' + fn, f);
    }
  }
  // the analog meters: the first one's style ("" for the settings'), the
  // ones added ("2 3") with their values and styles; before the layout,
  // which names their windows
  const auto styleOf = [](const QVariant &v) { return v.toString().isEmpty() ? -1 : v.toInt(); };
  meterViewOf(m_meterWin)->setStyle(styleOf(get("Windows/meter-style", QString())));
  for (QMdiSubWindow *w : QList<QMdiSubWindow *>(m_added))
    removeAddedWindow(w);
  for (const QString &number : get("Windows/meters", QString()).toString().split(' ', Qt::SkipEmptyParts))
  {
    const QString key = "Windows/meter-" + number;
    QMdiSubWindow *win = addViewWindow(Added::Meter, valueOf(get(key + "-value", QString()).toString()), number.toInt());
    meterViewOf(win)->setStyle(styleOf(get(key + "-style", QString())));
    win->show();
  }
  // the graphs' settings below (applyGraphState())
  for (const QString &number : get("Windows/graphs", QString()).toString().split(' ', Qt::SkipEmptyParts))
    addViewWindow(Added::Graph, ValueRef(), number.toInt())->setVisible(get("Windows/graph-" + number + "-shown", true).toBool());
  for (const QString &number : get("Windows/poincares", QString()).toString().split(' ', Qt::SkipEmptyParts))
    addViewWindow(Added::Poincare, valueOf(get("Windows/poincare-" + number + "-value", QString()).toString()),
                  number.toInt())->show();
  for (const QString &number : get("Windows/histograms", QString()).toString().split(' ', Qt::SkipEmptyParts))
    addViewWindow(Added::Histogram, valueOf(get("Windows/histogram-" + number + "-value", QString()).toString()),
                  number.toInt())->show();
  for (const QString &number : get("Windows/xys", QString()).toString().split(' ', Qt::SkipEmptyParts))
  {
    QMdiSubWindow *win = addViewWindow(Added::XY, ValueRef(), number.toInt());
    XYView *view = xyViewOf(win);
    view->setValues(valueOf(get("Windows/xy-" + number + "-0", QString()).toString()),
                    valueOf(get("Windows/xy-" + number + "-1", QString()).toString()));
    win->show();
  }
  for (const QString &number : get("Windows/heatmaps", QString()).toString().split(' ', Qt::SkipEmptyParts))
  {
    QMdiSubWindow *win = addViewWindow(Added::Heatmap, ValueRef(), number.toInt());
    HeatmapView *view = heatmapViewOf(win);
    view->setValues(valueOf(get("Windows/heatmap-" + number + "-0", QString()).toString()),
                    valueOf(get("Windows/heatmap-" + number + "-1", QString()).toString()),
                    valueOf(get("Windows/heatmap-" + number + "-2", QString()).toString()));
    view->plot()->setColorScheme(ColorMap::fromKey(get("Windows/heatmap-" + number + "-scheme", QString()).toString()));
    win->show();
  }
  const QString layout = get("Windows/layout", QString()).toString();
  if (!m_arranger->setLayoutText(layout))
  {
    m_arranger->setLayoutText(QString());   // a broken one: the rule
    // or one naming panels not there yet
    if (!m_pendingOpen.isEmpty())
      m_pendingLayout = layout;
  }
  m_arranger->setTitleBarsHidden(get("Windows/title-bars-hidden", !free).toBool());
  m_toolbars->setChecked(get("Windows/toolbar-hidden", false).toBool());
  if (free)
  {
    // the front panels too: arrangeNow() below moves those already open
    // (a workspace loaded with its meters connected)
    auto windows = [this]
    {
      return meterWindows() + poincareWindows() + xyWindows() + histogramWindows() + heatmapWindows() + graphWindows()
             + QList<QMdiSubWindow *>{ m_readingsWin } + panelWindows();
    };
    QMap<QString, QString> geometry;
    for (QMdiSubWindow *w : windows())
      geometry[w->objectName()] = get("Windows/geometry-" + w->objectName(), QString()).toString();
    for (const QString &id : std::as_const(m_pendingOpen))
      geometry["panel-" + id] = get("Windows/geometry-panel-" + id, QString()).toString();
    // once the window is shown and the area has its size: the automatic
    // layout for a start, then the stored positions on top of it
    QTimer::singleShot(0, this, [this, geometry, windows]
    {
      m_arranger->arrangeNow();
      for (QMdiSubWindow *w : windows())
      {
        const QStringList g = geometry.value(w->objectName()).split(' ');
        if (g.size() == 4)
          w->setGeometry(g[0].toInt(), g[1].toInt(), g[2].toInt(), g[3].toInt());
      }
    });
  }
  m_displayAction->setChecked(get("Display/show", true).toBool());
  // first use: the front panel only, the needle meter when asked for
  // (progressive disclosure, Sarah 29.11.)
  m_meterAction->setChecked(get("Windows/meter", false).toBool());
  action_Graph->setChecked(get("MainWindow/show-graph", false).toBool());   // a fresh start is a compact instrument
  m_readingsAction->setChecked(get("Windows/readings", false).toBool());
  m_poincareAction->setChecked(get("Windows/poincare", false).toBool());
  m_xyAction->setChecked(get("Windows/xy", false).toBool());
  m_resultsAction->setChecked(get("Windows/results", false).toBool());
  m_histogramAction->setChecked(get("Windows/histogram", false).toBool());
  m_heatmapAction->setChecked(get("Windows/heatmap", false).toBool());
  m_basketAction->setChecked(get(kBasketKey, false).toBool());
  // "1@device:ab12cd34" (ValueRef)
  meterViewOf(m_meterWin)->setValue(valueOf(get("Windows/meter-value", 0).toString()));
  poincareViewOf(m_poincareWin)->setValue(valueOf(get("Windows/poincare-value", 0).toString()));
  xyViewOf(m_xyWin)->setValues(valueOf(get("Windows/xy-x", QString()).toString()),
                               valueOf(get("Windows/xy-y", QString()).toString()));
  histogramViewOf(m_histogramWin)->setValue(valueOf(get("Windows/histogram-value", QString()).toString()));
  heatmapViewOf(m_heatmapWin)->setValues(valueOf(get("Windows/heatmap-x", QString()).toString()),
                                         valueOf(get("Windows/heatmap-y", QString()).toString()),
                                         valueOf(get("Windows/heatmap-z", QString()).toString()));
  heatmapViewOf(m_heatmapWin)->plot()->setColorScheme(ColorMap::fromKey(get("Windows/heatmap-scheme", QString()).toString()));
  for (QMdiSubWindow *win : graphWindows())
    applyGraphState(graphViewOf(win), get, valueOf);
  // the values the readings table leaves out, "1 2", another meter's
  // "1@device:ab12cd34"; none at first. The other meters in it, by source
  {
    const QStringList hidden = get("Windows/table-hidden-values", QString()).toString().split(' ', Qt::SkipEmptyParts);
    ReadingsModel *log = m_readings->log();
    for (const ValueRef &v : log->hiddenValues())
      log->setValueHidden(v, false);
    for (const QString &text : hidden)
      log->setValueHidden(valueOf(text), true);
    // the meters in it; none: all connected. Before 26.4 the window's always
    // and the others apart (table-sources)
    const QString devices = get("Windows/table-devices", QStringLiteral("-")).toString();
    if (devices != QLatin1String("-"))
      m_tableMeters = devices.split(' ', Qt::SkipEmptyParts);
    else
    {
      m_tableMeters = get("Windows/table-sources", QString()).toString().split(' ', Qt::SkipEmptyParts);
      if (!m_tableMeters.isEmpty() && !old.isEmpty())
        m_tableMeters.prepend("device:" + old);
    }
    applyTableSources();
  }
  // an unchecked action did not toggle: hide its window explicitly
  for (QAction *a : { m_meterAction, action_Graph, m_readingsAction, m_poincareAction, m_xyAction, m_histogramAction,
                      m_heatmapAction, m_resultsAction, m_basketAction })
    qobject_cast<QWidget *>(a->property("window").value<QObject *>())->setVisible(a->isChecked());
  if (!m_displayAction->isChecked())
    for (QMdiSubWindow *win : panelWindows())
      win->hide();
  m_restoring = false;
  syncArrangeActions();
  m_arranger->arrange();
  // locked last, once the windows and bars of the start are in place
  const bool locked = get("Windows/layout-locked", false).toBool();
  QTimer::singleShot(0, this, [this, locked]
  {
    const bool was = m_arranger->locked();
    setLayoutLocked(locked);
    if (locked && !was)
      showLockHint();
  });
}

void MainWindow::applyGraphState(GraphView *view, const WorkspaceGet &get,
                                 const std::function<ValueRef(const QString &)> &valueOf)
{
  GraphModel *model = view->model();
  const QString key = "Windows/" + view->key();
  // what is missing keeps its default; without a window of its own the settings'
  model->readSettings([&get](const QString &k, const QVariant &def) { return get(k, def); }, key);
  if (get(key + "-window", 0).toInt() <= 0)
    model->setWindowSeconds(m_wid->settingsDialog()->graphPage()->windowSeconds());
  // the values and their axes through valueOf(): before 26.4 the window's
  // meter by its id alone ("1", "1:right"), the main value apart
  QList<ValueRef> values;
  const QString list = get(key + "-values", QStringLiteral("-")).toString();
  if (list != QLatin1String("-"))
    for (const QString &text : list.split(' ', Qt::SkipEmptyParts))
      values << valueOf(text);
  else if (view == graphViewOf(m_graphWin))
  {
    if (get("Windows/graph-main-shown", true).toBool())
      values << valueOf("0");
    for (const QString &text : get("Windows/graph-shown-values", QString()).toString().split(' ', Qt::SkipEmptyParts))
      values << valueOf(text);
  }
  // a file from before 26.4 names no meter: its values are those of a meter
  // connected. Without any they are none: the first meter connected takes
  // the empty graph
  auto own = [this, &list](ValueRef v)
  {
    if (list == QLatin1String("-") && v.source.isEmpty() && !m_session->controllers().isEmpty())
      v.source = m_session->controllers().first()->source();
    return v;
  };
  QHash<ValueRef, int> axes;
  for (const QString &entry : get(key + "-value-axes", QString()).toString().split(' ', Qt::SkipEmptyParts))
  {
    const qsizetype colon = entry.lastIndexOf(':');
    const QString side = colon < 0 ? QString() : entry.mid(colon + 1);
    const int axis = side == "left" ? 0 : side == "right" ? 1 : side == "third" ? 2
                   : side.startsWith("axis") ? side.mid(4).toInt() - 1 : GraphModel::kAxisAuto;
    if (const ValueRef v = own(valueOf(entry.left(colon))); colon > 0 && !v.source.isEmpty() && axis >= 0)
      axes.insert(v, axis);
  }
  for (ValueRef &v : values)
    v = own(v);
  values.removeIf([](const ValueRef &v) { return v.source.isEmpty(); });
  for (const ValueRef &v : model->valueAxes().keys())
    model->setValueAxis(v, GraphModel::kAxisAuto);
  for (auto it = axes.cbegin(); it != axes.cend(); ++it)
    model->setValueAxis(it.key(), it.value());
  model->setValues(values);
}

void MainWindow::storeWorkspace(const WorkspaceSet &set)
{
  static const char *const modes[] = { "top", "left", "fixed", "free" };
  set("Windows/arrange", QString(modes[m_arranger->mode()]));
  set("Windows/layout", m_arranger->layoutText());
  set("Windows/title-bars-hidden", m_arranger->titleBarsHidden());
  set("Windows/toolbar-hidden", m_toolbars->isChecked());
  set("Windows/layout-locked", m_arranger->locked() || m_lockedAtQuit);
  set("Windows/design", Designs::name(Designs::current()));
  if (m_arranger->mode() == MdiArranger::Free)
    for (QMdiSubWindow *w : meterWindows() + poincareWindows() + xyWindows() + histogramWindows() + heatmapWindows() + graphWindows() + QList<QMdiSubWindow *>{ m_readingsWin }
                            + panelWindows())
    {
      const QRect g = w->geometry();
      set("Windows/geometry-" + w->objectName(),
          QString("%1 %2 %3 %4").arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()));
    }
  QStringList open;
  // in the order they were opened (the map's is the ids'): the next start
  // opens them so again
  QList<QMdiSubWindow *> wins;
  for (const MeterController *ctl : m_session->controllers())
    if (QMdiSubWindow *win = m_panelWins.value(ctl->source()))
      wins << win;
  for (QMdiSubWindow *win : std::as_const(m_panelWins))
    if (!wins.contains(win))
      wins << win;
  for (QMdiSubWindow *win : std::as_const(wins))
  {
    const QString id = win->objectName().mid(QStringLiteral("panel-").size());
    const QString key = "Windows/panel-" + id;
    open << id;
    set(key + "-value", ValueRef(panelOf(win)->value().id).toString());
    set(key + "-folded", foldedKey(panelOf(win)));
    if (panelOf(win)->secondariesChosen())
    {
      QStringList small;
      for (int v : panelOf(win)->secondaries())
        small << QString::number(v);
      set(key + "-secondary-values", small.join(' '));
    }
    set(key + "-shown", !win->isHidden());
    // its own LCD colours, none: the settings'
    const QString source = "device:" + id;
    set(key + "-lcd", m_panelLcd.contains(source)
                        ? LcdWidget::lcdVariantName(static_cast<LcdWidget::LcdVariant>(m_panelLcd.value(source)))
                        : QString());
    // an "x in 1" device's further functions: their windows
    QStringList functions;
    for (QMdiSubWindow *f : m_functionWins.values(source))
    {
      const QString fn = f->objectName().section('.', -1);
      const QString fkey = key + '.' + fn;
      functions.prepend(fn);
      set(fkey + "-value", ValueRef(panelOf(f)->value().id).toString());
      set(fkey + "-folded", foldedKey(panelOf(f)));
      set(fkey + "-shown", !f->isHidden());
      const QString lcd = lcdKey(f);
      set(fkey + "-lcd", m_panelLcd.contains(lcd)
                           ? LcdWidget::lcdVariantName(static_cast<LcdWidget::LcdVariant>(m_panelLcd.value(lcd)))
                           : QString());
    }
    if (!functions.isEmpty())
      set(key + "-functions", functions.join(' '));
  }
  set("Windows/open-devices", open.join(' '));
  set("Display/show", m_displayAction->isChecked());
  set("Windows/meter", m_meterAction->isChecked());
  set("Windows/readings", m_readingsAction->isChecked());
  set("Windows/poincare", m_poincareAction->isChecked());
  set("Windows/xy", m_xyAction->isChecked());
  set("Windows/results", m_resultsAction->isChecked());
  set("Windows/histogram", m_histogramAction->isChecked());
  set("Windows/heatmap", m_heatmapAction->isChecked());
  set(kBasketKey, m_basketAction->isChecked());
  set("MainWindow/show-graph", action_Graph->isChecked());
  set("Windows/meter-value", meterViewOf(m_meterWin)->value().toString());
  const auto styleText = [](int style) { return style < 0 ? QString() : QString::number(style); };
  set("Windows/meter-style", styleText(meterViewOf(m_meterWin)->style()));
  QStringList meters;
  for (QMdiSubWindow *w : meterWindows().mid(1))
  {
    const QString number = w->objectName().section('-', 1);
    meters << number;
    set("Windows/meter-" + number + "-value", meterViewOf(w)->value().toString());
    set("Windows/meter-" + number + "-style", styleText(meterViewOf(w)->style()));
  }
  set("Windows/meters", meters.join(' '));
  set("Windows/poincare-value", poincareViewOf(m_poincareWin)->value().toString());
  set("Windows/xy-x", xyViewOf(m_xyWin)->xValue().toString());
  set("Windows/xy-y", xyViewOf(m_xyWin)->yValue().toString());
  set("Windows/histogram-value", histogramViewOf(m_histogramWin)->value().toString());
  set("Windows/heatmap-x", heatmapViewOf(m_heatmapWin)->value(0).toString());
  set("Windows/heatmap-y", heatmapViewOf(m_heatmapWin)->value(1).toString());
  set("Windows/heatmap-z", heatmapViewOf(m_heatmapWin)->value(2).toString());
  set("Windows/heatmap-scheme", ColorMap::key(heatmapViewOf(m_heatmapWin)->plot()->colorScheme()));
  QStringList plots;
  for (QMdiSubWindow *w : poincareWindows().mid(1))
  {
    const QString number = w->objectName().section('-', 1);
    plots << number;
    set("Windows/poincare-" + number + "-value", poincareViewOf(w)->value().toString());
  }
  set("Windows/poincares", plots.join(' '));
  QStringList xys;
  for (QMdiSubWindow *w : xyWindows().mid(1))
  {
    const QString number = w->objectName().section('-', 1);
    xys << number;
    XYView *view = xyViewOf(w);
    set("Windows/xy-" + number + "-0", view->xValue().toString());
    set("Windows/xy-" + number + "-1", view->yValue().toString());
  }
  set("Windows/xys", xys.join(' '));
  QStringList histograms;
  for (QMdiSubWindow *w : histogramWindows().mid(1))
  {
    const QString number = w->objectName().section('-', 1);
    histograms << number;
    set("Windows/histogram-" + number + "-value", histogramViewOf(w)->value().toString());
  }
  set("Windows/histograms", histograms.join(' '));
  QStringList heatmaps;
  for (QMdiSubWindow *w : heatmapWindows().mid(1))
  {
    const QString number = w->objectName().section('-', 1);
    heatmaps << number;
    HeatmapView *view = heatmapViewOf(w);
    for (int axis = 0; axis < 3; ++axis)
      set("Windows/heatmap-" + number + "-" + QString::number(axis), view->value(axis).toString());
    set("Windows/heatmap-" + number + "-scheme", ColorMap::key(view->plot()->colorScheme()));
  }
  set("Windows/heatmaps", heatmaps.join(' '));
  QStringList graphs;
  for (QMdiSubWindow *w : graphWindows())
  {
    graphViewOf(w)->model()->writeSettings([&set](const QString &k, const QVariant &v) { set(k, v); },
                                            "Windows/" + w->objectName());
    if (w != m_graphWin)
    {
      graphs << w->objectName().section('-', 1);
      set("Windows/" + w->objectName() + "-shown", !w->isHidden());
    }
  }
  set("Windows/graphs", graphs.join(' '));
  QStringList tableHidden;
  for (const ValueRef &v : m_readings->log()->hiddenValues())
    tableHidden << v.toString();
  tableHidden.sort();
  set("Windows/table-hidden-values", tableHidden.join(' '));
  set("Windows/table-devices", m_tableMeters.join(' '));
}

void MainWindow::saveWorkspace(bool chooseFile)
{
  Settings *cfg = m_wid->settings();
  // the default project deleted meanwhile: there again, empty
  if (ProjectFolder::isDefault(m_basket->folder()))
    BasketWidget::ensureDefaultProject();
  // the picture: the windows as they stand
  const QPixmap shot = m_mdi->grab().scaledToWidth(480, Qt::SmoothTransformation);
  const QString currentName = m_workspaceName;
  const QString currentFile = m_workspaceFile;
  WorkspaceDlg dlg(currentName, m_workspaceDescription, shot, this, chooseFile,
                   projectShown() && !m_basket->folder().isEmpty() ? BasketWidget::projectName(m_basket->folder())
                                                                   : QString());
  if (dlg.exec() != QDialog::Accepted)
    return;
  // a project basket open: the bench goes into it
  const QString dir = !m_basket->folder().isEmpty()
                        ? m_basket->folder()
                        : cfg->getString("Windows/workspace-dir",
                                         QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
  // the file of the workspace in use, else one named after it
  QString base = dlg.name();
  base.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  const QString proposal = !currentFile.isEmpty() && (dlg.name() == currentName || base.isEmpty())
                             ? currentFile
                             : QDir(dir).filePath((base.isEmpty() ? QString("untitled") : base) + "." + kWorkspaceSuffix);
  // a bench of the project stays where it is; one loaded from elsewhere goes
  // into the project all the same, among its benches
  const QString project = m_basket->folder();
  const bool ofProject = proposal == currentFile && !project.isEmpty()
                         && BasketWidget::projectOf(currentFile, project) == project;
  const ProjectFolder::Proposal where(proposal, ofProject ? ProjectFolder::Root : ProjectFolder::Benches);
  QString file;
  if (chooseFile)
    file = QFileDialog::getSaveFileName(this, tr("Save bench"), ofProject ? currentFile : where.path(),
                                        tr("QtDMM bench (*.%1)").arg(kWorkspaceSuffix));
  else if (ofProject)
    file = currentFile;
  else
  {
    // one dialog only: the name's file, another one there taken: "Name 2"
    file = where.path();
    QDir().mkpath(QFileInfo(file).absolutePath());
    const QFileInfo fi(file);
    for (int n = 2; QFileInfo::exists(file) && file != currentFile; ++n)
      file = fi.dir().filePath(QString("%1 %2.%3").arg(fi.completeBaseName()).arg(n).arg(kWorkspaceSuffix));
  }
  if (file.isEmpty())
    return;
  if (QFileInfo(file).suffix().isEmpty())
    file += QString(".") + kWorkspaceSuffix;
  writeWorkspace(file, dlg.name().isEmpty() ? QFileInfo(file).completeBaseName() : dlg.name(), dlg.description());
}

void MainWindow::saveBench()
{
  // [E 25.11.] into the open project only: a file outside it asks where
  const QString project = m_basket->folder();
  if (m_workspaceFile.isEmpty() || (!project.isEmpty() && BasketWidget::projectOf(m_workspaceFile, project) != project))
    saveWorkspace(false);
  else
    writeWorkspace(m_workspaceFile, m_workspaceName.isEmpty() ? QFileInfo(m_workspaceFile).completeBaseName() : m_workspaceName,
                   m_workspaceDescription);
}

bool MainWindow::writeWorkspace(const QString &file, const QString &name, const QString &description)
{
  // the picture: the windows as they stand
  const QPixmap shot = m_mdi->grab().scaledToWidth(480, Qt::SmoothTransformation);
  WorkspaceFile ws;
  ws.name = name;
  ws.description = description;
  ws.width = width();
  ws.height = height();
  // saved again in place: an import keeps where it came from
  if (QFileInfo::exists(file))
    if (const std::optional<WorkspaceFile> old = WorkspaceFile::read(file))
      ws.importedFrom = old->importedFrom;
  storeWorkspace([&ws](const QString &key, const QVariant &value) { if (value.isValid()) ws.keys.insert(key, value); });
  ws.keys.remove(kBasketKey);   // the project's window: the window's, not the bench's
  // the devices as My devices has them: a copy goes with the file
  const DeviceLibrary *lib = m_wid->devices();
  for (const QString &id : ws.keys.value("Windows/open-devices").toString().split(' '))
    if (const std::optional<MyDevice> d = lib->find(id))
      ws.devices << *d;
  // JPEG: a screenshot of gradients takes a fifth of a PNG's room
  QBuffer jpeg(&ws.thumbnail);
  jpeg.open(QIODevice::WriteOnly);
  shot.save(&jpeg, "JPG", 80);
  QString error;
  if (!ws.write(file, &error))
  {
    QMessageBox::warning(this, tr("QtDMM: Save bench"), plainText(tr("Could not write %1.").arg(QDir::toNativeSeparators(file))));
    return false;
  }
  m_wid->settings()->setString("Windows/workspace-dir", QFileInfo(file).absolutePath());
  recentWorkspaces().add(file);
  setCurrentWorkspace(file);
  updateRecentWorkspaces();
  // the name, the project once there is more than one; the path in the tooltip
  const QString project = BasketWidget::projectOf(file, m_basket->folder());
  Q_EMIT m_wid->error((projectShown() && !project.isEmpty()
                         ? tr("Bench \u201c%1\u201d saved in the project \u201c%2\u201d").arg(m_workspaceName, BasketWidget::projectName(project))
                         : tr("Bench \u201c%1\u201d saved").arg(m_workspaceName))
                      + '\n' + QDir::toNativeSeparators(file));
  return true;
}

QMap<QString, QString> MainWindow::benchState(const QVariantMap &keys, const QList<MyDevice> &devices)
{
  QMap<QString, QString> state;
  for (auto it = keys.cbegin(); it != keys.cend(); ++it)
    if (it.key() != QLatin1String(kBasketKey))   // no part of a bench
      state.insert(it.key(), it.value().toString());
  // the devices come in as they connect: their order is none
  QStringList open = state.value("Windows/open-devices").split(' ', Qt::SkipEmptyParts);
  open.sort();
  state.insert("Windows/open-devices", open.join(' '));
  for (const MyDevice &d : devices)
  {
    const QString prefix = "device/" + d.id + "/";
    state.insert(prefix + "name", d.name);
    for (auto it = d.keys.cbegin(); it != d.keys.cend(); ++it)
    {
      QString value = it.value().toString();
      // a supply's setpoints and its HOLD change while it runs: no change
      if (it.key() == QLatin1String("Node/json"))
        if (const std::unique_ptr<LogicNode> node = LogicNode::fromJsonText(value))
          value = node->setUpText();
      state.insert(prefix + it.key(), value);
    }
  }
  return state;
}

void MainWindow::updateBenchChanged()
{
  // devices still to open (at the start, after loading): not there yet is no change
  if (!m_pendingOpen.isEmpty() || !m_pendingLayout.isEmpty())
    return;
  bool changed = false;
  if (!m_benchSaved.isEmpty() || m_benchBaseline)
  {
    QVariantMap keys;
    storeWorkspace([&keys](const QString &key, const QVariant &value) { if (value.isValid()) keys.insert(key, value); });
    QList<MyDevice> devices;
    for (const QString &id : keys.value("Windows/open-devices").toString().split(' ', Qt::SkipEmptyParts))
      if (const std::optional<MyDevice> d = m_wid->devices()->find(id))
        devices << *d;
    const QMap<QString, QString> now = benchState(keys, devices);
    // a new bench: as it stands now is unchanged
    if (std::exchange(m_benchBaseline, false))
      m_benchSaved = now;
    // what the file has: a key it lacks (a file from before the key) is no change
    for (auto it = m_benchSaved.cbegin(); it != m_benchSaved.cend() && !changed; ++it)
      changed = now.value(it.key()) != it.value();
  }
  if (changed == m_benchChanged)
    return;
  m_benchChanged = changed;
  m_sidebar->setBenchChanged(changed);
}

bool MainWindow::saveBenchAtExit()
{
  updateBenchChanged();
  // the default bench (no file) is kept by saveWindows()
  if (m_workspaceFile.isEmpty() || !m_benchChanged)
    return true;
  if (!autoSaveBench())
    return false;
  // into its own file, also one of another project (Only open): no dialog
  // at exit, no copy in the open project [E 29.11.]
  writeWorkspace(m_workspaceFile, m_workspaceName.isEmpty() ? QFileInfo(m_workspaceFile).completeBaseName() : m_workspaceName,
                 m_workspaceDescription);
  return !m_benchChanged;
}

bool MainWindow::leaveBench(const QString &title, const QStringList &unsaved, const QString &discard,
                            const QString &moveInto, bool *moved, const QString &project)
{
  updateBenchChanged();
  // a bench never saved nor loaded, built by hand: asked once it has a
  // device [E 25.11.]; the empty one at the start goes without a question
  bool neverSaved = m_workspaceFile.isEmpty() && !m_benchNew && !m_session->controllers().isEmpty();
  bool changed = m_benchChanged;
  // at exit [E 29.11.]: the default bench (no file) is kept silently by
  // saveWindows(); a named one is saved when "Save the bench on exit" is on,
  // asked about only when it is off
  if (m_quitting)
  {
    neverSaved = false;
    changed = !saveBenchAtExit();
  }
  const bool bench = changed || neverSaved;
  const QStringList recordings = m_wid->alertsUnsavedData() ? unsaved : QStringList();
  const bool move = !moveInto.isEmpty();
  if (!bench && recordings.isEmpty() && !move)
    return true;
  QStringList text;
  // [E 25.11.] moving along first, then what becomes of the bench when not
  if (move)
    text << (project.isEmpty() ? tr("Move the bench \u201c%1\u201d into the new project?").arg(moveInto)
                               : tr("Move the bench \u201c%1\u201d into \u201c%2\u201d?").arg(moveInto, project))
              .toHtmlEscaped();
  if (neverSaved)
    text << tr("The bench has not been saved yet. Save it?");
  else if (bench)
    text << (m_benchNew || m_workspaceName.isEmpty()
               ? tr("The new bench has been changed. Save it?")
               : tr("The bench \u201c%1\u201d has been changed. Save it?").arg(m_workspaceName).toHtmlEscaped());
  if (!recordings.isEmpty())
    text << tr("Not saved: the recording of %1. It is lost unless exported.").arg(recordings.join(", ")).toHtmlEscaped();
  QMessageBox question(QMessageBox::Question, title, "<p>" + text.join("</p><p>") + "</p>",
                       QMessageBox::Cancel, this);
  question.setEscapeButton(QMessageBox::Cancel);
  QPushButton *moveButton = move ? question.addButton(tr("&Move"), QMessageBox::AcceptRole) : nullptr;
  QPushButton *save = nullptr;
  // one answer for both: save the bench, then the recordings
  if (bench || !recordings.isEmpty())
    save = question.addButton(move ? (!bench ? tr("Don't move, &export data") : tr("Don't move, &save"))
                                   : !bench ? tr("Export data first")
                                   : recordings.isEmpty() ? tr("&Save") : tr("&Save and export..."),
                              QMessageBox::AcceptRole);
  QPushButton *discardButton = question.addButton(move && (bench || !recordings.isEmpty()) ? tr("Don't move, &discard")
                                                  : move ? tr("Do&n't move") : discard,
                                                  QMessageBox::DestructiveRole);
  question.setDefaultButton(moveButton ? moveButton : save);
  question.exec();
  const QAbstractButton *answer = question.clickedButton();
  if (answer && answer == moveButton)
  {
    if (moved)
      *moved = true;
    return true;
  }
  if (!answer || (answer != save && answer != discardButton))
    return false;
  if (answer == discardButton)
    return true;
  if (bench)
  {
    saveBench();
    if (m_benchChanged || m_workspaceFile.isEmpty())
      return false;   // not saved: cancelled or failed
  }
  if (!recordings.isEmpty())
  {
    // a recording still running stopped first, so it goes into the file
    if (m_session->isRecording())
      m_session->stopRecording();
    if (!m_wid->exportRecording())
      return false;
  }
  return true;
}

void MainWindow::newEmptyBench()
{
  if (!closeBench(tr("QtDMM: New empty bench")))
    return;
  markNewBench();
}

void MainWindow::markNewBench()
{
  m_benchNew = true;
  m_benchBaseline = true;
  // a new bench starts with the displays on top; saved ones keep theirs
  m_arranger->setMode(MdiArranger::DisplaysOnTop);
  syncArrangeActions();
  m_sidebar->setCurrentWorkspace(QString(), QString(), true);
  updateRecentWorkspaces();   // none of them bold any more
  updateEmptyStart();
}

bool MainWindow::leaveProject(BasketWidget::Leave why)
{
  m_moveBenchPending = false;
  // the bench moves along by itself (moveBenchTo())
  if (m_benchIntoProjectRuns)
    return true;
  // nothing running: nothing to ask, the bench of before is none any more
  if (m_session->controllers().isEmpty())
  {
    if (why != BasketWidget::Leave::New)
      setCurrentWorkspace(QString());
    else
      markNewBench();
    return true;
  }
  // [E 25.11.] a new project may take the bench along: one question for
  // that and for a changed bench
  if (why == BasketWidget::Leave::New)
  {
    bool moved = false;
    const QString project = m_basket->newProjectName();
    if (m_workspaceFile.isEmpty() && m_session->controllers().isEmpty())
      ;   // nothing to take along
    else if (m_workspaceFile.isEmpty())
    {
      // a bench never saved: taken along or not, one question [E 29.11.]
      QMessageBox question(QMessageBox::Question, tr("QtDMM: New project"),
                           plainText(tr("Take the bench along into \u201c%1\u201d?").arg(project)),
                           QMessageBox::Cancel, this);
      QPushButton *take = question.addButton(tr("&Take along"), QMessageBox::AcceptRole);
      QPushButton *discard = question.addButton(tr("&Discard"), QMessageBox::DestructiveRole);
      question.setDefaultButton(take);
      question.exec();
      if (question.clickedButton() == take)
        moved = true;
      else if (question.clickedButton() != discard)
        return false;
      // its recordings: asked about when they go
      else if (!leaveBench(tr("QtDMM: New project"), m_wid->unsavedRecordings(), tr("Discard")))
        return false;
    }
    // moved along only out of the default project: one of a named project
    // stays there, the new project starts empty [E 29.11.]
    else if (!leaveBench(tr("QtDMM: New project"), m_wid->unsavedRecordings(), tr("Discard"),
                         ProjectFolder::isDefault(BasketWidget::projectOf(m_workspaceFile, m_basket->folder()))
                           ? m_workspaceName
                           : QString(),
                         &moved, project))
      return false;
    if (moved)
    {
      m_moveBenchPending = true;   // openProjectBench() moves it once the project is there
      return true;
    }
    if (!closeBench(tr("QtDMM: New project"), false))
      return false;
    markNewBench();   // the same name as with "+ New bench"
    return true;
  }
  // the bench belongs to the project left: it goes with it
  return closeBench(tr("QtDMM: Project"));
}

bool MainWindow::closeBench(const QString &title, bool ask)
{
  if (ask && !leaveBench(title, m_wid->unsavedRecordings(), tr("Discard")))
    return false;
  // the outputs off first, as the emergency off: nothing left driving the set-up
  const QStringList notOff = OutputGuard::offBeforeClose(m_session->controllers());
  for (const MeterController *ctl : m_session->controllers())
    m_session->close(ctl->deviceId());
  // the windows as at a first start
  applyWorkspace([](const QString &, const QVariant &def) { return def; });
  setCurrentWorkspace(QString());
  updateEmptyStart();
  warnNotOff(notOff);
  return true;
}

void MainWindow::moveBenchTo(const QString &project)
{
  // a bench with a file: the file moves (no doubles); one never saved goes
  // along as it is and is saved into the project later
  QString file = m_workspaceFile;
  if (!file.isEmpty() && BasketWidget::projectOf(file, project) != project)
    if (const std::optional<WorkspaceFile> ws = WorkspaceFile::read(file))
    {
      const QString target = placeBench(file, *ws, false, project, true);
      // not moved (placeBench said why): the project stays, no "moved" (R21-02)
      if (target.isEmpty())
        return;
      RecentFiles recent = recentWorkspaces();
      recent.remove(file);
      recent.add(target);
      file = target;
    }
  {
    const QScopedValueRollback<bool> runs(m_benchIntoProjectRuns, true);
    m_basket->setFolder(project);
  }
  if (file != m_workspaceFile)
    setCurrentWorkspace(file);
  updateProjectSidebar();   // the bench bold in the project node at once
  updateRecentWorkspaces();
  updateWindowTitle();
  // what became of it, there is no other sign [E 29.11.]
  if (!m_workspaceFile.isEmpty())
    statusBar()->showMessage(tr("Bench \u201c%1\u201d moved into \u201c%2\u201d")
                               .arg(m_workspaceName.isEmpty() ? QFileInfo(m_workspaceFile).completeBaseName()
                                                              : m_workspaceName,
                                    BasketWidget::projectName(project)),
                             6000);
}

QString MainWindow::placeBench(const QString &file, WorkspaceFile ws, bool changed, const QString &project, bool move)
{
  const QString dir = ProjectFolder::dirFor(project, ProjectFolder::Benches);
  QString target = BasketWidget::freeName(dir, QFileInfo(file).fileName());
  // one name once in a project: "Labor 1 (2)" beside "Labor 1"
  const QString name = ws.name.isEmpty() ? QFileInfo(file).completeBaseName() : ws.name;
  if (const QString free = BasketWidget::freeBenchName(project, name); free != name)
  {
    ws.name = free;
    target = BasketWidget::freeName(dir, free + '.' + kWorkspaceSuffix);
    changed = true;
  }
  const QString title = move ? tr("QtDMM: Move bench") : tr("QtDMM: Load bench");
  if (move && !changed && QFile::rename(file, target))
    return target;
  if (!(changed ? ws.write(target) : QFile::copy(file, target)))
  {
    QMessageBox::warning(this, title, plainText(tr("Could not write %1.").arg(QDir::toNativeSeparators(target))));
    return QString();
  }
  // written, but the original stays (read-only, not one's own): the copy
  // goes again, no second file the lists do not know (R21-03)
  if (move && !QFile::remove(file))
  {
    QFile::remove(target);
    QMessageBox::warning(this, title, tr("Could not move %1: it cannot be removed where it is.")
                                        .arg(QDir::toNativeSeparators(file)));
    return QString();
  }
  return target;
}

void MainWindow::fillMoveBenchMenu(QMenu *menu)
{
  // where to: one of the last projects (the default one too), a new one, another one
  menu->clear();
  const QString current = m_basket->folder();
  QStringList dirs = recentProjects().list();
  if (const QString def = ProjectFolder::defaultProject(); QFileInfo(def).isDir() && !dirs.contains(def))
    dirs << def;
  for (const QString &dir : std::as_const(dirs))
    if (dir != current && QFileInfo(dir).isDir())
    {
      QAction *a = menu->addAction(QIcon::fromTheme("folder"), QString(BasketWidget::projectName(dir)).replace('&', "&&"));
      a->setToolTip(QDir::toNativeSeparators(dir));
      connect(a, &QAction::triggered, this, [this, dir] { moveBenchTo(dir); });
    }
  if (!menu->isEmpty())
    menu->addSeparator();
  QAction *made = menu->addAction(QIcon::fromTheme("folder-new"), tr("&New project..."));
  connect(made, &QAction::triggered, this, [this, current]
  {
    {
      const QScopedValueRollback<bool> runs(m_benchIntoProjectRuns, true);
      m_basket->newAction()->trigger();
    }
    if (const QString target = m_basket->folder(); target != current)
      moveBenchTo(target);
  });
  QAction *other = menu->addAction(QIcon::fromTheme("document-open"), tr("&Other project..."));
  connect(other, &QAction::triggered, this, [this, current]
  {
    const QString file = QFileDialog::getOpenFileName(this, tr("Move bench to project"), ProjectFolder::newProjectsDir(),
                                                      tr("QtDMM project (%1 %2)").arg(ProjectFolder::kProjectFile, ProjectFolder::kOldProjectFile));
    if (const QString target = file.isEmpty() ? QString() : QFileInfo(file).absolutePath(); !target.isEmpty() && target != current)
      moveBenchTo(target);
  });
}

bool MainWindow::openFile(const QString &path)
{
  const QFileInfo info(path);
  if (!info.isFile())
  {
    QMessageBox::warning(this, APP_NAME, tr("%1: no such file").arg(QDir::toNativeSeparators(path)));
    return false;
  }
  const QString file = info.absoluteFilePath();
  const QString suffix = info.suffix();
  const QScopedValueRollback<bool> opening(m_openingFile, true);
  // file managers match the kinds without case
  if (ProjectFolder::isProjectFile(info.fileName())
      || suffix.compare(QLatin1String(ProjectFolder::kPackedSuffix), Qt::CaseInsensitive) == 0)
    return m_basket->openProjectFile(file);
  if (suffix.compare(kWorkspaceSuffix, Qt::CaseInsensitive) == 0)
    return loadWorkspaceFile(file);
  // as File > Import: not into the graph a recording runs in (R28-03)
  if (m_running)
  {
    QMessageBox::information(this, APP_NAME, tr("%1 is not opened while a recording runs. Stop the recording first.")
                                               .arg(QDir::toNativeSeparators(file)));
    return false;
  }
  importRecording(file);   // says itself when it cannot be read
  return true;
}

void MainWindow::openFileLater(const QString &path)
{
  m_filesToOpen << path;
  if (m_filesToOpen.size() == 1)   // else the timer runs
    QTimer::singleShot(0, this, &MainWindow::openNextFile);
}

void MainWindow::openNextFile()
{
  if (m_filesToOpen.isEmpty())
    return;
  if (m_openingFile || m_import->running() || QApplication::activeModalWidget())
  {
    QTimer::singleShot(200, this, &MainWindow::openNextFile);
    return;
  }
  openFile(m_filesToOpen.first());
  m_filesToOpen.removeFirst();
  if (!m_filesToOpen.isEmpty())
    QTimer::singleShot(0, this, &MainWindow::openNextFile);
}

void MainWindow::loadWorkspace()
{
  Settings *cfg = m_wid->settings();
  // the project's benches, the project, else where the last one came from
  const QString benches = QDir(m_basket->folder()).filePath(ProjectFolder::folderName(ProjectFolder::Benches));
  const QString dir = m_basket->folder().isEmpty() ? cfg->getString("Windows/workspace-dir",
                                                                    QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                      : QFileInfo(benches).isDir() ? benches
                                                   : m_basket->folder();
  const QString file = QFileDialog::getOpenFileName(this, tr("Load bench"), dir,
                                                    tr("QtDMM bench (*.%1)").arg(kWorkspaceSuffix));
  if (!file.isEmpty())
    loadWorkspaceFile(file);
}

bool MainWindow::loadWorkspaceFile(const QString &path)
{
  // from the menu too: its waits for outputs off run the event loop, a
  // queued file opens after it (openNextFile)
  const QScopedValueRollback<bool> opening(m_openingFile, true);
  Settings *cfg = m_wid->settings();
  QString file = path;
  QString error;
  std::optional<WorkspaceFile> ws = WorkspaceFile::read(file, &error);
  if (!ws)
  {
    QMessageBox::warning(this, tr("QtDMM: Load bench"), plainText(tr("%1: %2").arg(QDir::toNativeSeparators(file), error)));
    return false;
  }
  // a bench from another configuration: its devices are new ids here, but one
  // of the same name and model in My devices is that device (no doubles)
  // (an import is always written anew, so the copy has these ids too)
  const QList<MyDevice> mine = m_wid->devices()->list();
  for (const MyDevice &d : QList<MyDevice>(ws->devices))
    if (!m_wid->devices()->find(d.id))
    {
      const auto same = std::find_if(mine.cbegin(), mine.cend(), [&d, &ws](const MyDevice &m)
      {
        return m.name == d.name && m.model() == d.model() && !ws->device(m.id);
      });
      if (same != mine.cend())
        ws->renameDevice(d.id, same->id);
    }
  DeviceLibrary *lib = m_wid->devices();
  // the set-up of the file: the devices connected that it does not have
  // close (version 1 only opened its own)
  const QStringList beside = ws->keys.value("Windows/open-devices").toString().split(' ', Qt::SkipEmptyParts);
  // by id: during the questions below a device may close (R28-02)
  QStringList closingIds;
  QStringList unsaved;
  if (ws->version >= 2)
    for (const MeterController *ctl : m_session->controllers())
      if (!beside.contains(ctl->deviceId()) && ctl->deviceId() != ws->windowDevice)
      {
        closingIds << ctl->deviceId();
        if (ctl->recorder()->state() == RecordingStore::View && ctl->recorder()->dirty())
          unsaved << ctl->deviceName();
      }
  // the bench of before first, then the one to load [E 29.11.]
  if (!m_benchLeft && !leaveBench(tr("QtDMM: Load bench"), unsaved, tr("Discard")))
    return false;
  // [E 29.11.] a bench outside the open project (loose, or another
  // project's) is imported: copied into it, the original stays as it is;
  // the bench in use always belongs to the open project
  const QString project = m_basket->folder();
  bool copy = false;
  if (!project.isEmpty() && BasketWidget::projectOf(file, project) != project)
  {
    const QString name = ws->name.isEmpty() ? QFileInfo(file).completeBaseName() : ws->name;
    const QString from = BasketWidget::projectOf(file);
    QString text;
    if (!projectShown())
      text = tr("The bench \u201c%1\u201d is imported to your benches (copied). The original stays as it is.").arg(name);
    else if (from.isEmpty())
      text = tr("The bench \u201c%1\u201d is imported into the project \u201c%2\u201d (copied). The original stays as it is.")
               .arg(name, BasketWidget::projectName(project));
    else
      text = tr("The bench \u201c%1\u201d is imported from the project \u201c%2\u201d into \u201c%3\u201d (copied). "
                "The original stays as it is.")
               .arg(name, BasketWidget::projectName(from), BasketWidget::projectName(project));
    // imported before: that copy offered, no "Name (2)" unasked [E 29.11.]
    // the original's path as a hash: the copy may go on to others, the
    // path with the user's name not along (benches of before keep the path)
    const QString original = QFileInfo(file).absoluteFilePath();
    const QString origin = "sha256:" + QString::fromLatin1(QCryptographicHash::hash(original.toUtf8(), QCryptographicHash::Sha256).toHex());
    QString existing;
    for (const DeviceSidebar::Workspace &b : projectBenches(project))
      if (const std::optional<WorkspaceFile> other = WorkspaceFile::read(b.file);
          other && (other->importedFrom == origin || other->importedFrom == original))
      {
        existing = b.file;
        break;
      }
    if (!existing.isEmpty())
      text += "\n\n" + tr("It was imported before: \u201c%1\u201d.").arg(QFileInfo(existing).completeBaseName());
    QMessageBox question(QMessageBox::Information, tr("QtDMM: Load bench"), plainText(text), QMessageBox::Cancel, this);
    QPushButton *openExisting = existing.isEmpty() ? nullptr
                                                   : question.addButton(tr("&Open existing"), QMessageBox::AcceptRole);
    QPushButton *importButton = question.addButton(existing.isEmpty() ? tr("&Import") : tr("Import &again"),
                                                   QMessageBox::AcceptRole);
    question.setDefaultButton(openExisting ? openExisting : importButton);
    question.exec();
    if (openExisting && question.clickedButton() == openExisting)
    {
      // the bench of before was settled above: not asked again
      const QScopedValueRollback<bool> left(m_benchLeft, true);
      return loadWorkspaceFile(existing);
    }
    if (question.clickedButton() != importButton)
      return false;
    // beside the project's benches, a free name; the file itself stays;
    // the copy knows where from
    WorkspaceFile imported = *ws;
    imported.importedFrom = origin;
    const QString target = placeBench(file, imported, true, project, false);
    if (target.isEmpty())
      return false;
    file = target;
    copy = true;
  }
  // a device gone from My devices comes back from the copy, under its id:
  // the views name it so. A file may come from anyone: its alarms run no
  // program here (and keep the port open), the user sets them again
  QStringList restored, keyless;
  bool programsLeft = false;
  for (const MyDevice &d : ws->devices)
    if (!lib->find(d.id) && lib->add(d.name, d.keys, d.id) == d.id)
    {
      bool removed = false;
      lib->setRules(d.id, Alarm::listWithoutPrograms(d.alarms, &removed), LimitTest::textWithoutFiles(d.limitTest));
      programsLeft = programsLeft || removed;
      // a Victron reads with its key, which no file has
      if (d.keys.value("Port settings/device").toString().startsWith(QLatin1String("ble "))
          && d.keys.value("Port settings/ble-key").toString().isEmpty())
        keyless << d.name;
      restored << d.name;
    }
  // the window's device of a file before 26.4: connected first
  if (lib->find(ws->windowDevice))
    m_oldDevice = ws->windowDevice;
  // their outputs off first, as with a new bench; by id, waiting may close one
  QList<MeterController *> closing;
  for (MeterController *ctl : m_session->controllers())
    if (closingIds.contains(ctl->deviceId()))
      closing << ctl;
  const QStringList notOff = OutputGuard::offBeforeClose(closing);
  for (const QString &id : std::as_const(closingIds))
    m_session->close(id);
  warnNotOff(notOff);

  cfg->setString("Windows/workspace-dir", QFileInfo(file).absolutePath());
  // the size first: the arrangement fills the area it gets
  if (ws->width > 0 && ws->height > 0 && !isMaximized() && !isFullScreen())
  {
    resize(ws->width, ws->height);
    m_userSized = true;   // a size chosen on purpose: no growing
  }
  const QVariantMap keys = ws->keys;
  const bool basketShown = m_basketAction->isChecked();
  applyWorkspace([&keys, basketShown](const QString &key, const QVariant &def) -> QVariant
  {
    // the project's window is no part of a bench (files before 27.1 have it)
    if (key == QLatin1String(kBasketKey))
      return basketShown;
    const QVariant v = keys.value(key, def);
    return def.typeId() == QMetaType::Bool ? QVariant(v.toBool()) : QVariant(v.toString());
  });
  // without auto-save the loaded workspace is the one to start with next time
  if (!autoSaveBench())
  {
    saveWindows(true);
    m_startDisplay = m_displayAction->isChecked();
  }
  openPending();
  recentWorkspaces().add(file);
  setCurrentWorkspace(file);
  updateRecentWorkspaces();
  // the note first, the path in the tooltip (second line) [V 09.11.]
  QString text = tr("Bench loaded");
  if (copy)
    text += "; " + tr("a copy of it in the project");
  if (!restored.isEmpty())
    text += "; " + tr("back in My devices: %1").arg(restored.join(", "));
  if (programsLeft)
    text += "; " + tr("the programs and scripts of their alarms were left out, set them again in Alarms...");
  if (!keyless.isEmpty())
    text += "; " + tr("%1 without its key: enter it in the device settings").arg(keyless.join(", "));
  Q_EMIT m_wid->error(text + '\n' + QDir::toNativeSeparators(file));
  return true;
}

void MainWindow::setCurrentWorkspace(const QString &file)
{
  const std::optional<WorkspaceFile> ws = file.isEmpty() ? std::nullopt : WorkspaceFile::read(file);
  m_workspaceFile = ws ? file : QString();
  m_workspaceName = ws ? ws->name : QString();
  m_workspaceDescription = ws ? ws->description : QString();
  m_wid->settings()->setString("Windows/workspace-current", m_workspaceFile);
  // the open project keeps it as the one used last (openProjectBench());
  // another project's file is never written to [E 29.11.]
  const QString openProject = m_basket && !m_basket->folder().isEmpty() ? QDir(m_basket->folder()).absolutePath()
                                                                        : QString();
  const QString project = ws && m_basket ? BasketWidget::projectOf(file, m_basket->folder()) : QString();
  if (!project.isEmpty() && project == openProject)
    BasketWidget::setProjectValue(project, "lastBench", QDir(project).relativeFilePath(file));
  // one of another project (left from before the import [E 29.11.]): its
  // project after the name, the project node is not its
  QString shown = m_workspaceName;
  if (!project.isEmpty() && project != openProject && projectShown())
    shown = QString("%1 (%2)").arg(shown.isEmpty() ? QFileInfo(file).completeBaseName() : shown,
                                   BasketWidget::projectName(project));
  m_sidebar->setCurrentWorkspace(shown, ws ? workspaceTooltip(file, *ws) : QString());
  // just loaded or saved: no star; the clock compares from now on (here
  // in the constructor the windows are not all there yet)
  m_benchSaved = ws ? benchState(ws->keys, ws->devices) : QMap<QString, QString>();
  m_benchChanged = false;
  m_benchNew = false;
  m_benchBaseline = false;
  m_sidebar->setBenchChanged(false);
  updateWindowTitle();
  updateProjectSidebar();
  updateRecentWorkspaces();   // the one in use bold
}

void MainWindow::updateProjectSidebar()
{
  const QString project = m_basket ? m_basket->folder() : QString();
  // without a device no project or bench either [E 09.11.]; the default
  // project alone is no project to see [E 25.11.]
  // moving the bench to another project once there is one [E 25.11.]
  if (m_benchIntoProject)
    m_benchIntoProject->setVisible(projectShown());
  if (project.isEmpty() || !QFileInfo(project).isDir() || m_wid->devices()->list().isEmpty() || !projectShown())
  {
    m_sidebar->setProject(QString(), {}, QString());
    return;
  }
  m_sidebar->setProject(BasketWidget::projectName(project), projectBenches(project), m_workspaceFile);
}

bool MainWindow::projectShown() const
{
  const QString open = m_basket ? m_basket->folder() : QString();
  if (!open.isEmpty() && !ProjectFolder::isDefault(open))
    return true;
  const QStringList dirs = recentProjects().list();
  return std::any_of(dirs.cbegin(), dirs.cend(), [](const QString &dir)
                     { return !ProjectFolder::isDefault(dir) && QFileInfo(dir).isDir(); });
}

QList<DeviceSidebar::Workspace> MainWindow::projectBenches(const QString &project) const
{
  // the bench files in its folder and the folders under it
  QList<DeviceSidebar::Workspace> benches;
  if (project.isEmpty() || !QFileInfo(project).isDir())
    return benches;
  QDirIterator it(project, { QString("*.") + kWorkspaceSuffix }, QDir::Files, QDirIterator::Subdirectories);
  while (it.hasNext())
  {
    const QString file = it.next();
    const std::optional<WorkspaceFile> ws = WorkspaceFile::read(file);
    benches.append({ file, ws ? ws->name : QString(), ws ? workspaceTooltip(file, *ws) : QString(), false });
  }
  std::sort(benches.begin(), benches.end(), [](const DeviceSidebar::Workspace &a, const DeviceSidebar::Workspace &b)
  {
    const QString na = a.name.isEmpty() ? QFileInfo(a.file).completeBaseName() : a.name;
    const QString nb = b.name.isEmpty() ? QFileInfo(b.file).completeBaseName() : b.name;
    return na.localeAwareCompare(nb) < 0;
  });
  return benches;
}

void MainWindow::openProjectBench()
{
  const QString project = m_basket->folder();
  // a new project asked to take the bench along (leaveProject())
  if (std::exchange(m_moveBenchPending, false) && !project.isEmpty())
  {
    moveBenchTo(project);
    return;
  }
  fillEmptyProject();
  // a set-up in use stays: the project goes along with it
  if (project.isEmpty() || !m_session->controllers().isEmpty())
    return;
  const QList<DeviceSidebar::Workspace> benches = projectBenches(project);
  const QString last = BasketWidget::readProject(project).value("lastBench").toString();
  QString file = last.isEmpty() ? QString() : QDir(project).filePath(last);
  if (!QFileInfo::exists(file))
    file = benches.size() == 1 ? benches.constFirst().file : QString();
  // none: the start page lists them
  if (!file.isEmpty())
    loadWorkspaceFile(file);
}

void MainWindow::fillEmptyProject()
{
  auto *layout = static_cast<QVBoxLayout *>(m_emptyProject->layout());
  while (QLayoutItem *item = layout->takeAt(1))
  {
    delete item->widget();
    delete item;
  }
  // a button for each: seen as something to click, with a symbol
  auto entry = [this, layout](const QIcon &icon, const QString &text, const QString &tip, const std::function<void()> &open)
  {
    auto *b = new QPushButton(icon, QString(text).replace('&', "&&"), m_emptyProject);
    b->setToolTip(tip);
    b->setMinimumWidth(220);
    connect(b, &QPushButton::clicked, this, open);
    layout->addWidget(b, 0, Qt::AlignHCenter);
  };
  auto heading = [this, layout](const QString &text)
  {
    auto *l = new QLabel(text, m_emptyProject);
    l->setTextFormat(Qt::PlainText);
    l->setAlignment(Qt::AlignHCenter);
    layout->addSpacing(8);
    layout->addWidget(l);
  };
  // the open project's benches; the default project alone without its name
  const QString project = m_basket->folder();
  const bool shown = projectShown();
  if (!project.isEmpty())
  {
    const QList<DeviceSidebar::Workspace> benches = projectBenches(project);
    const QString name = BasketWidget::projectName(project);
    if (shown)
      heading(benches.isEmpty() ? tr("Project \u201c%1\u201d: no bench yet").arg(name)
                                : tr("Benches in project \u201c%1\u201d:").arg(name));
    else if (!benches.isEmpty())
      heading(tr("Benches:"));
    for (const DeviceSidebar::Workspace &ws : benches)
    {
      const QString file = ws.file;
      entry(QIcon::fromTheme("qtdmm-arrange"), ws.name.isEmpty() ? QFileInfo(file).completeBaseName() : ws.name, ws.tooltip,
            [this, file] { loadWorkspaceFile(file); });
    }
  }
  // the other projects opened last, once there are any
  QStringList dirs;
  if (shown)
    for (const QString &dir : recentProjects().list())
      if (dir != project && QFileInfo(dir).isDir() && dirs.size() < 5)
        dirs << dir;
  // the default project too, once it is not the only one: the way back to it
  if (const QString def = ProjectFolder::defaultProject();
      shown && def != project && !dirs.contains(def) && QFileInfo(def).isDir())
    dirs << def;
  // an empty default project is no way back: nothing in it [E 29.11.]
  dirs.removeIf([this](const QString &dir) { return ProjectFolder::isDefault(dir) && projectBenches(dir).isEmpty(); });
  if (dirs.isEmpty())
    return;
  heading(tr("Recent projects:"));
  for (const QString &dir : std::as_const(dirs))
    entry(QIcon::fromTheme("folder", style()->standardIcon(QStyle::SP_DirIcon)), BasketWidget::projectName(dir),
          QDir::toNativeSeparators(dir), [this, dir]
    {
      if (!leaveProject(BasketWidget::Leave::Open))
        return;
      m_basket->setFolder(dir);
      openProjectBench();
    });
}

QString MainWindow::workspaceTooltip(const QString &file, const WorkspaceFile &ws)
{
  QString tip = "<b>" + ws.name.toHtmlEscaped() + "</b>";
  if (!ws.description.isEmpty())
    tip += "<br>" + ws.description.toHtmlEscaped().replace('\n', "<br>");
  if (!ws.thumbnail.isEmpty())
    tip += QString("<br><img src=\"data:image/%1;base64,%2\" width=\"240\">")
             .arg(ws.thumbnail.startsWith("\x89PNG") ? "png" : "jpeg", QString::fromLatin1(ws.thumbnail.toBase64()));
  return tip + "<br><small>" + QDir::toNativeSeparators(file).toHtmlEscaped() + "</small>";
}

RecentFiles MainWindow::recentWorkspaces() const
{
  return RecentFiles(QDir(m_wid->settings()->configDir()).filePath("workspaces.conf"));
}

RecentFiles MainWindow::recentProjects() const
{
  return RecentFiles(QDir(m_wid->settings()->configDir()).filePath("projects.conf"), QStringLiteral("Projects/recent"),
                     20);
}

void MainWindow::updateRecentWorkspaces()
{
  // the favourites first, then the others used last
  const RecentFiles recent = recentWorkspaces();
  const QStringList files = recent.shown(m_wid->settings()->getInt("Sidebar/recent-workspaces", 10));
  const QStringList favorites = recent.favorites();
  // their names and pictures from the files
  QList<DeviceSidebar::Workspace> rows;
  for (const QString &file : files)
  {
    const std::optional<WorkspaceFile> ws = QFileInfo::exists(file) ? WorkspaceFile::read(file) : std::nullopt;
    rows.append({ file, ws ? ws->name : QString(), ws ? workspaceTooltip(file, *ws) : QString(), favorites.contains(file),
                  file == m_workspaceFile });
  }
  // in the sidebar a steady order: the favourites, then by name (by use
  // they jumped at every switch); the menu keeps the last used first
  QList<DeviceSidebar::Workspace> sorted = rows;
  std::stable_sort(sorted.begin(), sorted.end(), [](const DeviceSidebar::Workspace &a, const DeviceSidebar::Workspace &b)
  {
    if (a.favorite != b.favorite)
      return a.favorite;
    const QString na = a.name.isEmpty() ? QFileInfo(a.file).completeBaseName() : a.name;
    const QString nb = b.name.isEmpty() ? QFileInfo(b.file).completeBaseName() : b.name;
    return QString::localeAwareCompare(na, nb) < 0;
  });
  // with projects to see: the open project's benches are in its node, the
  // others say their project ("Sine - Default") [E 29.11.]
  const bool projects = projectShown();
  const bool projectNode = projects && m_basket && !m_basket->folder().isEmpty();
  if (projects)
  {
    const QString open = m_basket ? m_basket->folder() : QString();
    QList<DeviceSidebar::Workspace> others;
    for (DeviceSidebar::Workspace ws : std::as_const(sorted))
    {
      const QString project = BasketWidget::projectOf(ws.file, open);
      if (!open.isEmpty() && project == QDir(open).absolutePath())
        continue;
      if (!project.isEmpty())
        ws.name = QString("%1 \u2014 %2").arg(ws.name.isEmpty() ? QFileInfo(ws.file).completeBaseName() : ws.name,
                                              BasketWidget::projectName(project));
      others << ws;
    }
    sorted = others;
  }
  const bool noDevices = m_wid->devices()->list().isEmpty();
  // "+ New bench..." is in the project's node then
  m_sidebar->setWorkspaces(noDevices ? QList<DeviceSidebar::Workspace>() : sorted, !noDevices && !projectNode);
  m_recentMenu->clear();
  for (int i = 0; i < rows.size(); ++i)
  {
    const QString &file = files[i];
    // 1 ... 9 as the letters, then none
    QString name = rows[i].name.isEmpty() ? QFileInfo(file).completeBaseName() : rows[i].name;
    // and its project, if it lies in one
    if (const QString project = BasketWidget::projectOf(file, m_basket->folder()); !project.isEmpty())
      name += QStringLiteral(" \u2013 ") + BasketWidget::projectName(project);
    name.replace('&', "&&");
    QAction *a = m_recentMenu->addAction(i < 9 ? QString("&%1 %2").arg(i + 1).arg(name) : name);
    a->setToolTip(rows[i].tooltip.isEmpty() ? QDir::toNativeSeparators(file) : rows[i].tooltip);
    a->setEnabled(QFileInfo::exists(file));
    connect(a, &QAction::triggered, this, [this, file] { loadWorkspaceFile(file); });
  }
  m_recentMenu->setToolTipsVisible(true);
  m_recentMenu->menuAction()->setEnabled(!files.isEmpty() && !noDevices);
  if (files.isEmpty())
    return;
  m_recentMenu->addSeparator();
  QAction *clear = m_recentMenu->addAction(QIcon::fromTheme("edit-clear-history"), tr("&Clear list"));
  connect(clear, &QAction::triggered, this, [this]
  {
    recentWorkspaces().clear();
    updateRecentWorkspaces();
  });
}
