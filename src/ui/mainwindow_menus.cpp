// Copyright (c) 2001 Matthias Toussaint
// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// MainWindow: the tool bars, the status bar, the sidebar and the menus.

#include "ui/mainwindow.h"
#include "ui/mainwindow_p.h"

#include "core/alarm.h"
#include "core/applog.h"
#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/photostore.h"
#include "core/powersupply.h"
#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/sampletypes.h"
#include "core/settings.h"
#include "core/updatecheck.h"
#include "device/devicetype.h"
#include "logic/integralnode.h"
#include "logic/scriptnode.h"
#include "recording/recordingfile.h"
#include "recording/recordingstore.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/noderunner.h"
#include "service/profiles.h"
#include "service/scpiserver.h"
#include "service/scriptservice.h"
#include "ui/controlbar.h"
#include "ui/designs.h"
#include "ui/devicesidebar.h"
#include "ui/dialogs/adddevicedlg.h"
#include "ui/dialogs/capturedlg.h"
#include "ui/dialogs/exportdlg.h"
#include "ui/dialogs/logdlg.h"
#include "ui/dialogs/sourcesdlg.h"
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
#include "ui/plaintext.h"
#include "ui/poincareview.h"
#include "ui/resultswidget.h"
#include "ui/scripteditor.h"
#include "ui/scriptsmenu.h"
#include "ui/settings/alarmprefs.h"
#include "ui/settings/keyboardprefs.h"
#include "ui/settings/settingsdialog.h"
#include "ui/shortcuts.h"
#include "ui/valuemenu.h"
#include "ui/views/basketwidget.h"
#include "ui/views/colormap.h"
#include "ui/views/graphautofill.h"
#include "ui/views/graphwidget.h"
#include "ui/views/heatmapplot.h"
#include "ui/views/histogramplot.h"
#include "ui/views/lcdwidget.h"
#include "ui/views/poincareplot.h"
#include "ui/views/resultplot.h"
#include "ui/views/xyplot.h"
#include "ui/xyview.h"

#include <QActionGroup>
#include <QDesktopServices>
#include <QFrame>
#include <QIconEngine>
#include <QMdiSubWindow>
#include <QMenu>
#include <QTimer>
#include <QtGui>
#include <QtWidgets>

namespace
{
/// Ctrl+Pause, the emergency off, in whatever window of QtDMM the key comes,
/// also a modal dialog or a menu. (A native file dialog is not QtDMM's.)
class EmergencyKey : public QObject
{
public:
  EmergencyKey(std::function<void()> pressed, QObject *parent) : QObject(parent), m_pressed(std::move(pressed)) {}

protected:
  bool eventFilter(QObject *, QEvent *event) override
  {
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride)
      return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    // with Ctrl the key is "Break": Cancel on Windows, no Qt key at all on
    // X11 and Wayland, only the keysym
    constexpr quint32 kXkPause = 0xff13, kXkBreak = 0xff6b;
    const quint32 native = key->nativeVirtualKey();
    if (!(key->modifiers() & Qt::ControlModifier)
        || (key->key() != Qt::Key_Pause && key->key() != Qt::Key_Cancel && native != kXkPause && native != kXkBreak))
      return false;
    event->accept();
    // the press comes to the window first, then to its widgets: taken once
    if (event->type() == QEvent::KeyPress && !key->isAutoRepeat())
      m_pressed();
    return true;
  }

private:
  std::function<void()> m_pressed;
};

class PlusIconEngine : public PaintedIconEngine
{
public:
  explicit PlusIconEngine(const QString &name) : m_name(name) {}
  void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
  {
    QIcon::fromTheme(m_name).paint(painter, rect, Qt::AlignCenter, mode, state);
    const int side = qMax(6, int(qMin(rect.width(), rect.height()) * 0.55));
    const QRect corner(rect.right() + 1 - side, rect.bottom() + 1 - side, side, side);
    QIcon::fromTheme("list-add").paint(painter, corner, Qt::AlignCenter, mode, state);
  }
  QIconEngine *clone() const override { return new PlusIconEngine(m_name); }

private:
  QString m_name;
};
}   // namespace

// The sidebar Devices: My devices, the open devices, the services.
void MainWindow::createSidebar()
{
  // the sidebar "Devices" at the left: My devices, a click switches
  m_sidebar = new DeviceSidebar(m_wid->devices(), this);
  m_sidebarDock = new QDockWidget(tr("Devices"), this);
  m_sidebarDock->setObjectName("ui_devicesDock");
  m_sidebarDock->setFeatures(QDockWidget::NoDockWidgetFeatures);   // the toolbar button shows and hides it
  m_sidebarDock->setWidget(m_sidebar);
  addDockWidget(Qt::LeftDockWidgetArea, m_sidebarDock);
  m_sidebarDock->hide();
  // an own action: without DockWidgetClosable Qt disables the toggleViewAction()
  m_sidebarAction = new QAction(QIcon::fromTheme("view-sidetree"), tr("De&vices"), this);
  m_sidebarAction->setObjectName("ui_sidebarAction");
  m_sidebarAction->setCheckable(true);
  m_sidebarAction->setShortcut(QKeySequence("F9"));   // as the sidebars of KDE's file managers
  QAction *sidebar = m_sidebarAction;
  sidebar->setToolTip(tr("Devices: show or hide the sidebar with My devices and the open devices"));
  addAction(sidebar);   // F9 also with the toolbar hidden
  sidebar->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Devices</span></p>"
                           "<p>The sidebar with My devices: the context menu of one connects it, has its settings, "
                           "rename and remove; a double click connects it or shows its front panel. Drag an entry to change "
                           "the order."
                           "</p></body></html>"));
  connect(sidebar, &QAction::triggered, this, [this](bool on)
  {
    showSidebar(on);
    m_wid->settings()->setBool("Windows/sidebar", on);
  });
  connect(m_sidebar, &DeviceSidebar::settingsRequested, this, [this](const QString &id) { deviceSettings(id); });
  connect(m_sidebar, &DeviceSidebar::valueMenuRequested, this, &MainWindow::valueMenu);
  connect(m_sidebar, &DeviceSidebar::viewsHighlightRequested, this, &MainWindow::pointToViews);
  // Shift+F8 for the device chosen in the sidebar
  action_ConfigureDMM->setEnabled(false);
  connect(m_sidebar, &QTreeWidget::itemSelectionChanged, this, [this]
          { action_ConfigureDMM->setEnabled(!m_sidebar->chosenDevice().isEmpty()); });
  connect(m_sidebar, &DeviceSidebar::openBesideRequested, this, [this](const QString &id) { openBeside(id); });
  connect(m_sidebar, &DeviceSidebar::closeRequested, this, [this](const QString &id)
  {
    removeFromBench(id);
  });
  connect(m_sidebar, &DeviceSidebar::frontPanelRequested, this, [this](const QString &id)
  {
    // "<id>.<function>": that function's window, the main one's is the device's
    QMdiSubWindow *win = m_panelWins.value("device:" + id);
    if (const qsizetype dot = id.lastIndexOf('.'); !win && dot > 0)
    {
      const QString device = id.left(dot);
      win = m_panelWins.value("device:" + device);
      for (QMdiSubWindow *f : m_functionWins.values("device:" + device))
        if (f->objectName() == "panel-" + id)
          win = f;
    }
    if (!win)
      return;
    if (win->isHidden())
    {
      win->show();
      growFor(win);
    }
    m_mdi->setActiveSubWindow(win);
    m_arranger->arrange();
  });
  connect(m_sidebar, &DeviceSidebar::connectRequested, this, [this](const QString &id, bool on)
  {
    if (MeterController *ctl = m_session->controller("device:" + id))
    {
      ctl->connectMeter(on);
    }
    updateOpenDevices();
  });
  // an open device by the sidebar's id (OpenDevice::id)
  auto openController = [this](const QString &id)
  {
    return m_session->controller("device:" + id);
  };
  connect(m_sidebar, &DeviceSidebar::alarmsRequested, this, [this, openController](const QString &id)
  {
    if (const MeterController *ctl = openController(id))
      m_wid->openAlarms(ctl->source());
  });
  connect(m_sidebar, &DeviceSidebar::limitsRequested, this, [this, openController](const QString &id)
  {
    if (MeterController *ctl = openController(id))
      editLimits(ctl, false);
  });
  connect(m_sidebar, &DeviceSidebar::nodeResetRequested, this, [this](const QString &id)
  {
    if (NodeRunner *runner = NodeRunner::of(m_session->controller("device:" + id)))
      runner->reset();
  });
  connect(m_sidebar, &DeviceSidebar::captureRequested, this, [this, openController](const QString &id)
  {
    // from My devices: connected first, beside the others
    if (!openController(id))
      openBeside(id);
    MeterController *ctl = openController(id);
    if (!ctl || !ctl->dmm())   // a logic node has no frames
      return;
    QPointer<CaptureDlg> &dlg = m_captureDlgs[id];
    if (!dlg)
    {
      const QString name = ctl->deviceName().isEmpty() ? ctl->sourceInfo().name : ctl->deviceName();
      dlg = new CaptureDlg(ctl->dmm(), name, m_wid->settings(), this);
    }
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
  });
  connect(m_sidebar, &DeviceSidebar::scpiTerminalRequested, this, &MainWindow::showDeviceTerminal);
  // an alarm of a meter marks the graph while it shows a value of it
  connect(m_session, &DeviceSession::opened, this, [this](MeterController *ctl)
  {
    connect(ctl, &MeterController::markRequested, this, [this, ctl](const QColor &color, const QString &name, bool graph, bool)
    {
      if (!graph)
        return;
      if (RecordingStore *own = graphStoreFor(ctl))
        own->addMark(color.rgba(), tr("%1: %2").arg(ctl->deviceName(), name));
    });
    // a SCPI client's note in the graph (the table: markRequested())
    connect(ctl, &MeterController::noteRequested, this, [this, ctl](const QString &title, const QString &note)
    {
      if (RecordingStore *own = graphStoreFor(ctl))
        own->addNote(-1, tr("%1: %2").arg(ctl->deviceName(), title), note);
    });
  });
  connect(m_session, &DeviceSession::opened, this, &MainWindow::updateOpenDevices);
  connect(m_session, &DeviceSession::closed, this, &MainWindow::updateOpenDevices);
  connect(m_sidebar, &DeviceSidebar::addDeviceRequested, this, [this] { addDevice(); });
  connect(m_sidebar, &DeviceSidebar::serviceSettingsRequested, this, [this](const QString &id)
  {
    if (id == QLatin1String("webview"))
      m_wid->configWebViewSLOT();
    else
      m_wid->configScpiSLOT();
  });
  connect(m_sidebar, &DeviceSidebar::serviceOpenRequested, this, [this]
  {
    if (const QString url = m_session->host()->webViewUrl(); !url.isEmpty())
      QDesktopServices::openUrl(QUrl(url));
  });
  connect(m_sidebar, &DeviceSidebar::serviceCodeRequested, this, &MainWindow::showWebViewCode);
  connect(m_sidebar, &DeviceSidebar::workspaceRequested, this, &MainWindow::loadWorkspaceFile);
  connect(m_sidebar, &DeviceSidebar::newBenchRequested, this, &MainWindow::newEmptyBench);
  connect(m_sidebar, &DeviceSidebar::removeWorkspaceRequested, this, [this](const QString &file)
  {
    recentWorkspaces().remove(file);
    updateRecentWorkspaces();
  });
  connect(m_sidebar, &DeviceSidebar::favoriteRequested, this, [this](const QString &file, bool on)
  {
    recentWorkspaces().setFavorite(file, on);
    updateRecentWorkspaces();
  });
  // the readings of the others change all the time
  m_openTimer = new QTimer(this);
  m_openTimer->setInterval(1000);
  connect(m_openTimer, &QTimer::timeout, this, &MainWindow::updateOpenDevices);
  connect(m_openTimer, &QTimer::timeout, this, &MainWindow::updateBenchChanged);
  m_openTimer->start();
}

// Add device, Devices and the views on the toolbar.
void MainWindow::fillViewToolbar()
{
  toolBarDMM->insertAction(toolBarDMM->actions().value(0), m_sidebarAction);
  auto *plusIcon = new PlusIconEngine("qtdmm-dmm");   // QIcon owns it
  m_addDeviceAction = new QAction(QIcon(plusIcon), tr("&Add device..."), this);
  m_addDeviceAction->setObjectName("action_AddDevice");
  m_addDeviceAction->setToolTip(tr("Add device: a meter, a sensor or a calculated value"));
  m_addDeviceAction->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Add device</span></p>"
                                     "<p>Step by step: how the meter is connected, which one it is, and whether it "
                                     "goes into this window or a new one. It is kept in My devices.</p></body></html>"));
  connect(m_addDeviceAction, &QAction::triggered, this, [this] { addDevice(); });
  toolBarDMM->insertAction(m_sidebarAction, m_addDeviceAction);

  // the project, second: the arrow makes one, opens one, takes one of the
  // last ones or closes the open one
  m_projectAction = new QAction(QIcon::fromTheme("document-open", style()->standardIcon(QStyle::SP_DirOpenIcon)),
                                tr("Project"), this);
  m_projectAction->setObjectName("action_ProjectBasket");
  m_projectAction->setToolTip(projectTip());
  // [E 09.11.] with a project its window, without one a new project (whose
  // window then shows); pressed while the window shows
  m_projectAction->setCheckable(true);
  connect(m_basketAction, &QAction::toggled, this, &MainWindow::updateEmptyStart);
  connect(m_projectAction, &QAction::triggered, this, [this]
  {
    if (m_basket->folder().isEmpty())
    {
      // a new one: asked for with this button, its window shows
      m_basket->newAction()->trigger();
      if (!m_basket->folder().isEmpty())
        m_basketAction->setChecked(true);
    }
    else
      m_basketAction->toggle();
    m_projectAction->setChecked(m_basketAction->isChecked());
  });
  connect(m_basketAction, &QAction::toggled, m_projectAction, &QAction::setChecked);
  m_projectAction->setChecked(m_basketAction->isChecked());
  toolBarDMM->insertAction(m_sidebarAction, m_projectAction);
  addViewMenu(m_projectAction, [this](QMenu *menu)
  {
    menu->addAction(m_basket->newAction());
    menu->addAction(m_basket->openAction());
    // the bench, as in the sidebar's menu of its node; without a device
    // only the project [E 25.11.]
    if (!m_wid->devices()->list().isEmpty())
    {
      menu->addSeparator();
      for (QAction *a : std::as_const(m_benchMenuActions))
        if (a)
          menu->addAction(a);
        else
          menu->addSeparator();
    }
    // the default project among them only once there are others
    QStringList dirs = recentProjects().list();
    if (!projectShown())
      dirs.clear();
    dirs = dirs.mid(0, 10);
    // the default project too, not only when it was opened last [E 29.11.]
    if (const QString def = ProjectFolder::defaultProject();
        !dirs.isEmpty() && !dirs.contains(def) && QFileInfo(def).isDir())
      dirs << def;
    // an empty default project is no way back: nothing in it [E 29.11.]
    dirs.removeIf([this](const QString &dir)
                  { return ProjectFolder::isDefault(dir) && dir != m_basket->folder() && projectBenches(dir).isEmpty(); });
    if (!dirs.isEmpty())
      menu->addSeparator();
    // one of them open: radio buttons, no numbers [E 29.11.]
    auto *group = new QActionGroup(menu);
    group->setExclusive(true);
    for (const QString &dir : std::as_const(dirs))
    {
      const QString name = BasketWidget::projectName(dir).replace('&', "&&");
      QAction *a = menu->addAction(name);
      a->setToolTip(QDir::toNativeSeparators(dir));
      a->setCheckable(true);
      group->addAction(a);
      a->setChecked(dir == m_basket->folder());
      a->setEnabled(QFileInfo(dir).isDir());
      connect(a, &QAction::triggered, this, [this, dir]
      {
        if (dir == m_basket->folder())
        {
          m_basketAction->setChecked(true);
          return;
        }
        if (!leaveProject(BasketWidget::Leave::Open))
          return;
        m_basket->setFolder(dir);
        openProjectBench();
      });
    }
    // closing goes back to the default project: none to close there
    if (!m_basket->folder().isEmpty() && !ProjectFolder::isDefault(m_basket->folder()))
    {
      menu->addSeparator();
      menu->addAction(m_basket->closeAction());
    }
    menu->setToolTipsVisible(true);
  });

  toolBarDMM->insertSeparator(action_Connect);
  toolBarDMM->addSeparator();
  toolBarDMM->addAction(m_displayAction);
  toolBarDMM->addAction(m_meterAction);
  toolBarDMM->addAction(m_poincareAction);
  toolBarDMM->addAction(m_xyAction);
  toolBarDMM->addAction(m_histogramAction);
  toolBarDMM->addAction(m_heatmapAction);
  toolBarDMM->addAction(action_Graph);
  toolBarDMM->addAction(m_readingsAction);
  // Python scripts that drive the bench: run, stop, new; their output in a window of its own
  m_scriptsMenu = new ScriptsMenu(m_session->host()->scripts(), m_wid->settings(),
                                  [this] { return m_basket->folder(); }, this);
  // F5 on a logic node's script: the nodes running it start anew
  m_scriptsMenu->setNodeRestart([this](const QString &path)
  {
    int n = 0;
    for (MeterController *ctl : m_session->controllers())
      if (NodeRunner *runner = NodeRunner::of(ctl))
        if (const auto *node = dynamic_cast<const ScriptNode *>(runner->node());
            node && QFileInfo(node->scriptPath()) == QFileInfo(path))
        {
          runner->reset();
          ++n;
        }
    return n;
  });
  m_scriptsAction = m_scriptsMenu->menuAction();
  m_scriptsAction->setIcon(QIcon::fromTheme("text-x-python"));
  m_scriptsAction->setText(tr("Scripts"));
  m_scriptsAction->setObjectName("action_Scripts");
  m_scriptsAction->setToolTip(tr("Python scripts that drive the bench: run, stop, write a new one"));
  toolBarDMM->addSeparator();
  toolBarDMM->addAction(m_scriptsAction);
  if (auto *button = qobject_cast<QToolButton *>(toolBarDMM->widgetForAction(m_scriptsAction)))
    button->setPopupMode(QToolButton::InstantPopup);
  // the scripts put on the toolbar: right after the Scripts button
  connect(m_scriptsMenu, &ScriptsMenu::buttonsChanged, this, &MainWindow::placeScriptButtons);
  // the project's scripts come and go with the project
  connect(m_basket, &BasketWidget::folderChanged, m_scriptsMenu, &ScriptsMenu::updateButtons);
  connect(m_scriptsMenu, &ScriptsMenu::scriptsChanged, m_basket, &BasketWidget::refresh);
  connect(m_scriptsMenu, &ScriptsMenu::settingsRequested, m_wid, &InstanceWidget::configScriptsSLOT);
  connect(m_scriptsMenu->editor(), &ScriptEditor::optionsChanged, m_wid, &InstanceWidget::updateScriptPage);
  connect(m_wid, &InstanceWidget::configChanged, m_scriptsMenu, &ScriptsMenu::applySettings);
  m_scriptsMenu->updateButtons();
  connect(m_displayAction, &QAction::toggled, this, &MainWindow::storeDisplaySLOT);

  // a click shows or hides the views of the kind, the arrow lists them; the
  // table is one window, without an arrow
  addViewMenu(m_displayAction, [this](QMenu *menu)
  {
    for (auto it = m_panelWins.cbegin(); it != m_panelWins.cend(); ++it)
      if (const FrontPanel *panel = panelOf(it.value()); panel && panel->controller())
      {
        addViewEntry(menu, it.value(), it.value()->windowTitle());
        for (QMdiSubWindow *f : m_functionWins.values(it.key()))
          addViewEntry(menu, f, f->windowTitle());
      }
  });
  addViewMenu(m_meterAction, [this](QMenu *menu)
  {
    for (QMdiSubWindow *win : meterWindows())
      addViewEntry(menu, win, viewName(win, meterViewOf(win)->value()));
    menu->addSeparator();
    connect(menu->addAction(tr("&New...")), &QAction::triggered, m_newMeterAction, &QAction::trigger);
  });
  addViewMenu(m_poincareAction, [this](QMenu *menu)
  {
    for (QMdiSubWindow *win : poincareWindows())
      addViewEntry(menu, win, viewName(win, poincareViewOf(win)->value()));
    menu->addSeparator();
    connect(menu->addAction(tr("&New...")), &QAction::triggered, m_newPoincareAction, &QAction::trigger);
  });
  addViewMenu(m_xyAction, [this](QMenu *menu)
  {
    for (QMdiSubWindow *win : xyWindows())
      addViewEntry(menu, win, win->windowTitle());
    menu->addSeparator();
    connect(menu->addAction(tr("&New...")), &QAction::triggered, m_newXYAction, &QAction::trigger);
  });
  addViewMenu(m_histogramAction, [this](QMenu *menu)
  {
    for (QMdiSubWindow *win : histogramWindows())
      addViewEntry(menu, win, viewName(win, histogramViewOf(win)->value()));
    menu->addSeparator();
    connect(menu->addAction(tr("&New...")), &QAction::triggered, m_newHistogramAction, &QAction::trigger);
  });
  addViewMenu(m_heatmapAction, [this](QMenu *menu)
  {
    for (QMdiSubWindow *win : heatmapWindows())
      addViewEntry(menu, win, win->windowTitle());
    if (!m_session->controllers().isEmpty())
    {
      menu->addSeparator();
      connect(menu->addAction(tr("S&ources...")), &QAction::triggered, this,
              [this] { editSources(ValueMenu::View::Heatmap, nullptr, nullptr, nullptr, nullptr, heatmapViewOf(m_heatmapWin)); });
    }
    menu->addSeparator();
    connect(menu->addAction(tr("&New...")), &QAction::triggered, m_newHeatmapAction, &QAction::trigger);
  });
  addViewMenu(action_Graph, [this](QMenu *menu)
  {
    for (QMdiSubWindow *win : graphWindows())
      addViewEntry(menu, win, win->windowTitle());
    if (m_graphSources->isVisible())
      menu->addAction(m_graphSources);
    menu->addSeparator();
    connect(menu->addAction(tr("&New...")), &QAction::triggered, m_newGraphAction, &QAction::trigger);
  });
  // no value yet: the click is the way to choose one; the others of the
  // kind follow the button
  auto kindClicked = [this](QAction *action, const std::function<QList<QMdiSubWindow *>()> &windows,
                            const std::function<bool()> &choose)
  {
    connect(action, &QAction::triggered, this, [this, action, windows, choose](bool on)
    {
      if (on && !choose())
      {
        action->setChecked(false);
        return;
      }
      for (QMdiSubWindow *win : windows())
        if (m_added.contains(win))
        {
          win->setVisible(on);
          if (on)
            growFor(win);
        }
      m_arranger->arrange();
    });
  };
  kindClicked(action_Graph, [this] { return graphWindows(); }, [] { return true; });
  kindClicked(m_meterAction, [this] { return meterWindows(); }, [this]
  {
    const bool none = meterWindows().size() == 1 && meterViewOf(m_meterWin)->value().source.isEmpty();
    return !none || m_session->controllers().isEmpty() || editSources(ValueMenu::View::Meter, meterViewOf(m_meterWin));
  });
  kindClicked(m_poincareAction, [this] { return poincareWindows(); }, [this]
  {
    const bool none = poincareWindows().size() == 1 && poincareViewOf(m_poincareWin)->value().source.isEmpty();
    return !none || m_session->controllers().isEmpty()
           || editSources(ValueMenu::View::Poincare, nullptr, poincareViewOf(m_poincareWin));
  });
  kindClicked(m_xyAction, [this] { return xyWindows(); }, [this]
  {
    const XYView *view = m_xyViews.value(m_xyPlot);
    const bool none = view->xValue().source.isEmpty() || view->yValue().source.isEmpty();
    return !none || m_session->controllers().isEmpty() || editXYSources(m_xyViews.value(m_xyPlot));
  });
  kindClicked(m_histogramAction, [this] { return histogramWindows(); }, [this]
  {
    const bool none = histogramViewOf(m_histogramWin)->value().source.isEmpty();
    return !none || m_session->controllers().isEmpty()
           || editSources(ValueMenu::View::Histogram, nullptr, nullptr, nullptr, histogramViewOf(m_histogramWin));
  });
  kindClicked(m_heatmapAction, [this] { return heatmapWindows(); }, [this]
  {
    const HeatmapView *view = heatmapViewOf(m_heatmapWin);
    const bool none = view->value(0).source.isEmpty() || view->value(1).source.isEmpty() || view->value(2).source.isEmpty();
    return !none || m_session->controllers().isEmpty()
           || editSources(ValueMenu::View::Heatmap, nullptr, nullptr, nullptr, nullptr, heatmapViewOf(m_heatmapWin));
  });
}

void MainWindow::addViewMenu(QAction *action, const std::function<void(QMenu *)> &fill)
{
  auto *button = qobject_cast<QToolButton *>(toolBarDMM->widgetForAction(action));
  if (!button)
    return;
  auto *menu = new QMenu(button);
  connect(menu, &QMenu::aboutToShow, this, [menu, fill]
  {
    menu->clear();
    fill(menu);
  });
  button->setMenu(menu);
  button->setPopupMode(QToolButton::MenuButtonPopup);
}

void MainWindow::addViewEntry(QMenu *menu, QMdiSubWindow *win, const QString &name)
{
  QAction *entry = menu->addAction(QString(name).replace('&', "&&"));
  entry->setCheckable(true);
  entry->setChecked(!win->isHidden());
  connect(entry, &QAction::toggled, this, [this, win](bool on)
  {
    // the windows with an action of their own through it, it follows them
    for (QAction *a : { m_meterAction, m_poincareAction, m_xyAction, m_histogramAction, m_heatmapAction, action_Graph })
      if (a->property("window").value<QObject *>() == win)
      {
        a->setChecked(on);
        m_arranger->arrange();
        return;
      }
    win->setVisible(on);
    if (on)
      growFor(win);
    m_arranger->arrange();
  });
}

QString MainWindow::viewName(const QMdiSubWindow *win, const ValueRef &value) const
{
  // several of a kind: which is which
  const MeterController *ctl = m_session->controller(value.source);
  return ctl ? QString("%1 · %2").arg(win->windowTitle(), ctl->deviceName()) : win->windowTitle();
}

// Arrange: the arrangement, title bars, workspaces; returns Load and Save workspace for the keys.
QList<QAction *> MainWindow::createArrangeMenu()
{
  // arrangement: automatic (displays on top or on the left), fixed or free,
  // title bars on/off
  auto *arrangeGroup = new QActionGroup(this);
  auto arrangeAction = [this, arrangeGroup](const QString &text, MdiArranger::Mode mode, const QString &whatsThis)
  {
    auto *a = new QAction(text, arrangeGroup);
    a->setCheckable(true);
    a->setWhatsThis(whatsThis);
    connect(a, &QAction::triggered, this, [this, mode] { m_arranger->setMode(mode); });
    return a;
  };
  const QString arrangeHint = tr("<p>Drag a divider between two windows to share the space differently. "
                                 "Ctrl+drag a window (or drag its title bar) onto another one to swap them.</p>");
  m_arrangeTop = arrangeAction(tr("Displays on &top"), MdiArranger::DisplaysOnTop,
                               tr("<html><head/><body><p><span style=\" font-weight:600;\">Displays on top</span></p>"
                                  "<p>The displays share a strip at the top, the graph takes the rest and the "
                                  "readings table a column on the right; everything follows the window size."
                                  "</p>%1</body></html>").arg(arrangeHint));
  m_arrangeLeft = arrangeAction(tr("Displays on the &left"), MdiArranger::DisplaysOnLeft,
                                tr("<html><head/><body><p><span style=\" font-weight:600;\">Displays on the left</span></p>"
                                   "<p>The displays share a column on the left, the graph and the readings table "
                                   "take the rest; everything follows the window size.</p>%1</body></html>")
                                  .arg(arrangeHint));
  m_arrangeFixed = arrangeAction(tr("F&ixed"), MdiArranger::Fixed,
                                 tr("<html><head/><body><p><span style=\" font-weight:600;\">Fixed</span></p>"
                                    "<p>Keeps the layout as it is: from Displays on top or on the left as they "
                                    "are, from Free the windows snap into a grid made from their positions. "
                                    "A window shown later gets a place at the edge.</p>%1</body></html>")
                                   .arg(arrangeHint));
  m_arrangeFree = arrangeAction(tr("&Free"), MdiArranger::Free,
                                tr("<html><head/><body><p><span style=\" font-weight:600;\">Free</span></p>"
                                   "<p>Place and size the windows as you like; Ctrl+drag moves a window, "
                                   "also one without title bar.</p></body></html>"));

  m_titleBars = new QAction(tr("&Hide title bars"), this);
  m_titleBars->setObjectName("action_TitleBars");
  m_titleBars->setCheckable(true);
  m_titleBars->setShortcut(QKeySequence("F10"));
  m_titleBars->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Hide title bars</span></p>"
                               "<p>Windows without title bar sit flush next to each other. Right-click the display "
                               "or the meter for the window's menu; Ctrl+drag moves a window, in the arranged modes onto "
                               "another one to swap them."
                               "</p></body></html>"));
  connect(m_titleBars, &QAction::triggered, m_arranger, &MdiArranger::setTitleBarsHidden);
  // a switch over every mode: the layout as it is, as a front panel
  m_lockLayout = new QAction(tr("Loc&k layout"), this);
  m_lockLayout->setObjectName("action_LockLayout");
  m_lockLayout->setCheckable(true);
  m_lockLayout->setShortcut(QKeySequence("Ctrl+L"));
  m_lockLayout->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Lock layout</span></p>"
                                "<p>The windows as a front panel: sidebar, toolbar and title bars go, the windows "
                                "can be neither moved, resized nor closed. The meter keys, the graph and the display's "
                                "menu still work. Ctrl+L or the display's menu unlocks it. With F11 it fills the screen."
                                "</p></body></html>"));
  connect(m_lockLayout, &QAction::toggled, this, &MainWindow::setLayoutLocked);
  addAction(m_lockLayout);   // Ctrl+L also with the toolbar hidden
  connect(m_arranger, &MdiArranger::changed, this, &MainWindow::syncArrangeActions);

  m_arrangeMenu = new QMenu(tr("&Arrange"), this);
  m_arrangeMenu->addAction(m_arrangeTop);
  m_arrangeMenu->addAction(m_arrangeLeft);
  m_arrangeMenu->addAction(m_arrangeFixed);
  m_arrangeMenu->addAction(m_arrangeFree);
  m_arrangeMenu->addSeparator();
  m_arrangeMenu->addAction(m_titleBars);
  m_arrangeMenu->addAction(m_lockLayout);
  m_arrangeMenu->addSeparator();
  // the bench's file: in the sidebar's menu of the node Bench and in the
  // Project menu; Arrange keeps the arranging
  QAction *loadWs = new QAction(QIcon::fromTheme("document-open"), tr("&Load bench..."), this);
  loadWs->setObjectName("action_LoadWorkspace");
  loadWs->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Load bench</span></p>"
                          "<p>Takes a set-up saved with <i>Save bench</i>: the devices connected (others "
                          "close), which windows are shown with which values, the "
                          "arrangement, title bars, toolbar, design and the size of the main window. A device "
                          "missing in My devices is added back from the file.</p></body></html>"));
  connect(loadWs, &QAction::triggered, this, &MainWindow::loadWorkspace);
  // filled from the file each time: another QtDMM may have added one
  m_recentMenu = new QMenu(tr("&Recent benches"), this);
  m_recentMenu->setIcon(QIcon::fromTheme("document-open-recent"));
  m_recentMenu->setObjectName("menu_RecentWorkspaces");
  connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentWorkspaces);
  m_saveBench = new QAction(QIcon::fromTheme("document-save"), tr("&Save bench"), this);
  m_saveBench->setObjectName("action_SaveBench");
  m_saveBench->setShortcut(QKeySequence::Save);
  m_saveBench->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Save bench</span></p>"
                               "<p>Writes the set-up into the file of the bench in use, with a new picture of the "
                               "windows; a bench not saved yet asks for its name first, as <i>Save bench "
                               "as</i>. A star after the bench's name in the sidebar: it differs from its "
                               "file.</p></body></html>"));
  connect(m_saveBench, &QAction::triggered, this, &MainWindow::saveBench);
  QAction *saveWs = m_saveBenchAs = new QAction(QIcon::fromTheme("document-save-as"), tr("Save bench &as..."), this);
  saveWs->setObjectName("action_SaveWorkspace");
  saveWs->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Save bench as</span></p>"
                          "<p>Writes the set-up to a file, under a name and a description, with a picture of "
                          "the windows: the devices connected (a copy of their entries in My devices), which "
                          "windows are shown with which values, the arrangement, "
                          "title bars, toolbar, design and the size of the main window.</p></body></html>"));
  connect(saveWs, &QAction::triggered, this, [this] { saveWorkspace(); });
  QAction *newBench = m_newBench = new QAction(QIcon::fromTheme("document-new"), tr("New &empty bench"), this);
  newBench->setObjectName("action_NewEmptyBench");
  newBench->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">New empty bench</span></p>"
                            "<p>Switches the outputs of supplies and generators off, closes every device and "
                            "starts the windows anew; an open project stays open. A changed bench and "
                            "recordings not saved are asked about first. <i>Save bench</i> then asks for the "
                            "new bench's name.</p></body></html>"));
  connect(newBench, &QAction::triggered, this, &MainWindow::newEmptyBench);
  auto *moveMenu = new QMenu(tr("Move bench to &project"), this);
  moveMenu->setToolTipsVisible(true);
  connect(moveMenu, &QMenu::aboutToShow, this, [this, moveMenu] { fillMoveBenchMenu(moveMenu); });
  m_benchIntoProject = moveMenu->menuAction();
  m_benchIntoProject->setObjectName("action_BenchIntoProject");
  m_benchIntoProject->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Move bench to "
                                      "project</span></p><p>Moves the bench into a new project or another one and "
                                      "opens that: its file goes into the project's benches (no copy stays); a bench "
                                      "not saved yet goes along and is saved there.</p></body></html>"));
  m_benchMenuActions = { m_saveBench, saveWs, newBench, nullptr, loadWs, m_recentMenu->menuAction(), nullptr, m_benchIntoProject };
  // the same at the sidebar's Recent benches and its node Bench
  m_sidebar->setWorkspaceActions({ loadWs, saveWs, m_benchIntoProject });
  m_sidebar->setBenchActions(m_benchMenuActions);
  m_benchActions << loadWs << m_saveBench << saveWs << newBench << m_benchIntoProject << m_recentMenu->menuAction();
  QAction *arrangeButton = m_arrangeMenu->menuAction();
  arrangeButton->setIcon(QIcon::fromTheme("qtdmm-arrange"));
  arrangeButton->setToolTip(tr("Arrange the windows"));
  // on the right, next to the menu button: it arranges the whole window,
  // not the meter
  toolBarMenu->insertAction(action_Menu, arrangeButton);
  if (auto *button = qobject_cast<QToolButton *>(toolBarMenu->widgetForAction(arrangeButton)))
    button->setPopupMode(QToolButton::InstantPopup);
  return { m_saveBench, saveWs, newBench, loadWs, m_benchIntoProject };
}

// Design: the colour designs of the window.
void MainWindow::createDesignMenu()
{
  // colour designs of the window (the LCD tint and the meter style are
  // settings of their own)
  m_designMenu = new QMenu(tr("D&esign"), this);
  auto *designGroup = new QActionGroup(this);
  for (auto [d, text] : { std::pair{Designs::System, tr("&System")}, std::pair{Designs::Silver, tr("&Light")},
                          std::pair{Designs::Dark, tr("&Dark")}, std::pair{Designs::BrushedMetal, tr("Light &Metal")},
                          std::pair{Designs::DarkMetal, tr("Dark Me&tal")} })
  {
    QAction *a = m_designMenu->addAction(text);
    a->setCheckable(true);
    a->setData(int(d));
    designGroup->addAction(a);
    connect(a, &QAction::triggered, this, [this, d = d] { setDesign(d); });
  }
}

// The readings dot, the connection and the info field, and what feeds them.
void MainWindow::createStatusBar()
{
  // elided: a long message must not push the emergency off out of the window
  m_error = new ElidedLabel(statusBar());
  m_error->setFrameStyle(QFrame::Panel | QFrame::Sunken);
  statusBar()->addWidget(m_error, 20);
  m_error->setLineWidth(1);

  m_info = new ElidedLabel(statusBar());
  m_info->setFrameStyle(QFrame::Panel | QFrame::Sunken);
  statusBar()->addWidget(m_info, 10);
  m_info->setLineWidth(1);

  // scripts that control outputs over SCPI: shown while there are any
  m_remoteLabel = new QLabel(statusBar());
  m_remoteLabel->setObjectName("remoteLabel");
  m_remoteLabel->setToolTip(tr("SCPI clients that set or switched outputs. When one disconnects, the outputs it "
                               "switched on go off again (unless it sent QTDMM:REMote:HOLD ON)."));
  m_remoteLabel->hide();
  statusBar()->addPermanentWidget(m_remoteLabel);
  ScpiServer *scpi = m_session->host()->scpi();
  connect(scpi, &ScpiServer::remoteClientsChanged, m_remoteLabel, [this](int n)
  {
    m_remoteLabel->setText(tr("Remote control: %n script(s)", nullptr, n));
    m_remoteLabel->setVisible(n > 0);
  });
  connect(scpi, &ScpiServer::remoteOutputsOff, this, [this](int n)
  {
    statusBar()->showMessage(tr("A script disconnected: %n output(s) it switched on are off", nullptr, n), 8000);
  });

  // the emergency off: red, at the right, while a device with outputs
  // (power supply, generator, load, relay card) is open; Ctrl+Pause from every window
  m_allOffButton = new QToolButton(statusBar());
  m_allOffButton->setObjectName("allOffButton");
  // the same word as on the fronts; "All off" there spares exempted relays
  m_allOffButton->setText(QCoreApplication::translate("PsuFrontPanel", "E-Stop"));
  m_allOffButton->setToolTip(tr("The emergency off (Ctrl+Pause): every output of all power supplies, generators, loads and "
                                "relay cards, also those set by a logic node and relays exempted from “All off”"));
  m_allOffButton->setStyleSheet(ControlBar::keyColour(QColor(0xc8, 0x20, 0x20), Qt::white)
                                + QStringLiteral(" QToolButton { font-weight: bold; padding: 1px 8px; }"));
  m_allOffButton->setVisible(OutputRegistry::instance().count() > 0);
  connect(m_allOffButton, &QToolButton::clicked, this, &MainWindow::allOutputsOff);
  connect(&OutputRegistry::instance(), &OutputRegistry::changed, m_allOffButton,
          [this] { m_allOffButton->setVisible(OutputRegistry::instance().count() > 0); });
  // red until the device says so, or is closed: switched off at the device
  m_offWarning = new ElidedLabel(statusBar());
  m_offWarning->setLeast(90);
  m_offWarning->setObjectName("offWarning");
  m_offWarning->setStyleSheet("background: #c82020; color: white; font-weight: bold; padding: 1px 6px;");
  m_offWarning->setToolTip(tr("This device did not answer that its output is off: switch it off at the device. QtDMM goes on "
                              "sending the command and takes this away when the device confirms it."));
  m_offWarning->hide();
  statusBar()->addPermanentWidget(m_offWarning);
  // the field as the context: the registry outlives the window, its devices go after the status line
  OutputRegistry *outputs = &OutputRegistry::instance();
  connect(outputs, &OutputRegistry::allOffLate, m_offWarning, [this]
  {
    showOffPending();
    endStatusMessage(m_offMessage);   // not any more: the red field says it
  });
  connect(outputs, &OutputRegistry::allOffConfirmed, m_offWarning, [this](int n)
  {
    m_offWarning->hide();
    m_offWarning->clear();
    // one that never says so is not claimed to be off
    if (const QStringList sent = outputNames(OutputRegistry::instance().unconfirming()); !sent.isEmpty())
      showOffMessage(tr("Off sent, not confirmed: %1").arg(sent.join(", ")), 10000);
    else
      showOffMessage(n == 1 ? tr("All outputs off") : tr("All outputs off, %1 devices").arg(n), 6000);
  });
  // the E-Stop on a device's card: said for that device
  connect(outputs, &OutputRegistry::stopConfirmed, m_offWarning, [this](QObject *device)
  {
    const QString name = outputNames({ device }).value(0);
    if (OutputRegistry::instance().unconfirming().contains(device))
      showOffMessage(tr("Off sent, not confirmed: %1").arg(name), 10000);
    else
      showOffMessage(tr("%1: all outputs off").arg(name), 6000);
  });
  connect(outputs, &OutputRegistry::switchedOn, m_offWarning, [this] { endStatusMessage(m_offMessage); });
  // one of several confirmed, closed or switched on again: no longer named
  auto refresh = [this]
  {
    if (!m_offWarning->isHidden())
      showOffPending();
  };
  connect(outputs, &OutputRegistry::changed, m_offWarning, refresh);
  connect(outputs, &OutputRegistry::offPendingChanged, m_offWarning, refresh);

  m_remoteLock = new QToolButton(statusBar());
  m_remoteLock->setObjectName("remoteLock");
  m_remoteLock->setText(tr("Remote control locked"));
  m_remoteLock->setToolTip(tr("Since the emergency off SCPI clients may not set or switch on outputs, nor start scripts. "
                              "Click to allow it again."));
  m_remoteLock->setVisible(scpi->remoteLocked());
  statusBar()->addPermanentWidget(m_remoteLock);
  connect(m_remoteLock, &QToolButton::clicked, scpi, &ScpiServer::unlockRemote);
  connect(scpi, &ScpiServer::remoteLockedChanged, m_remoteLock, &QWidget::setVisible);
  addFileProgress(m_import, tr("Load %p %"), tr("Cancel loading: the graph stays as it is"));
  addFileProgress(m_wid->exporter(), tr("Export %p %"), tr("Cancel the export: no file is written"));
  connect(m_wid, &InstanceWidget::emergencyOff, this, &MainWindow::allOutputsOff);
  // right of these: it must not move under the mouse when they appear
  statusBar()->addPermanentWidget(m_allOffButton);
  // no shortcut: Qt blocks those of a window behind a modal dialog (R26-08)
  qApp->installEventFilter(new EmergencyKey([this] { allOutputsOff(); }, m_offWarning));

  // the toolbar on and off: the way back with the mouse, always there
  m_toolbarButton = new QToolButton(statusBar());
  m_toolbarButton->setObjectName("toolbarButton");
  m_toolbarButton->setAutoRaise(true);
  statusBar()->addPermanentWidget(m_toolbarButton);
  connect(m_toolbarButton, &QToolButton::clicked, m_toolbars, &QAction::trigger);
  connect(m_toolbars, &QAction::toggled, this, &MainWindow::updateToolbarButton);
  updateToolbarButton();

  // a locked layout: a lock at the very right, a click asks to unlock
  m_lockButton = new QToolButton(statusBar());
  m_lockButton->setObjectName("lockButton");
  m_lockButton->setAutoRaise(true);
  m_lockButton->setIcon(QIcon::fromTheme(QStringLiteral("object-locked")));   // in the built-in sets, light and dark
  m_lockButton->setToolTip(tr("The layout is locked: click to unlock it"));
  m_lockButton->hide();
  statusBar()->addPermanentWidget(m_lockButton);
  connect(m_lockButton, &QToolButton::clicked, this, &MainWindow::askUnlockLayout);

  // the SCPI server and HiSLIP are in the sidebar (Services), not here
  connect(m_wid, &InstanceWidget::servicesChanged, this, &MainWindow::updateServices);

  // messages such as the permission hint span several lines; the status bar
  // shows the first one and keeps the rest in the tooltip
  m_errorAge.setSingleShot(true);
  m_errorAge.setInterval(30000);
  connect(&m_errorAge, &QTimer::timeout, m_error, &ElidedLabel::clear);
  connect(m_wid, &InstanceWidget::error, this, [this](const QString &text)
  {
    // what a device says of the emergency off ("still on: Relay 7") is news
    // the "Switching all outputs off ..." must not cover
    if (!OutputRegistry::instance().offPending().isEmpty())
      endStatusMessage(m_offMessage);
    // a hint of several lines (what to do about a permission) stays until the next message
    const bool several = text.contains('\n');
    showStatus(text.section('\n', 0, 0), several ? plainText(text) : QString(), several);
  });
  connect(m_wid, &InstanceWidget::fileMessage, this, [this](const QString &text, const QString &path)
          { showStatus(text, plainText(QDir::toNativeSeparators(path)), false); });
  connect(m_wid, &InstanceWidget::info, this, [this](const QString &text)
  {
    // without a device Live says nothing
    if (m_session->controllers().isEmpty() && m_wid->recordingState() == RecordingStore::Live)
      return;
    m_info->setFullText(text.section('\n', 0, 0));
    m_info->setToolTip(plainText(text.section('\n', 1)));
  });
  connect(m_wid, &InstanceWidget::useTextLabel, this, &MainWindow::setUseTextLabel);
  connect(m_wid, &InstanceWidget::iconSet, this, [](const QString &set)
          { Designs::setIconSet(Designs::iconSetFromName(set)); });
  connect(m_wid, &InstanceWidget::showDisplay, this, &MainWindow::showDisplaySLOT);
}

void MainWindow::placeScriptButtons()
{
  for (QAction *a : std::exchange(m_scriptButtons, {}))
    toolBarDMM->removeAction(a);
  for (QAction *a : m_scriptsMenu->buttons())
    if (a->property(ScriptsMenu::kToolbarProperty).toBool())
      m_scriptButtons << a;
  const QList<QAction *> bar = toolBarDMM->actions();
  QAction *before = bar.value(bar.indexOf(m_scriptsAction) + 1);   // none: at the end
  toolBarDMM->insertActions(before, m_scriptButtons);
  // their icons are all alike: the name always shows
  for (QAction *a : std::as_const(m_scriptButtons))
    if (auto *button = qobject_cast<QToolButton *>(toolBarDMM->widgetForAction(a)))
      button->setToolButtonStyle(toolBarDMM->toolButtonStyle() == Qt::ToolButtonIconOnly ? Qt::ToolButtonTextBesideIcon
                                                                                         : toolBarDMM->toolButtonStyle());
}

void MainWindow::createActions()
{
  // Connect and Reset act on the whole bench; one device by its context menu
  connect(action_Connect, &QAction::triggered, this, &MainWindow::connectBench);
  connect(action_Reset, &QAction::triggered, this, [this]
  {
    for (MeterController *ctl : m_session->controllers())
      ctl->resetMinMax();
  });
  connect(action_Start, &QAction::triggered, this, &MainWindow::startSLOT);
  // one button for both: a grey dot starts, the red square stops
  connect(action_Record, &QAction::triggered, this, &MainWindow::toggleRecordingSLOT);
  connect(action_Live, &QAction::triggered, this, [this]
  {
    m_wid->liveSLOT();
    updateRecorderActions();   // pressed again when the question was cancelled
  });
  connect(action_Stop, &QAction::triggered, m_wid, &InstanceWidget::stopSLOT);
  connect(action_Clear, &QAction::triggered, m_wid, &InstanceWidget::clearSLOT);
  connect(action_Print, &QAction::triggered, this, [this]
  {
    // the graph used last, else the first one
    if (QPointer<GraphView> graphView = pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin))
      m_wid->printWith([graphView](QPrinter *printer, const QString &title, const QString &comment)
      {
        if (graphView)
          graphView->graph()->print(printer, title, comment);
      });
  });
  connect(action_Import, &QAction::triggered, this, qOverload<>(&MainWindow::importRecording));
  connect(action_Configure, &QAction::triggered, m_wid, &InstanceWidget::configSLOT);
  // Shift+F8: the settings of the device chosen in the sidebar, as its context menu there
  connect(action_ConfigureDMM, &QAction::triggered, this, [this]
  {
    if (const QString id = m_sidebar->chosenDevice(); !id.isEmpty())
      deviceSettings(id, m_session->controller("device:" + id) != nullptr);
  });
  connect(actionConfigureRecorder, &QAction::triggered, m_wid, &InstanceWidget::configRecorderSLOT);
  connect(action_Quit, &QAction::triggered, this, &MainWindow::storeDisplaySLOT);
  // through closeEvent(): its question comes once
  connect(action_Quit, &QAction::triggered, this, [this]
  {
    if (close())
      qApp->quit();
  });
  connect(action_Direct_help, &QAction::triggered, m_wid, &InstanceWidget::helpSLOT);


}

// Actions that live only in the popup menu are not attached to any widget,
// so their shortcuts would be dead - adding them to the window fixes that.
void MainWindow::createExtraActions()
{
  // beside the windows, to look into a fault or attach to a report
  m_updateAction = new QAction(tr("Check for &updates..."), this);
  m_updateAction->setObjectName("action_CheckUpdates");
  m_updateAction->setVisible(UpdateCheck::enabled());
  m_updateAction->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Check for updates</span></p>"
                                  "<p>Looks whether a newer QtDMM is out and offers it.</p></body></html>"));
  m_logAction = new QAction(tr("&Log..."), this);
  m_logAction->setObjectName("action_Log");
  m_logAction->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Log</span></p>"
                               "<p>What QtDMM did: errors, connection states and messages of the program, with the "
                               "levels to show, a search and the export to attach to a report.</p></body></html>"));
  connect(m_logAction, &QAction::triggered, this, [this]
  {
    if (!m_logDlg)
      m_logDlg = new LogDlg(AppLog::instance(), this);
    m_logDlg->show();
    m_logDlg->raise();
    m_logDlg->activateWindow();
  });
  m_scpiTerminalAction = new QAction(tr("SCPI terminal..."), this);
  m_scpiTerminalAction->setObjectName("action_ScpiTerminal");
  m_scpiTerminalAction->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">SCPI terminal</span></p>"
                                        "<p>Talks SCPI with an instrument by hand: its address, the lines to send with "
                                        "their history, and what it answered.</p></body></html>"));
  connect(m_scpiTerminalAction, &QAction::triggered, this, [this] { showScpiTerminal(); });
  m_fullScreen = new QAction(tr("&Full screen"), this);
  m_fullScreen->setObjectName("action_FullScreen");
  m_fullScreen->setCheckable(true);
  m_fullScreen->setShortcut(QKeySequence("F11"));
  m_fullScreen->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Full screen</span></p>"
                                "<p>Use the whole screen for the instruments, e.g. on a lab monitor. The same key "
                                "again returns to the normal window.</p></body></html>"));
  connect(m_fullScreen, &QAction::toggled, this, &MainWindow::setFullScreen);

  m_toolbars = new QAction(tr("Hide &toolbar"), this);
  m_toolbars->setObjectName("action_Toolbars");
  m_toolbars->setCheckable(true);
  m_toolbars->setShortcut(QKeySequence("Ctrl+M"));
  m_toolbars->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Hide toolbar</span></p>"
                              "<p>More room for the instruments. The menu stays at hand with F7, the same key "
                              "again brings the toolbar back.</p></body></html>"));
  connect(m_toolbars, &QAction::toggled, this, &MainWindow::setToolbarsHidden);
  // hidden by hand (not by a workspace): say how it comes back, a pressed Ctrl+M is easily missed
  connect(m_toolbars, &QAction::triggered, this, [this](bool hidden)
  {
    if (hidden)
      QTimer::singleShot(0, this, &MainWindow::toolbarHiddenHint);
  });

  m_zoomIn = new QAction(tr("Zoom &in"), this);
  m_zoomIn->setObjectName("action_ZoomIn");
  m_zoomIn->setShortcuts({QKeySequence::ZoomIn, QKeySequence("Ctrl+=")});
  connect(m_zoomIn, &QAction::triggered, this, [this]
  {
    if (const GraphView *view = currentGraph())
      view->graph()->zoomBy(1.25);
  });
  m_zoomOut = new QAction(tr("Zoom &out"), this);
  m_zoomOut->setObjectName("action_ZoomOut");
  m_zoomOut->setShortcut(QKeySequence::ZoomOut);
  connect(m_zoomOut, &QAction::triggered, this, [this]
  {
    if (const GraphView *view = currentGraph())
      view->graph()->zoomBy(1 / 1.25);
  });
  m_zoomFit = new QAction(tr("Show &whole recording"), this);
  m_zoomFit->setObjectName("action_ZoomFit");
  m_zoomFit->setShortcut(QKeySequence("Ctrl+0"));
  connect(m_zoomFit, &QAction::triggered, this, [this]
  {
    if (const GraphView *view = currentGraph())
      view->graph()->zoomFit();
  });
  // a note in the graph at the newest reading, also while the graph has no focus
  m_noteAction = new QAction(tr("&Note in the graph..."), this);
  m_noteAction->setObjectName("action_Note");
  m_noteAction->setShortcut(QKeySequence("Ctrl+Shift+N"));
  m_noteAction->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Note in the graph</span></p>"
                                "<p>Sets a note at the newest reading: a flag with its title under the graph, "
                                "its text on a click. In the graph's context menu also where you clicked; "
                                "N in the graph does the same.</p></body></html>"));
  connect(m_noteAction, &QAction::triggered, this, [this]
  {
    if (GraphView *view = currentGraph())
      view->graph()->askNote();
  });
  m_copyImage = new QAction(tr("Cop&y graph image"), this);
  m_copyImage->setObjectName("action_CopyImage");
  m_copyImage->setShortcut(QKeySequence("Ctrl+Shift+C"));
  m_copyImage->setWhatsThis(tr("<html><head/><body><p><span style=\" font-weight:600;\">Copy graph image</span></p>"
                               "<p>Puts a picture of the graph on the clipboard, ready to paste into a "
                               "report or a chat.</p></body></html>"));
  connect(m_copyImage, &QAction::triggered, this, [this]
  {
    if (GraphView *view = currentGraph())
      view->graph()->copyImage();
  });

  // Space (Record) toggles the recorder; Start and Stop have neither a
  // button nor a key of their own any more
  addActions({action_Configure, action_ConfigureDMM, action_Direct_help, action_Help, action_Quit,
              m_displayAction, m_meterAction, m_readingsAction, m_poincareAction, m_histogramAction, m_heatmapAction, m_basketAction, m_titleBars,
              m_fullScreen, m_toolbars, m_zoomIn, m_zoomOut, m_zoomFit, m_copyImage, m_noteAction,
              // no buttons of their own: the keys stay, the graph's menu has them
              action_Connect, action_Reset, action_Record, action_Live, action_Clear,
              m_graphExport, action_Import, action_Print});
}

// Every command that may have a key, in the groups of the page Keyboard;
// the keys the user set (shortcuts.conf, all instances) replace the ones
// given above, and the tooltips name them
void MainWindow::createShortcuts(const QList<QAction *> &workspace)
{
  m_shortcuts = new ShortcutRegistry(this, QDir(m_wid->settings()->configDir()).filePath("shortcuts.conf"), this);
  const QString meter = tr("Meter"), recording = tr("Recording and graph"), windows = tr("Windows"),
                help = tr("Settings and help");
  for (QAction *a : { action_Connect, action_Reset, action_ConfigureDMM, m_addDeviceAction })
    m_shortcuts->add(a, meter);
  m_shortcuts->add(action_Record, recording, tr("Record / Stop"));
  for (QAction *a : { action_Live, action_Clear, m_zoomIn, m_zoomOut, m_zoomFit, m_copyImage, m_noteAction,
                      m_graphExport, action_Import, action_Print })
    m_shortcuts->add(a, recording);
  for (QAction *a : { m_sidebarAction, m_displayAction, m_meterAction, m_newMeterAction, action_Graph,
                      m_readingsAction, m_poincareAction, m_newPoincareAction, m_histogramAction, m_newHistogramAction,
                      m_heatmapAction, m_newHeatmapAction,
                      m_xyAction, m_newXYAction, m_resultsAction, m_newGraphAction, m_basketAction, m_titleBars, m_toolbars,
                      m_fullScreen })
    m_shortcuts->add(a, windows);
  for (QAction *a : workspace)
    m_shortcuts->add(a, windows);
  m_shortcuts->add(action_Configure, help, tr("Settings"));
  m_shortcuts->add(actionConfigureRecorder, help, tr("Recording settings"));
  for (QAction *a : { action_Help, action_Direct_help, m_logAction, action_About, action_Menu, action_Quit })
    m_shortcuts->add(a, help);
  m_shortcuts->load();
  // Record names its key in a tooltip of its own
  connect(m_shortcuts, &ShortcutRegistry::changed, this, &MainWindow::updateRecorderActions);
  m_wid->settingsDialog()->keyboardPage()->setRegistry(m_shortcuts);
}

void MainWindow::addViewMenu(QMenu *menu, GraphCommon *plot, const QString &name, const std::function<void()> &saveAs,
                             const std::function<void()> &print)
{
  // the same in every graph (tmp/redesign/kontextmenue_ansicht_daten.md)
  QMenu *view = menu->addMenu(tr("&View"));
  QAction *hold = view->addAction(tr("&Hold"));
  hold->setCheckable(true);
  hold->setChecked(plot->hold());
  connect(hold, &QAction::toggled, plot, [plot](bool on) { plot->setHold(on); });
  connect(view->addAction(tr("&Copy")), &QAction::triggered, plot, [plot] { plot->copyImage(); });
  if (!m_basket->folder().isEmpty())
    connect(view->addAction(tr("&Save")), &QAction::triggered, plot, [this, plot, name] { savePictureToProject(plot, name); });
  connect(view->addAction(tr("Save &as...")), &QAction::triggered, plot, [saveAs] { saveAs(); });
  connect(view->addAction(tr("&Print...")), &QAction::triggered, plot, [print] { print(); });
}

void MainWindow::addPlotViewMenu(QMenu *menu, GraphCommon *plot, const QString &name)
{
  addViewMenu(menu, plot, name, [this, plot, name] { savePlotAs(plot, name); },
              [this, plot, name]
              {
                m_wid->printWith([plot = QPointer<GraphCommon>(plot)](QPrinter *printer, const QString &title, const QString &comment)
                {
                  if (plot)
                    plot->print(printer, title, comment);
                }, stampedName(name) + ".pdf");
              });
}

void MainWindow::addPlotReset(QMenu *menu, GraphCommon *plot)
{
  connect(menu->addAction(tr("&Reset")), &QAction::triggered, plot, &GraphCommon::clear);
}

void MainWindow::addPanelColourMenu(QMenu *menu, QMdiSubWindow *win)
{
  QMenu *lcd = menu->addMenu(tr("Colour &scheme"));
  const std::pair<LcdWidget::LcdVariant, QString> variants[] = {
    { LcdWidget::Classic, tr("&Classic") }, { LcdWidget::BacklightBlue, tr("&Backlight blue") },
    { LcdWidget::Amber, tr("&Amber") }, { LcdWidget::HighContrast, tr("&High contrast") },
    { LcdWidget::Custom, tr("C&ustom (from the settings)") } };
  // this window's own (each function of an "x in 1" device its own), or those of the settings
  const QString source = lcdKey(win);
  auto *group = new QActionGroup(lcd);
  QAction *settings = lcd->addAction(tr("&Default"));
  settings->setCheckable(true);
  settings->setChecked(!m_panelLcd.contains(source));
  group->addAction(settings);
  connect(settings, &QAction::triggered, this, [this, source] { setPanelLcdVariant(source, std::nullopt); });
  lcd->addSeparator();
  for (const auto &[v, text] : variants)
  {
    QAction *a = lcd->addAction(text);
    a->setCheckable(true);
    a->setChecked(m_panelLcd.value(source, -1) == v);
    group->addAction(a);
    connect(a, &QAction::triggered, this, [this, source, v = v] { setPanelLcdVariant(source, v); });
  }
}

void MainWindow::addGraphMarkActions(QMenu *menu, GraphWidget *graph, int mark)
{
  // on a mark's flag: its note (words of the context GraphWidget)
  auto word = [](const char *text) { return QCoreApplication::translate("GraphWidget", text); };
  if (const QString photo = graph->markPhoto(mark); !photo.isEmpty())
    connect(menu->addAction(tr("Show &photo")), &QAction::triggered, this, [this, photo] { showPhoto(photo); });
  if (graph->markIsNote(mark) && graph->marksEditable())
    connect(menu->addAction(word("&Edit note...")), &QAction::triggered, graph, [graph, mark] { graph->editMark(mark); });
  if (graph->marksEditable())
    connect(menu->addAction(word("&Remove mark")), &QAction::triggered, graph, [graph, mark] { graph->removeMark(mark); });
}

void MainWindow::addGraphMenu(QMenu *menu, GraphView *graphView, const QPoint &globalPos)
{
  // the core menu (tmp/redesign/kontextmenue_einheitlich.md): what it shows,
  // its colours, what the click point means, recording, the switches in
  // "Display", the recording in "Data", the picture in "View"
  GraphWidget *graph = graphView->graph();
  GraphModel *model = graphView->model();
  auto word = [](const char *text) { return QCoreApplication::translate("GraphWidget", text); };
  if (!graphView->showsFile() && !m_session->controllers().isEmpty())
    connect(menu->addAction(tr("S&ources...")), &QAction::triggered, this, [this, graphView] { editGraphSources(graphView); });
  connect(menu->addAction(tr("&Load recording...")), &QAction::triggered, this, [this, graphView] { loadIntoGraph(graphView); });
  if (graphView->showsFile())
    connect(menu->addAction(tr("Back to the &device")), &QAction::triggered, graphView, &GraphView::closeFile);
  {
    // this graph's own colours, or those of the settings
    QMenu *variants = menu->addMenu(tr("Colour &scheme"));
    auto *group = new QActionGroup(variants);
    auto entry = [&](const QString &text, const QString &name)
    {
      QAction *a = variants->addAction(text);
      a->setCheckable(true);
      a->setChecked(model->variant() == name);
      group->addAction(a);
      connect(a, &QAction::triggered, graphView, [model, name] { model->setVariant(name); });
    };
    entry(tr("&Default"), QString());
    variants->addSeparator();
    for (GraphLook::Variant v : GraphLook::variants())
      entry(GraphLook::title(v), GraphLook::name(v));
  }
  menu->addSeparator();
  // at the click point: a note, the time cursors (a click sets A, Shift+click B)
  const qint64 at = graph->timeAt(globalPos);
  if (graph->store() && graph->marksEditable() && at >= 0)
  {
    QAction *note = menu->addAction(word("Note here..."));
    note->setShortcut(QKeySequence(Qt::Key_N));   // shown as a hint: N alone notes at the newest reading
    connect(note, &QAction::triggered, graph, [graph, at] { graph->askNote(at); });
  }
  if (at >= 0)
    for (int which : { 0, 1 })
      connect(menu->addAction(which == 0 ? word("Cursor A here") : word("Cursor B here")), &QAction::triggered, graph,
              [graph, which, at] { graph->setTimeCursor(which, at); });
  // only when they do something
  if (graph->zoomed())
    connect(menu->addAction(tr("&Undo zoom")), &QAction::triggered, graph, [graph] { graph->endZoom(true); });
  if (graph->timeCursor(0) >= 0 || graph->timeCursor(1) >= 0)
    connect(menu->addAction(tr("Remove &time cursors")), &QAction::triggered, graph, &GraphWidget::clearTimeCursors);
  menu->addSeparator();
  // recording, as the button does: only the devices whose values it shows
  const bool running = graph->store() && graph->store()->isRunning();
  if (running || (!graphView->showsFile() && action_Start->isEnabled()))
    connect(menu->addAction(running ? word("Stop recording") : word("Start recording")), &QAction::triggered, graphView,
            [this, graphView] { toggleGraphRecording(graphView); });
  if (!graphView->showsFile() && graph->store() && graph->store()->state() == RecordingStore::View)
    connect(menu->addAction(tr("Back to l&ive")), &QAction::triggered, graphView, [this, graphView] { graphToLive(graphView); });
  {
    // the recording; what is off in the window is off here
    QMenu *data = menu->addMenu(tr("D&ata"));
    for (QAction *shared : { m_graphToBasket, m_graphExport, m_labPlotLive })
    {
      QAction *a = data->addAction(shared->icon(), shared->text());
      a->setVisible(shared->isVisible());
      a->setEnabled(shared->isEnabled());
      connect(a, &QAction::triggered, shared, &QAction::trigger);
    }
    data->addSeparator();
    // this graph's: a file it shows closes; else, outside a recording, the
    // readings of the devices whose values it shows go (asked first when not
    // saved) - not the leading meter's, which another graph may show
    connect(data->addAction(tr("&Reset")), &QAction::triggered, graphView, [this, graphView] { resetGraph(graphView); });
  }
  addViewMenu(menu, graph, QStringLiteral("graph"), [this, graphView] { exportGraphImage(graphView); },
              [this] { action_Print->trigger(); });
}

void MainWindow::windowMenu(QMdiSubWindow *win, const QPoint &globalPos)
{
  // one frame for every window (tmp/redesign/kontextmenue_einheitlich.md):
  // Sources first, then the colour scheme, the window's own entries, the
  // picture of a graph, hiding or closing the window last
  QMenu menu(this);
  MeterView *meter = meterViewOf(win);
  const bool added = m_added.contains(win);
  PoincareView *plot = poincareViewOf(win);
  HistogramView *histogram = histogramViewOf(win);
  HeatmapView *heatmap = heatmapViewOf(win);
  XYView *xy = xyViewOf(win);
  FrontPanel *panel = panelOf(win);
  GraphView *graphView = graphViewOf(win);
  ResultsWidget *results = win == m_resultsWin ? m_results : nullptr;
  // a front panel goes with its device, also while the menu is open
  QPointer<QMdiSubWindow> window(win);
  QPointer<FrontPanel> open(panel);
  const bool devices = !m_session->controllers().isEmpty();
  if (graphView)
    setPictureGraph(graphView);   // the window's picture actions are for it now
  const int graphMark = graphView ? graphView->graph()->markAtGlobal(globalPos) : -1;

  if (graphMark >= 0)
    addGraphMarkActions(&menu, graphView->graph(), graphMark);
  else if (graphView)
    addGraphMenu(&menu, graphView, globalPos);
  else
  {
    // Sources: which values it shows
    if (panel && panel->controller() && panel->controller()->valueCount() > 1)
      connect(menu.addAction(tr("S&ources...")), &QAction::triggered, this, [this, open]
      {
        if (open)
          editPanelValues(open);
      });
    if ((meter || plot || histogram || heatmap) && devices)
      connect(menu.addAction(tr("S&ources...")), &QAction::triggered, this, [this, meter, plot, histogram, heatmap]
      {
        editSources(meter ? ValueMenu::View::Meter : heatmap ? ValueMenu::View::Heatmap
                              : histogram ? ValueMenu::View::Histogram : ValueMenu::View::Poincare,
                    meter, plot, nullptr, histogram, heatmap);
      });
    if (xy && devices)
      connect(menu.addAction(tr("S&ources...")), &QAction::triggered, this, [this, xy] { editXYSources(xy); });

    // the colour scheme
    if (panel)
      addPanelColourMenu(&menu, win);
    if (meter)
    {
      // this meter's own, the settings' until one is picked
      QMenu *style = menu.addMenu(tr("Colour &scheme"));
      auto *group = new QActionGroup(style);
      auto entry = [&](const QString &text, int s)
      {
        QAction *a = style->addAction(text);
        a->setCheckable(true);
        a->setChecked(meter->style() == s);
        group->addAction(a);
        connect(a, &QAction::triggered, meter, [meter, s] { meter->setStyle(s); });
      };
      entry(tr("&Default"), -1);
      style->addSeparator();
      entry(tr("&Dark studio"), 0);
      entry(tr("Classic &ivory"), 1);
    }
    if (heatmap)
    {
      QMenu *colorScheme = menu.addMenu(tr("Colour &scheme"));
      auto *group = new QActionGroup(colorScheme);
      group->setExclusive(true);
      for (ColorMap::Scheme scheme : ColorMap::all())
      {
        QAction *action = colorScheme->addAction(ColorMap::name(scheme));
        action->setCheckable(true);
        action->setChecked(scheme == heatmap->plot()->colorScheme());
        group->addAction(action);
        connect(action, &QAction::triggered, this, [heatmap, scheme] { heatmap->plot()->setColorScheme(scheme); });
      }
    }

    // the window's own
    menu.addSeparator();
    if (panel && panel->keysSupported())
    {
      QAction *hideControls = menu.addAction(tr("Hide &controls"));
      hideControls->setCheckable(true);
      hideControls->setChecked(panel->isFolded());
      connect(hideControls, &QAction::toggled, this, [this, open](bool on)
      {
        if (!open)
          return;
        open->setFolded(on);
        updateControls();
        if (auto *window = qobject_cast<QMdiSubWindow *>(open->parentWidget()); window && !on)
          m_arranger->makeRoom(window);
      });
    }
    if (panel && panel->controller())
      addRulesMenu(&menu, panel->controller());
    if (plot)
      plot->plot()->addMenuActions(&menu);
    if (results)
      results->addMenuActions(&menu, m_basket->folder().isEmpty() ? std::function<void()>() : [this] { resultsToProject(); });

    // the picture; a side plot's readings are gone with Reset, so it stands outside "View"
    menu.addSeparator();
    const std::pair<GraphCommon *, QString> plots[] = {
      { plot ? plot->plot() : nullptr, QStringLiteral("poincare") }, { xy ? xy->plot() : nullptr, QStringLiteral("xy") },
      { histogram ? histogram->plot() : nullptr, QStringLiteral("histogram") },
      { heatmap ? heatmap->plot() : nullptr, QStringLiteral("heatmap") } };
    for (const auto &[p, name] : plots)
      if (p)
      {
        addPlotReset(&menu, p);
        addPlotViewMenu(&menu, p, name);
      }
    if (results)
      addPlotViewMenu(&menu, results->plot(), results->fileBase());
  }

  // the window last; locked, the way out instead
  menu.addSeparator();
  if (m_arranger->locked())
  {
    QAction *unlock = menu.addAction(tr("&Unlock layout"));
    if (menu.exec(globalPos) == unlock)
      m_lockLayout->setChecked(false);
    return;
  }
  QAction *hide = menu.addAction(added ? tr("&Close window") : tr("&Hide view"));
  if (menu.exec(globalPos) != hide || !window)
    return;
  if (added)
    removeAddedWindow(win);
  else
    win->hide();
}

void MainWindow::addRulesMenu(QMenu *parent, MeterController *ctl)
{
  // together in one submenu. The limit test: on and off here, the limits in
  // the dialog; on without limits set yet asks for them
  QMenu *menu = parent->addMenu(tr("Limits && &alarms"));
  QAction *test = menu->addAction(tr("PASS/FAIL &test"));
  test->setCheckable(true);
  test->setChecked(ctl->limitTest().enabled);
  QPointer<MeterController> meter(ctl);
  connect(test, &QAction::toggled, this, [this, meter](bool on)
  {
    if (!meter)
      return;
    LimitTest t = meter->limitTest();
    t.enabled = on;
    if (on && t.low() == t.high())
      editLimits(meter, true);
    else
      meter->setLimitTest(t);
  });
  connect(menu->addAction(tr("L&imits...")), &QAction::triggered, this, [this, meter]
  {
    if (meter)
      editLimits(meter, false);
  });
  connect(menu->addAction(tr("&Alarms...")), &QAction::triggered, this, [this, meter]
  {
    if (meter)
      m_wid->openAlarms(meter->source());
  });
}

void MainWindow::valueMenu(const ValueRef &value, const QPoint &globalPos)
{
  QMenu menu(this);
  fillValueMenu(&menu, value);
  menu.exec(globalPos);
  updateOpenDevices();
}

void MainWindow::fillValueMenu(QMenu *menu, const ValueRef &value)
{
  ValueMenu::Target target;
  target.panel = [this](const QString &source) { return panelOf(m_panelWins.value(source)); };
  target.tableShown = [this](const ValueRef &v) { return tableShows(v); };
  target.setTableShown = [this](const ValueRef &v, bool on) { setTableShown(v, on); };
  target.addAlarm = [this](const ValueRef &v) { addAlarm(v); };
  target.editLimits = [this](const ValueRef &v)
  {
    if (MeterController *ctl = m_session->controller(v))
      editLimits(ctl, false, v.id);
  };
  target.newMeter = [this](const ValueRef &v) { newMeter(v); };
  target.newPoincare = [this](const ValueRef &v) { newView(Added::Poincare, v); };
  target.newHistogram = [this](const ValueRef &v) { newView(Added::Histogram, v); };
  target.newHeatmap = [this](const ValueRef &v) { newView(Added::Heatmap, v); };
  target.newGraph = [this](const ValueRef &v) { newView(Added::Graph, v); };
  target.integrate = [this](const ValueRef &v) { addNode(IntegralNode::kType, v); };
  target.graphs = [this]
  {
    QList<std::pair<QString, GraphModel *>> graphs;
    for (const QMdiSubWindow *win : graphWindows())
      graphs << std::make_pair(win->windowTitle(), graphViewOf(win)->model());
    return graphs;
  };
  target.showGraph = [this](const GraphModel *model)
  {
    for (QMdiSubWindow *win : graphWindows())
      if (graphViewOf(win)->model() == model)
        showGraphWindow(win);
  };
  target.show = [this](ValueMenu::View view, const QString &source)
  {
    QMdiSubWindow *panel = m_panelWins.value(source);
    if (view == ValueMenu::View::Lcd && panel)
    {
      panel->show();
      m_mdi->setActiveSubWindow(panel);
      m_arranger->arrange();
      return;
    }
    QAction *action = view == ValueMenu::View::Lcd   ? m_displayAction
                    : view == ValueMenu::View::Table ? m_readingsAction
                    : view == ValueMenu::View::Histogram ? m_histogramAction
                    : view == ValueMenu::View::Heatmap ? m_heatmapAction : action_Graph;
    action->setChecked(true);
  };
  ValueMenu::fill(menu, target, value);
}

QMenu *MainWindow::createPopupMenu()
{
  // the toolbars are always there: no menu to hide them
  return nullptr;
}
