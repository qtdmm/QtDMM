//======================================================================
// File:		mainwin.cpp
// Author:	Matthias Toussaint
// Created:	Sun Sep  2 12:15:28 CEST 2001
//----------------------------------------------------------------------
// This file is part of QtDMM.
//
// QtDMM is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// QtDMM is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with QtDMM.  If not, see <http://www.gnu.org/licenses/>.
//----------------------------------------------------------------------
// Copyright (c) 2001 Matthias Toussaint
// SPDX-License-Identifier: GPL-3.0-or-later
//======================================================================

#include "ui/mainwindow.h"
#include "ui/mainwindow_p.h"

#include "automation/ui/tilebutton.h"
#include "core/alarm.h"
#include "core/applog.h"
#include "core/devicelibrary.h"
#include "core/flatpakupdate.h"
#include "core/outputregistry.h"
#include "core/photostore.h"
#include "core/powersupply.h"
#include "core/projectfolder.h"
#include "core/relaycard.h"
#include "core/safefile.h"
#include "core/sampletypes.h"
#include "core/settings.h"
#include "core/siprefix.h"
#include "device/devicetype.h"
#include "device/meterconnection.h"
#include "device/transport.h"
#include "device/transports/serial.h"
#include "logic/formulanode.h"
#include "logic/generatornode.h"
#include "logic/integralnode.h"
#include "logic/legacynodes.h"
#include "logic/scriptnode.h"
#include "logic/setpointnode.h"
#include "logic/simgennode.h"
#include "logic/simloadnode.h"
#include "logic/simpsunode.h"
#include "logic/simrelaynode.h"
#include "recording/labplotlive.h"
#include "recording/recordingfile.h"
#include "recording/recordingstore.h"
#include "recording/resulttable.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/noderunner.h"
#include "service/profiles.h"
#include "service/scpiserver.h"
#include "service/scriptservice.h"
#include "service/servicehost.h"
#include "service/webviewserver.h"
#include "ui/alarmbar.h"
#include "ui/alarmservice.h"
#include "ui/designs.h"
#include "ui/devicesettings.h"
#include "ui/devicesidebar.h"
#include "ui/dialogs/adddevicedlg.h"
#include "ui/dialogs/devicesettingsdlg.h"
#include "ui/dialogs/exportdlg.h"
#include "ui/dialogs/helpdlg.h"
#include "ui/dialogs/limitdlg.h"
#include "ui/dialogs/panelvaluesdlg.h"
#include "ui/dialogs/photodlg.h"
#include "ui/dialogs/profilesdlg.h"
#include "ui/dialogs/scriptnodedlg.h"
#include "ui/dialogs/sourcesdlg.h"
#include "ui/frameclock.h"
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
#include "ui/qrcodeimage.h"
#include "ui/resultswidget.h"
#include "ui/scpiterminal.h"
#include "ui/scripteditor.h"
#include "ui/scriptsmenu.h"
#include "ui/settings/alarmprefs.h"
#include "ui/settings/generalprefs.h"
#include "ui/settings/graphprefs.h"
#include "ui/settings/guiprefs.h"
#include "ui/settings/settingsdialog.h"
#include "ui/updatebar.h"
#include "ui/valuemenu.h"
#include "ui/views/analogmeter.h"
#include "ui/views/basketwidget.h"
#include "ui/views/graphautofill.h"
#include "ui/views/graphtimebar.h"
#include "ui/views/graphwidget.h"
#include "ui/views/heatmapplot.h"
#include "ui/views/histogramplot.h"
#include "ui/views/lcdwidget.h"
#include "ui/views/poincareplot.h"
#include "ui/views/readingswidget.h"
#include "ui/views/resultplot.h"
#include "ui/views/xyplot.h"
#include "ui/xyview.h"

#include <QDialogButtonBox>
#include <QFrame>
#include <QHostInfo>
#include <QIconEngine>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMenu>
#include <QResizeEvent>
#include <QTimer>
#include <QtGui>
#include <QtWidgets>

#include <algorithm>
#include <memory>

namespace
{
// The Record button's symbol, drawn at any size: a grey dot to start, a red
// square while it records
class RecordIconEngine : public PaintedIconEngine
{
public:
  explicit RecordIconEngine(bool stop) : m_stop(stop) {}
  void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
  {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const qreal side = qMin(rect.width(), rect.height()) * (m_stop ? 0.56 : 0.62);
    const QRectF r(QPointF(rect.center()) + QPointF(0.5, 0.5) - QPointF(side / 2, side / 2), QSizeF(side, side));
    QColor fill = m_stop ? QColor(0xd3, 0x2f, 0x2f) : QColor(0x8c, 0x8c, 0x8c);
    if (mode == QIcon::Disabled)
      fill.setAlpha(80);
    QColor edge = fill.darker(140);
    edge.setAlpha(fill.alpha());
    painter->setPen(QPen(edge, qMax<qreal>(1.0, side / 12)));
    painter->setBrush(fill);
    if (m_stop)
      painter->drawRoundedRect(r, side * 0.12, side * 0.12);
    else
      painter->drawEllipse(r);
    painter->restore();
  }
  QIconEngine *clone() const override { return new RecordIconEngine(m_stop); }

private:
  bool m_stop;
};
}   // namespace

MainWindow::~MainWindow()
{
  // the members go first, the child windows after them: a window activated
  // meanwhile would look the graph up in a hash already gone
  disconnect(m_mdi, nullptr, this, nullptr);
}

MainWindow::MainWindow(QCommandLineParser &parser, QWidget *parent)
  : QMainWindow(parent)
  , m_running(false)
  , m_menu(nullptr)
  , m_helpDlg(nullptr)
{
  setupUi(this);
  setupIcons();
  m_configId = parser.value("config-id");

  QWidget* spacer = new QWidget();
  spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  this->toolBarMenu->addWidget(spacer);
  this->toolBarMenu->addAction(this->action_Menu);
  // the meters of the process share the network services; the window has
  // none of its own (Connect, --connect, SCPI QTDMM:DEVice:OPEN)
  m_session = new DeviceSession(this);
  m_session->setInstanceId(m_configId.isEmpty() ? QString("default") : m_configId);
  m_import = new RecordingImport(this);
  m_wid = new InstanceWidget(m_configId, parser.value("config-dir"), m_session, this);
  m_session->setConfigDir(m_wid->settings()->configDir());
  m_session->setSigrokExe(m_wid->settings()->getString("Port settings/sigrok_exe", "sigrok-cli"));
  // the window's meter before 26.4: one of My devices now, connected first
  m_oldDevice = m_wid->takeOldDevice();
  m_wid->setFrameShape(QFrame::NoFrame);
  setConsoleLogging(parser.isSet("debug"));
  // one device: its frames only, without what the other categories print
  if (parser.isSet("debug-device"))
    m_wid->setConsoleLogging(true, parser.values("debug-device"));

  createActions();

  createViews();
  createSidebar();
  fillViewToolbar();
  const QList<QAction *> workspace = createArrangeMenu();
  updateRecentWorkspaces();
  setCurrentWorkspace(m_wid->settings()->getString("Windows/workspace-current"));
  createDesignMenu();

  updateWindowTitle();
  connect(m_session, &DeviceSession::opened, this, &MainWindow::updateWindowTitle);
  connect(m_session, &DeviceSession::closed, this, &MainWindow::updateWindowTitle);
  // the design can be chosen in the settings (General), too
  connect(m_wid, &InstanceWidget::configChanged, this, [this]
  {
    const Designs::Design d = Designs::fromName(m_wid->settings()->getString("Windows/design", "dark-metal"));
    if (d != Designs::current())
      setDesign(d);
  });

  createExtraActions();
  createShortcuts(workspace);

  // the recording is the session's, whichever meter the graph shows
  connect(m_session, &DeviceSession::recordingStateChanged, this, [this]
  {
    if (m_session->isRecording() != m_running)
      runningSLOT(m_session->isRecording());
    else
      updateRecorderActions();
  });
  connect(m_wid, &InstanceWidget::recorderState, this, &MainWindow::updateRecorderActions);
  // without a leading meter Record, Live, Clear and the export are for the
  // file the graph used last shows
  m_wid->setFileView({ [this] { const GraphView *view = pictureGraph(); return view && view->showsFile(); },
                       [this] { if (GraphView *view = pictureGraph()) view->closeFile(); },
                       [this](const QString &path, bool everyReading, const RecordingFile::Columns &columns)
                       { return fileJob(pictureGraph(), path, everyReading, columns); } });
  // a file loaded without a device: the start page makes way for its graph
  connect(m_wid, &InstanceWidget::recorderState, this, &MainWindow::updateEmptyStart);

  // Record while a meter is connected
  auto recordable = [this] { connectSLOT(!m_session->controllers().isEmpty()); };
  recordable();
  connect(m_session, &DeviceSession::opened, this, recordable);
  connect(m_session, &DeviceSession::closed, this, recordable);

  createStatusBar();
  placeWindow();

  // the meters connected last time
  QTimer::singleShot(1000, this, &MainWindow::openPending);
  // a new version: once a day, when allowed, after the start has settled
  connect(m_updateAction, &QAction::triggered, m_updateBar, &UpdateBar::checkNow);
  // the Windows installer: QtDMM closes as at Quit (asking for unsaved
  // data), then the installer replaces it and starts it again
  connect(m_updateBar, &UpdateBar::installReady, this, [this](const QString &path) {
    if (close() && !UpdateCheck::runInstaller(path))
      QMessageBox::warning(nullptr, tr("Update"),
                           tr("The installer could not be started: %1").arg(QDir::toNativeSeparators(path)));
  });
  // the AppImage, the macOS bundle or a build from the sources replaced,
  // the Flatpak updated: closes as at Quit, the new one starts (a program
  // file is started as an AppImage is, without its variables), with the
  // command line of this one (--config-id and the like)
  connect(m_updateBar, &UpdateBar::restartReady, this, [this](const QString &path) {
    auto restart = [&path, args = UpdateCheck::restartArguments()] {
      if (path.isEmpty())
        return FlatpakUpdate::restart(args);
      return path.endsWith(".app") ? UpdateCheck::restartBundle(path, args)
                                   : UpdateCheck::restartAppImage(path, args);
    };
    if (close() && !restart())
      QMessageBox::warning(nullptr, tr("Update"),
                           tr("QtDMM could not be started again: %1").arg(QDir::toNativeSeparators(path)));
  });
  // the question of the first start at once: later it came in above the start
  // page and moved its button under the mouse
  const bool asks = m_wid->settings()->getString("Update/check").isEmpty();
  QTimer::singleShot(asks ? 0 : 5000, m_updateBar, &UpdateBar::startupCheck);
  // --connect <id> (--also before 26.4): more of "My devices", after those of last time
  QTimer::singleShot(1000, this, [this, ids = parser.values("connect") + parser.values("also")]
  {
    // one by one like the workspace's: a view of the next stays with it
    const QScopedValueRollback<QStringList> opening(m_openingPending, ids);
    for (const QString &id : ids)
    {
      QString error;
      if (!m_session->controller("device:" + id) && !m_session->open(id, &error))
      {
        qWarning().noquote() << "--connect" << id << ":" << error.section(',', 1);
        // one that does not connect said why in the status bar already
        if (!error.startsWith("-240,"))
          m_error->setFullText(tr("--connect %1: %2").arg(id, error.section(',', 1)));
      }
    }
  });
  updateEmptyStart();
  connect(m_session, &DeviceSession::opened, this, &MainWindow::updateEmptyStart);
  connect(m_session, &DeviceSession::closed, this, &MainWindow::updateEmptyStart);
  connect(m_wid->devices(), &DeviceLibrary::changed, this, &MainWindow::updateEmptyStart);
  connect(m_wid, &InstanceWidget::configChanged, this, [this]
  {
    for (QMdiSubWindow *win : panelWindows())
      applyLcdLook(win);
  });
  connect(m_wid, &InstanceWidget::configChanged, this, &MainWindow::updateRecentWorkspaces);
  // the Graph page: the graphs take its look
  connect(m_wid, &InstanceWidget::configChanged, this, [this]
  {
    for (GraphView *view : std::as_const(m_graphViews))
      applyGraphLook(view);
  });
  // the sidebar as left, with two devices or more
  const bool sidebarSet = !m_wid->settings()->getString("Windows/sidebar").isEmpty();
  showSidebar(DeviceSidebar::shownAtStart(sidebarSet ? QVariant(m_wid->settings()->getBool("Windows/sidebar"))
                                                     : QVariant(),
                                          int(m_wid->devices()->list().size())));
  updateServices();   // the servers may have started before this window listened
}

// The MDI area with the alarm banner, the empty start, the views and an action per view.
void MainWindow::createViews()
{
  // the window: alarm banner on top, the MDI area with the four views below
  auto *central = new QWidget(this);
  auto *centralLayout = new QVBoxLayout(central);
  centralLayout->setContentsMargins(0, 0, 0, 0);
  centralLayout->setSpacing(0);
  m_alarmBar = new AlarmBar(central);
  centralLayout->addWidget(m_alarmBar);
  m_updateBar = new UpdateBar(m_wid->settings(), central);
  centralLayout->addWidget(m_updateBar);
  m_mdi = new QMdiArea(central);
  m_mdi->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  m_mdi->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  centralLayout->addWidget(m_mdi, 1);
  setCentralWidget(central);
  m_arranger = new MdiArranger(m_mdi, this);
  // the empty start: one big button on the area's background, over the
  // views, which stay arranged below it
  m_emptyStart = new QWidget(m_mdi);
  m_emptyStart->setAutoFillBackground(true);
  auto *emptyLayout = new QGridLayout(m_emptyStart);
  auto *addButton = new TileButton(m_emptyStart);
  addButton->setObjectName("ui_emptyStart");
  addButton->setIcon(QIcon::fromTheme("list-add"));
  addButton->setIconSize(QSize(64, 64));
  addButton->setText(tr("&Add device"));
  addButton->setToolTip(tr("Add device: a meter, a sensor or a calculated value"));
  QFont big = addButton->font();
  big.setPointSizeF(big.pointSizeF() * 1.4);
  addButton->setFont(big);
  addButton->setMinimumSize(260, 160);
  emptyLayout->addWidget(addButton, 0, 0, Qt::AlignCenter);
  // with entries in My devices: one of them, from the sidebar
  m_emptyConnect = new QPushButton(tr("&Connect a device from My devices"));
  m_emptyConnect->setObjectName("ui_emptyConnect");
  m_emptyConnect->setIcon(QIcon::fromTheme("network-connect"));
  // the open project's benches and the last projects (fillEmptyProject());
  // a project is opened with the project button [E 25.11.]
  m_emptyProject = new QWidget(m_emptyStart);
  auto *projectLayout = new QVBoxLayout(m_emptyProject);
  projectLayout->setContentsMargins(0, 0, 0, 0);
  projectLayout->addWidget(m_emptyConnect, 0, Qt::AlignHCenter);
  emptyLayout->addWidget(m_emptyProject, 1, 0, Qt::AlignHCenter | Qt::AlignTop);
  emptyLayout->setRowStretch(0, 1);
  emptyLayout->setRowStretch(1, 1);
  // the entries to choose one from, connected at once; the sidebar opens
  // with them, where the others stay at hand
  connect(m_emptyConnect, &QPushButton::clicked, this, [this]
  {
    // just one: connected at once
    if (const auto list = m_wid->devices()->list(); list.size() == 1)
    {
      openBeside(list.first().id);
      return;
    }
    showSidebar(true);
    m_wid->settings()->setBool("Windows/sidebar", true);
    m_sidebar->devicesNode()->setExpanded(true);
    QMenu menu(this);
    for (const MyDevice &d : m_wid->devices()->list())
    {
      const QString id = d.id;
      QTreeWidgetItem *item = m_sidebar->deviceItem(id);
      menu.addAction(item ? item->icon(0) : QIcon(), QString(d.name).replace('&', "&&"), this, [this, id] { openBeside(id); });
    }
    menu.exec(m_emptyConnect->mapToGlobal(QPoint(0, m_emptyConnect->height())));
  });
  m_emptyStart->hide();
  m_mdi->installEventFilter(this);
  // a value or an entry of My devices dragged out of the sidebar
  m_mdi->viewport()->setAcceptDrops(true);
  m_mdi->viewport()->installEventFilter(this);
  connect(addButton, &QToolButton::clicked, this, [this] { addDevice(); });

  // the alarms of every open meter: sounds, popups, one banner
  m_alarmService = new AlarmService(m_session, this, this);
  connect(m_alarmService, &AlarmService::bannerChanged, m_alarmBar, &AlarmBar::setAlarms);
  connect(m_alarmBar, &AlarmBar::acknowledged, m_alarmService, &AlarmService::acknowledgeAll);

  // the web view: what the window area shows, made when a browser asks
  m_session->host()->webView()->setFrameSource([this] { return m_mdi->viewport()->grab().toImage(); });
  m_session->host()->webView()->setStatusSource([this]
  {
    const QString project = ProjectFolder::current();
    return QJsonObject{ { "host", QHostInfo::localHostName() },
                        { "project", project.isEmpty() ? QString() : BasketWidget::projectName(project) },
                        { "alarm", m_alarmService->bannerText().replace('\n', " · ") } };
  });

  // the views; none of them knows another, they show the values of the
  // meters they are given (see InstanceWidget)

  m_meter = new AnalogMeter(this);
  m_meter->setWindowTitle(tr("Needle meter"));
  m_wid->addMeter(m_meter);
  m_meterWin = addView(m_meter, m_meter->windowTitle(), MdiArranger::Instrument, "meter");
  // no cell bigger than the instrument can fill
  m_arranger->setContentAspect(m_meterWin, AnalogMeter::kMinAspect, AnalogMeter::kMaxAspect);

  // the first graph: hidden, never closed; the session widget has no window
  m_wid->hide();
  m_graphWin = addGraphWindow("graph", tr("Graph"), ValueRef());
  // the drawing clock of the views; 0 = off, the graph moves with each reading only
  FrameClock::instance()->setRate(m_wid->settings()->getInt("Graph/frame-rate", 30));

  m_readings = new ReadingsWidget(this);
  m_wid->setReadingLog(m_readings->log());   // the row limit is the store's: set it after
  m_readings->setMaxRows(m_wid->settings()->getInt("ReadingLog/max-rows", 10000));
  m_readingsWin = addView(m_readings, tr("Readings"), MdiArranger::Table, "readings");

  // the scatter of the main value: every reading, also while hidden
  m_poincare = new PoincarePlot(this);
  m_poincare->setWindowTitle(tr("Poincaré plot"));
  m_poincare->setSettings(m_wid->settings());
  m_poincareWin = addView(m_poincare, m_poincare->windowTitle(), MdiArranger::Table, "poincare");

  m_xyPlot = new XYPlot(this);
  m_xyPlot->setWindowTitle(tr("XY diagram"));
  auto *xy = new XYView(m_session, m_xyPlot, this);
  m_xyViews.insert(m_xyPlot, xy);
  applyPlotColors(m_xyPlot);
  m_xyPlot->setContextMenuPolicy(Qt::CustomContextMenu);
  m_xyWin = addView(m_xyPlot, m_xyPlot->windowTitle(), MdiArranger::Table, "xy");

  // what a script sends back (QTDMM:RESult): the table and its XY graph
  m_results = new ResultsWidget(m_session->host()->results(), this);
  applyPlotColors(m_results->plot());
  m_resultsWin = addView(m_results, m_results->windowTitle(), MdiArranger::Table, "results");
  connect(m_results, &ResultsWidget::menuRequested, this, [this](const QPoint &pos) { windowMenu(m_resultsWin, pos); });
  connect(m_xyPlot, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos)
  {
    windowMenu(m_xyWin, m_xyPlot->mapToGlobal(pos));
  });

  m_histogram = new HistogramPlot(this);
  m_histogram->setWindowTitle(tr("Histogram"));
  auto *histogram = new HistogramView(m_session, m_histogram, this);
  m_histogramViews.insert(m_histogram, histogram);
  m_histogramWin = addView(m_histogram, m_histogram->windowTitle(), MdiArranger::Table, "histogram");
  applyPlotColors(m_histogram);
  m_histogram->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(m_histogram, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos)
  {
    windowMenu(m_histogramWin, m_histogram->mapToGlobal(pos));
  });

  m_heatmap = new HeatmapPlot(this);
  m_heatmap->setWindowTitle(tr("Heatmap"));
  auto *heatmap = new HeatmapView(m_session, m_heatmap, this);
  m_heatmapViews.insert(m_heatmap, heatmap);
  m_heatmapWin = addView(m_heatmap, m_heatmap->windowTitle(), MdiArranger::Table, "heatmap");
  applyPlotColors(m_heatmap);
  m_heatmap->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(m_heatmap, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos)
  {
    windowMenu(m_heatmapWin, m_heatmap->mapToGlobal(pos));
  });

  // the files of a project, a folder; it stays open until another is
  m_basket = new BasketWidget(this);
  m_basketWin = addView(m_basket, m_basket->windowTitle(), MdiArranger::Table, "basket");
  auto basketBase = [this]
  {
    const QString base = m_wid->settings()->getString("Basket/base-dir");
    m_basket->setBaseFolder(base.isEmpty() ? GeneralPrefs::defaultBasketBase() : base);
    ProjectFolder::setByType(m_wid->settings()->getBool("Basket/by-type", true));
  };
  basketBase();
  // [E 25.11.] always a project: the one open last, else the default one
  // (made anew when gone or broken)
  const QString basketDir = m_wid->settings()->getString("Basket/folder");
  if (QFileInfo(basketDir).isDir() && !ProjectFolder::isDefault(basketDir))
  {
    m_basket->setFolder(basketDir);
    recentProjects().add(basketDir);   // the one open at the start is one of the last ones too
  }
  else
    m_basket->setFolder(BasketWidget::ensureDefaultProject(false));   // made once needed
  connect(m_wid, &InstanceWidget::configChanged, this, basketBase);
  connect(m_basket, &BasketWidget::folderChanged, this, [this](const QString &folder)
  {
    m_wid->settings()->setString("Basket/folder", folder);
    // a message of before belongs to the project of before (a bench
    // switching it says so after this)
    for (ElidedLabel *l : { m_error, m_info })
    {
      l->clear();
      l->setToolTip(QString());
    }
    m_wid->settings()->save();   // set only stages it: the next start reads the file
    if (!folder.isEmpty())
      recentProjects().add(folder);
    updateWindowTitle();
    updateProjectSidebar();
    updateRecentWorkspaces();   // the open project's benches are in its node
    fillEmptyProject();
    // without a basket everything is as before
    for (QAction *a : { m_graphToBasket, m_tableToBasket })
      a->setVisible(!folder.isEmpty());
    // a closed project leaves nothing to show in its window
    if (folder.isEmpty() && m_basketAction)
      m_basketAction->setChecked(false);
    // the photos went into the project of before
    if (m_photoDlg && m_photoDlg->project() != folder)
      m_photoDlg->close();
  });
  connect(m_basket, &BasketWidget::error, m_wid, &InstanceWidget::error);
  connect(m_basket, &BasketWidget::photoRequested, this, &MainWindow::photoSetup);
  // made, opened or imported: its window shows (a bench switching the
  // project leaves the windows as the bench has them)
  // made, opened or imported: its bench, not its window over the views
  connect(m_basket, &BasketWidget::projectOpened, this, &MainWindow::openProjectBench);
  m_basket->setLeaveCheck([this](BasketWidget::Leave why) { return leaveProject(why); });
  connect(m_basket, &BasketWidget::openRequested, this, [this](const QString &path)
  {
    // a bench is loaded, a recording of QtDMM goes into the graph, anything
    // else to its program
    const QString suffix = QFileInfo(path).suffix();
    if (suffix == kWorkspaceSuffix)
      loadWorkspaceFile(path);
    else if (suffix.compare("py", Qt::CaseInsensitive) == 0 || path.endsWith(".blocks.json", Qt::CaseInsensitive))
      m_scriptsMenu->edit(path);   // a script, also of blocks: into the script editor
    else if ((suffix.compare("csv", Qt::CaseInsensitive) == 0 || suffix == RecordingFile::kSuffix)
)
    {
      GraphView *view = importGraph();
      readRecording(view, path, [this, graph = QPointer<GraphView>(view)](bool shown)
      {
        if (shown && graph)
          showImported(graph);
      },
      [this, path] { m_basket->openWithSystem(path); });   // another CSV
    }
    else
      m_basket->openWithSystem(path);
  });
  connect(m_basket, &BasketWidget::runRequested, this, [this](const QString &path)
  {
    m_scriptsMenu->run(m_scriptsMenu->entryFor(path));
  });
  m_wid->addPoincare(m_poincare);

  // right-click on the meter or the plot: the window's menu (also without title bar)
  for (auto [view, win] : { std::pair<QWidget *, QMdiSubWindow *>{m_meter, m_meterWin},
                            std::pair<QWidget *, QMdiSubWindow *>{m_poincare, m_poincareWin} })
  {
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view, &QWidget::customContextMenuRequested, this, [this, view = view, w = win](const QPoint &pos)
    {
      windowMenu(w, view->mapToGlobal(pos));
    });
  }

  // one checkable action per window: toolbar buttons, menu entries,
  // shortcuts; LCD for the front panels of all meters
  m_displayAction = new QAction(QIcon::fromTheme("qtdmm-display"), tr("LC&D"), this);
  m_displayAction->setShortcut(QKeySequence("Ctrl+1"));
  m_displayAction->setCheckable(true);
  m_displayAction->setWhatsThis(
    tr("<html><head/><body><p><span style=\" font-weight:600;\">LCD</span></p>"
       "<p>Show or hide the front panels of all devices connected: the LCD-style digital display, with "
       "the keys of meters that have them.</p></body></html>"));
  connect(m_displayAction, &QAction::toggled, this, [this](bool on)
  {
    if (m_restoring)
      return;
    for (QMdiSubWindow *win : panelWindows())
    {
      win->setVisible(on);
      if (on)
        growFor(win);
    }
    m_arranger->arrange();
  });
  m_meterAction = windowAction(m_meterWin, tr("Needle &meter"), "Ctrl+2", "qtdmm-meter",
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Needle meter</span></p>"
       "<p>Show the reading on a moving-coil style instrument.</p></body></html>"));
  m_readingsAction = windowAction(m_readingsWin, tr("&Readings table"), "Ctrl+4", "table",
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Readings table</span></p>"
       "<p>Every reading the meter sent, one row each, with time, mode and range - "
       "the raw protocol of the session next to the graph. Copy rows to a "
       "spreadsheet or export them as CSV.</p></body></html>"));
  m_newMeterAction = new QAction(QIcon::fromTheme("qtdmm-meter"), tr("&Add needle meter"), this);
  m_newMeterAction->setObjectName("action_NewMeter");
  m_newMeterAction->setWhatsThis(
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Add needle meter</span></p>"
       "<p>Another needle meter window: pick its value first, later with Sources in its window "
       "menu; closing it removes it.</p></body></html>"));
  connect(m_newMeterAction, &QAction::triggered, this, [this]
  {
    const MeterController *ctl = m_session->controllers().value(0);
    newView(Added::Meter, ctl ? ValueRef(0, ctl->source()) : ValueRef(), true);
  });
  m_newPoincareAction = new QAction(QIcon::fromTheme("qtdmm-poincare"), tr("Add Po&incaré plot"), this);
  m_newPoincareAction->setObjectName("action_NewPoincare");
  m_newPoincareAction->setWhatsThis(
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Add Poincaré plot</span></p>"
       "<p>Another Poincaré plot window: pick its value first, later with Sources in its window "
       "menu; closing it removes it.</p></body></html>"));
  connect(m_newPoincareAction, &QAction::triggered, this, [this]
  {
    const MeterController *ctl = m_session->controllers().value(0);
    newView(Added::Poincare, ctl ? ValueRef(0, ctl->source()) : ValueRef(), true);
  });
  m_newHistogramAction = new QAction(QIcon::fromTheme("qtdmm-histogram"), tr("Add &histogram"), this);
  m_newHistogramAction->setObjectName("action_NewHistogram");
  connect(m_newHistogramAction, &QAction::triggered, this, [this]
  {
    const MeterController *ctl = m_session->controllers().value(0);
    newView(Added::Histogram, ctl ? ValueRef(0, ctl->source()) : ValueRef(), true);
  });
  m_newHeatmapAction = new QAction(QIcon::fromTheme("qtdmm-heatmap"), tr("Add &heatmap"), this);
  m_newHeatmapAction->setObjectName("action_NewHeatmap");
  connect(m_newHeatmapAction, &QAction::triggered, this, [this]
  {
    const MeterController *ctl = m_session->controllers().value(0);
    const ValueRef first = ctl ? ValueRef(0, ctl->source()) : ValueRef();
    newView(Added::Heatmap, first, true);
  });
  m_newGraphAction = new QAction(action_Graph->icon(), tr("Add g&raph"), this);
  m_newGraphAction->setObjectName("action_NewGraph");
  m_newGraphAction->setWhatsThis(
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Add graph</span></p>"
       "<p>Another graph window on the same readings, with its own curves, axes, time window, "
       "cursors and statistics; closing it removes it.</p></body></html>"));
  connect(m_newGraphAction, &QAction::triggered, this, [this]
  {
    const MeterController *ctl = m_session->controllers().value(0);
    newView(Added::Graph, ctl ? ValueRef(0, ctl->source()) : ValueRef(), true);
  });
  m_newXYAction = new QAction(QIcon::fromTheme("qtdmm-xy"), tr("Add &XY diagram"), this);
  m_newXYAction->setObjectName("action_NewXY");
  m_newXYAction->setToolTip(tr("Add an XY diagram"));
  connect(m_newXYAction, &QAction::triggered, this, [this]
  {
    const MeterController *ctl = m_session->controllers().value(0);
    newView(Added::XY, ctl ? ValueRef(0, ctl->source()) : ValueRef(), true);
  });
  m_xyAction = windowAction(m_xyWin, tr("&XY diagram"), "", "qtdmm-xy",
    tr("Plot one measured value against another in an XY diagram."));
  m_xyAction->setObjectName("action_WindowXY");
  m_resultsAction = windowAction(m_resultsWin, tr("Results"), "", "x-office-spreadsheet",
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Results</span></p>"
       "<p>The results a script sends with QTDMM:RESult: a table and its XY graph. "
       "Opens by itself when a script starts a table.</p></body></html>"));
  m_resultsAction->setObjectName("action_WindowResults");
  // a script starts a table: the window comes
  connect(m_session->host()->results(), &ResultTable::reset, this, [this]
  {
    if (!m_session->host()->results()->columns().isEmpty() && !m_restoring)
      m_resultsAction->setChecked(true);
    updateEmptyStart();
  });
  m_basketAction = windowAction(m_basketWin, tr("Pro&ject"), "Ctrl+6", "document-open",
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Project</span></p>"
       "<p>The files of a project: its benches, recordings, pictures, PDFs, LabPlot projects. "
       "A folder; drop files in to copy them there.</p></body></html>"));
  if (m_basketAction->icon().isNull())
    m_basketAction->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
  m_poincareAction = windowAction(m_poincareWin, tr("Poi&ncaré plot"), "Ctrl+5", "qtdmm-poincare",
    tr("<html><head/><body><p><span style=\" font-weight:600;\">Poincaré plot</span></p>"
       "<p>Each reading against the next one: noise widens the cloud across the diagonal, "
       "drift stretches it along it. SD1 and SD2 put both in numbers.</p></body></html>"));
  m_histogramAction = windowAction(m_histogramWin, tr("H&istogram"), "", "qtdmm-histogram",
    tr("Show the distribution of recent readings for one measured value."));
  m_heatmapAction = windowAction(m_heatmapWin, tr("He&atmap"), "", "",
    tr("Plot three measured values: two for position and one for color."));
  m_heatmapAction->setIcon(QIcon::fromTheme("qtdmm-heatmap"));
  m_heatmapAction->setObjectName("action_WindowHeatmap");
  // the graph keeps its action from the .ui (toolbar button with Ctrl+3)
  bindWindowAction(action_Graph, m_graphWin);
  // graph and table have menus of their own: they begin with the window's
  // entry, as the window menu of the others
  auto hideWindow = [this](QMdiSubWindow *win) { return hideAction(win); };
  // the values of the open meters they show, with more than one
  m_graphSources = new QAction(tr("S&ources..."), this);
  m_tableSources = new QAction(tr("S&ources..."), this);
  connect(m_graphSources, &QAction::triggered, this, [this]
  {
    // the graph used last, else the first one
    if (GraphView *view = currentGraph())
      editGraphSources(view);
  });
  connect(m_tableSources, &QAction::triggered, this, [this] { editSources(ValueMenu::View::Table); });
  auto sourcesShown = [this]
  {
    const bool several = m_session->controllers().size() > 1;
    m_graphSources->setVisible(several);
    m_tableSources->setVisible(several);
  };
  sourcesShown();
  connect(m_session, &DeviceSession::opened, this, sourcesShown);
  connect(m_session, &DeviceSession::closed, this, sourcesShown);
  // what the view shows, as files into the open project basket
  m_graphToBasket = new QAction(tr("&Save (with picture)"), this);
  m_graphToBasket->setToolTip(tr("The recording as CSV and the graph as a picture, into the project"));
  connect(m_graphToBasket, &QAction::triggered, this, &MainWindow::graphToBasket);
  m_tableToBasket = new QAction(tr("&Save"), this);
  m_tableToBasket->setToolTip(tr("The readings as CSV, into the project"));
  connect(m_tableToBasket, &QAction::triggered, this, &MainWindow::tableToBasket);
  for (QAction *a : { m_graphToBasket, m_tableToBasket })
    a->setVisible(!m_basket->folder().isEmpty());
  // what, which format, where to, in one dialog
  m_graphExport = new QAction(tr("E&xport..."), this);
  m_graphExport->setObjectName("action_ExportDialog");
  m_graphExport->setShortcut(QKeySequence("Ctrl+E"));
  m_graphExport->setToolTip(tr("Export the recording, the readings or a picture: format and place in a dialog"));
  connect(m_graphExport, &QAction::triggered, this, [this] { exportDialog(ExportDlg::Recording); });
  m_labPlotLive = new QAction(tr("Live in &LabPlot"), this);
  m_labPlotLive->setObjectName("action_LabPlotLive");
  m_labPlotLive->setToolTip(tr("LabPlot follows the recording while it goes on: its graph grows with it"));
  m_labPlotLive->setEnabled(false);   // while it records (updateRecorderActions())
  connect(m_labPlotLive, &QAction::triggered, this, &MainWindow::labPlotLive);
  m_tableExport = new QAction(m_graphExport->text(), this);
  connect(m_tableExport, &QAction::triggered, this, [this] { exportDialog(ExportDlg::Table); });
  // the actions are for the graph used last, also the one whose window is active
  connect(m_mdi, &QMdiArea::subWindowActivated, this, [this](QMdiSubWindow *win)
  {
    if (GraphView *graphView = graphViewOf(win))
      setPictureGraph(graphView);
  });
  m_readings->setWindowActions({ m_tableSources, m_tableToBasket, m_tableExport }, hideWindow(m_readingsWin));
  m_displayAction->setObjectName("action_WindowDisplay");
  m_meterAction->setObjectName("action_WindowMeter");
  m_readingsAction->setObjectName("action_WindowReadings");
  m_poincareAction->setObjectName("action_WindowPoincare");
  m_histogramAction->setObjectName("action_WindowHistogram");
  m_basketAction->setObjectName("action_WindowBasket");

  // a front panel for each meter, also those opened before the window
  connect(m_session, &DeviceSession::opened, this, &MainWindow::addPanel);
  // a meter of the table opened again: its readings come in again
  // an empty view takes the meter connected: the graph its main value, the
  // analog meter and the Poincaré plot and XY plots it when theirs is not connected -
  // while the workspace's meters open one by one only when none was chosen
  connect(m_session, &DeviceSession::opened, this, [this](MeterController *ctl)
  {
    auto free = [this](const ValueRef &v)
    { return !m_session->controller(v) && !m_openingPending.contains(v.source.section(':', 1)); };
    // a microcontroller's values all, as the Arduino IDE's plotter shows
    // them [E 18.11.]: a board sends them to be plotted
    const bool board = DeviceType::ofProtocol(ctl->sourceInfo().protocol) == DeviceType::Microcontroller;
    QList<ValueRef> plotted { ValueRef(0, ctl->source()) };
    if (board)
      for (int id = 1; id < kMaxValues; ++id)   // they come with its lines; one never sent is not drawn
        plotted << ValueRef(id, ctl->source());
    // any other meter: its channels as a new graph takes them (GraphAutofill)
    for (GraphView *view : std::as_const(m_graphViews))
      if (view->model()->values().isEmpty())
      {
        if (!board)
        {
          plotted = autofillFrom(ctl, view);
          // units still unknown: the main value now, the rest once the meter
          // has said them - unless the person has chosen by then
          if (!unitsKnown(ctl))
          {
            plotted = { ValueRef(0, ctl->source()) };
            auto done = std::make_shared<QMetaObject::Connection>();
            auto count = std::make_shared<int>(0);
            *done = connect(ctl, &MeterController::reading, view, [this, ctl, view, plotted, done, count]
            {
              const bool known = unitsKnown(ctl);
              if (!known)
                ++*count;
              if (!known && *count < kAutofillReadings)
                return;
              disconnect(*done);
              if (view->model()->values() == plotted)
                view->model()->setValues(autofillFrom(ctl, view));
            });
          }
        }
        view->model()->setValues(plotted);
      }
    // a supply or a generator is set and read on its front panel: no needle
    // meter for it; the one with nothing to show yet goes
    const bool outputs = NodeRunner::outputsOf(ctl) != nullptr;
    for (MeterView *meter : m_wid->meters())
      if (free(meter->value()) && !outputs)
        meter->setValue(ValueRef(0, ctl->source()));
    if (outputs && m_meterAction->isChecked() && free(meterViewOf(m_meterWin)->value()))
      m_meterAction->setChecked(false);
    for (PoincareView *plot : m_wid->poincares())
      if (free(plot->value()))
        plot->setValue(ValueRef(0, ctl->source()));
    for (XYView *view : m_xyViews)
    {
      ValueRef x = view->xValue(), y = view->yValue();
      if (free(x)) x = ValueRef(0, ctl->source());
      if (free(y)) y = ValueRef(0, ctl->source());
      if (x != view->xValue() || y != view->yValue())
        view->setValues(x, y);
    }
    for (HistogramView *histogram : m_histogramViews)
      if (free(histogram->value()))
        histogram->setValue(ValueRef(0, ctl->source()));
    for (HeatmapView *heatmap : m_heatmapViews)
    {
      ValueRef x = heatmap->value(0), y = heatmap->value(1), z = heatmap->value(2);
      bool changed = false;
      for (ValueRef *value : { &x, &y, &z })
        if (free(*value)) { *value = ValueRef(0, ctl->source()); changed = true; }
      if (changed)
        heatmap->setValues(x, y, z);
    }
  });
  // a meter opened or closed: in the table when it shows all, else only its readings to it
  auto tableFollows = [this]
  {
    if (m_tableMeters.isEmpty())
      applyTableSources();
    else
      connectTableSources();
  };
  connect(m_session, &DeviceSession::opened, this, tableFollows);
  connect(m_session, &DeviceSession::closed, this, tableFollows);
  connect(m_session, &DeviceSession::closed, this, &MainWindow::removePanel);
  for (MeterController *ctl : m_session->controllers())
    addPanel(ctl);
}

void MainWindow::addPanel(MeterController *ctl)
{
  if (m_panelWins.contains(ctl->source()))
    return;
  const QString id = ctl->deviceId();
  // an "x in 1" device: a window for each function, all shown the first
  // time (Sarah 29.11.), then as the bench keeps them
  const QList<DeviceFunction> functions = ctl->functions();
  const QString title = functions.isEmpty() ? ctl->deviceName()
                                            : QString("%1 · %2").arg(ctl->deviceName(), functions.first().name);
  QMdiSubWindow *win = makePanel(ctl, "panel-" + id, title);
  m_panelWins.insert(ctl->source(), win);
  for (const DeviceFunction &f : functions.mid(1))
  {
    QMdiSubWindow *fwin = makePanel(ctl, "panel-" + id + '.' + f.key, QString("%1 · %2").arg(ctl->deviceName(), f.name));
    FrontPanel *fpanel = panelOf(fwin);
    fpanel->setMeasurementOnly(f.kind == DeviceFunction::Kind::Measurement);
    m_functionWins.insert(ctl->source(), fwin);
    PanelState state = m_panelStates.contains(id + '.' + f.key) ? m_panelStates.take(id + '.' + f.key) : PanelState();
    if (!f.ids.contains(state.value.id))
      state.value = ValueRef(f.ids.value(0));
    fpanel->display()->setOwnValues(f.ids);   // not the main function's values
    state.shown = state.shown && m_displayAction->isChecked();
    applyPanelState(fwin, state);
    if (state.shown && !m_restoring)
      growFor(fwin);
  }
  PanelState state = m_panelStates.take(id);
  state.shown = state.shown && m_displayAction->isChecked();
  applyPanelState(win, state);
  if (state.shown && !m_restoring)
    growFor(win);
}

QMdiSubWindow *MainWindow::makePanel(MeterController *ctl, const QString &name, const QString &title)
{
  auto *panel = new FrontPanel(m_session, this);
  panel->display()->installEventFilter(this);   // a click: the active device
  panel->setValue(ValueRef(0, ctl->source()));
  applyFrame(panel);
  QMdiSubWindow *win = addView(panel, title, MdiArranger::Instrument, name);
  applyLcdLook(win);
  connect(panel, &FrontPanel::foldToggled, this, [this, win](bool folded)
  {
    updateControls();
    if (!folded)
      m_arranger->makeRoom(win);
  });
  connect(panel, &FrontPanel::settingsRequested, this, [this](const QString &id) { deviceSettings(id); });
  connect(panel, &FrontPanel::terminalRequested, this, &MainWindow::showDeviceTerminal);
  connect(panel, &FrontPanel::keysChanged, this, [this] { updateControls(); });
  connect(panel, &FrontPanel::relayFailed, this, [this](const QString &text) { statusBar()->showMessage(text, 8000); });
  connect(panel, &FrontPanel::relayFailureOver, this, [this](const QString &text) { endStatusMessage(text); });
  connect(panel, &FrontPanel::keyFailed, this, [this, panel]
  {
    statusBar()->showMessage(tr("%1: the key did not reach the meter: it is not connected yet.")
                             .arg(panel->controller() ? panel->controller()->deviceName() : QString()), 4000);
  });
  connect(panel, &FrontPanel::menuRequested, this, [this, win](const QPoint &at)
  {
    // not from inside the display's event: its device may close while the
    // menu is open, and the panel with it
    QTimer::singleShot(0, this, [this, at, w = QPointer<QMdiSubWindow>(win)]
    {
      if (w)
        windowMenu(w, at);
    });
  });
  return win;
}

void MainWindow::applyPanelState(QMdiSubWindow *win, const PanelState &state)
{
  FrontPanel *panel = panelOf(win);
  MeterController *ctl = panel->controller();
  if (ctl)
  {
    panel->setValue(ValueRef(state.value.id, ctl->source()));
    // the device's min/max follow its main window (one memory per device)
    if (m_panelWins.value(ctl->source()) == win)
      ctl->setMinMaxValue(state.value.id);
  }
  if (ctl)
    setPanelLcdVariant(lcdKey(win), state.lcdVariant);
  if (state.folded)
    panel->setFolded(*state.folded);
  if (state.secondaries)
    panel->setSecondaries(state.secondaries);
  const QStringList g = state.geometry.split(' ');
  if (m_arranger->mode() == MdiArranger::Free && g.size() == 4)
    win->setGeometry(g[0].toInt(), g[1].toInt(), g[2].toInt(), g[3].toInt());
  win->setVisible(state.shown);
  updateControls();
}

void MainWindow::removePanel(const QString &source)
{
  // connected again: the settings' colours, for each of its windows
  m_panelLcd.remove(source);
  m_panelLcd.removeIf([&source](const auto &it) { return it.key().startsWith(source + '.'); });
  for (QMdiSubWindow *f : m_functionWins.values(source))
  {
    m_grown.remove(f->widget());
    m_grown.remove(f);
    delete f;
  }
  m_functionWins.remove(source);
  QMdiSubWindow *win = m_panelWins.take(source);
  if (!win)
    return;
  m_grown.remove(win->widget());
  m_grown.remove(win);
  delete win;
  m_arranger->arrange();
}

QMdiSubWindow *MainWindow::addGraphWindow(const QString &name, const QString &title, const ValueRef &value)
{
  auto *graph = new GraphWidget(this);
  graph->setWindowTitle(title);
  auto *view = new GraphView(m_session, graph, name, this);
  m_graphViews.insert(graph, view);
  connect(view, &GraphView::moreSettings, m_wid, &InstanceWidget::configGraphSLOT);
  GraphDisplayGroups::add(view->displayPanel(), view->model(), graph, [this](const ValueRef &value)
  {
    const MeterController *ctl = m_session->controller(value);
    if (!ctl)
      return QString();
    const QString name = otherValueRow(ctl, value.id).name;
    return m_session->controllers().size() > 1 ? ctl->deviceName() + " · " + name : name;
  });
  view->model()->setWindowSeconds(m_wid->settingsDialog()->graphPage()->windowSeconds());
  const Designs::GraphColors g = Designs::graphColors(Designs::current());
  graph->setThemeColors(g.background, g.grid, g.labels, g.data);
  applyGraphLook(view);
  if (!value.source.isEmpty())
    view->model()->setValues({ value });
  // a file shown: Record and Live say so, the start page makes way
  connect(view, &GraphView::fileShownChanged, this, [this]
  {
    updateRecorderActions();
    updateEmptyStart();
  });
  // the start threshold dragged: the Recording page takes it
  connect(graph, &GraphWidget::startThresholdDragged, m_wid->settingsDialog(), &SettingsDialog::thresholdChangedSLOT);
  connect(graph->timeBar(), &GraphTimeBar::recordClicked, view, [this, view] { toggleGraphRecording(view); });
  graph->timeBar()->setRecordEnabled(action_Record->isEnabled(), action_Record->toolTip());
  connect(graph->timeBar(), &GraphTimeBar::liveClicked, view, [this, view] { graphToLive(view); });
  QMdiSubWindow *win = addView(graph, title, MdiArranger::Graph, name);
  graph->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(graph, &QWidget::customContextMenuRequested, this, [this, graph, win](const QPoint &pos)
  {
    const QPoint globalPos = graph->mapToGlobal(pos);
    // on a mark's flag or a note's line: that mark
    if (const int mark = graph->markAtGlobal(globalPos); mark >= 0 && graph->marksEditable())
    {
      const qint64 t = graph->markTime(mark);
      const QString name = graph->markName(mark);
      QMenu menu(this);
      const QString photo = graph->markPhoto(mark);
      const QAction *show = photo.isEmpty() ? nullptr : menu.addAction(tr("Show &photo"));
      const QAction *edit = menu.addAction(QCoreApplication::translate("GraphWidget", "&Edit note..."));
      const QAction *remove = menu.addAction(QCoreApplication::translate("GraphWidget", "&Remove mark"));
      const QAction *chosen = menu.exec(globalPos);
      // an alarm may have come meanwhile: only the mark the menu was opened on
      if (!chosen || graph->markTime(mark) != t || graph->markName(mark) != name)
        return;
      if (chosen == show)
        showPhoto(photo);
      else if (chosen == edit)
        graph->editMark(mark);
      else if (chosen == remove)
        graph->removeMark(mark);
      return;
    }
    windowMenu(win, globalPos);
  });
  connect(graph, &GraphWidget::photoClicked, this, &MainWindow::showPhoto);
  // a note set in the graph marks its reading in the table
  connect(graph, &GraphWidget::noteAdded, this, [this](const QDateTime &when, const QString &title)
  {
    m_readings->log()->markAt(when, QColor::fromRgba(RecordingStore::kNoteColor), title);
  });
  connect(graph, &GraphWidget::noteMoved, this, [this](const QDateTime &from, const QDateTime &to, const QString &title)
  {
    m_readings->log()->moveMark(from, to, QColor::fromRgba(RecordingStore::kNoteColor), title);
  });
  return win;
}

QMdiSubWindow *MainWindow::addViewWindow(Added kind, const ValueRef &value, int number)
{
  const QString prefix = kind == Added::Meter ? QStringLiteral("meter-")
                         : kind == Added::Graph ? QStringLiteral("graph-")
                         : kind == Added::XY ? QStringLiteral("xy-")
                         : kind == Added::Histogram ? QStringLiteral("histogram-")
                         : kind == Added::Heatmap ? QStringLiteral("heatmap-") : QStringLiteral("poincare-");
  if (number < 2)
  {
    QStringList taken;
    for (const QMdiSubWindow *w : std::as_const(m_added))
      taken << w->objectName();
    for (number = 2; taken.contains(prefix + QString::number(number)); ++number) {}
  }
  QWidget *view;
  QMdiSubWindow *win;
  if (kind == Added::Graph)
  {
    win = addGraphWindow(prefix + QString::number(number), tr("Graph %1").arg(number), value);
    m_added << win;
    return win;
  }
  if (kind == Added::XY)
  {
    auto *plot = new XYPlot(this);
    plot->setWindowTitle(tr("XY diagram %1").arg(number));
    auto *view = new XYView(m_session, plot, this);
    m_xyViews.insert(plot, view);
    applyPlotColors(plot);
    if (!value.source.isEmpty())
      view->setValues(value, value);
    win = addView(plot, plot->windowTitle(), MdiArranger::Table, prefix + QString::number(number));
    view->plot()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(plot, &QWidget::customContextMenuRequested, this, [this, plot, win](const QPoint &pos)
    {
      windowMenu(win, plot->mapToGlobal(pos));
    });
    m_added << win;
    return win;
  }
  if (kind == Added::Meter)
  {
    auto *meter = new AnalogMeter(this);
    meter->setWindowTitle(tr("Needle meter %1").arg(number));
    m_wid->addMeter(meter)->setValue(value);
    win = addView(meter, meter->windowTitle(), MdiArranger::Instrument, prefix + QString::number(number));
    m_arranger->setContentAspect(win, AnalogMeter::kMinAspect, AnalogMeter::kMaxAspect);
    applyFrame(meter);
    view = meter;
  }
  else if (kind == Added::Histogram)
  {
    auto *plot = new HistogramPlot(this);
    plot->setWindowTitle(tr("Histogram %1").arg(number));
    auto *source = new HistogramView(m_session, plot, this);
    m_histogramViews.insert(plot, source);
    source->setValue(value);
    win = addView(plot, plot->windowTitle(), MdiArranger::Table, prefix + QString::number(number));
    applyPlotColors(plot);
    view = plot;
  }
  else if (kind == Added::Heatmap)
  {
    auto *plot = new HeatmapPlot(this);
    plot->setWindowTitle(tr("Heatmap %1").arg(number));
    auto *source = new HeatmapView(m_session, plot, this);
    m_heatmapViews.insert(plot, source);
    source->setValues(value, value, value);
    win = addView(plot, plot->windowTitle(), MdiArranger::Table, prefix + QString::number(number));
    applyPlotColors(plot);
    view = plot;
  }
  else
  {
    auto *plot = new PoincarePlot(this);
    plot->setWindowTitle(tr("Poincaré plot %1").arg(number));
    plot->setSettings(m_wid->settings());
    m_wid->addPoincare(plot)->setValue(value);
    win = addView(plot, plot->windowTitle(), MdiArranger::Table, prefix + QString::number(number));
    applyPoincareColors(plot);
    view = plot;
  }
  view->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(view, &QWidget::customContextMenuRequested, this, [this, view, win](const QPoint &pos)
  {
    windowMenu(win, view->mapToGlobal(pos));
  });
  m_added << win;
  return win;
}

QMdiSubWindow *MainWindow::newView(Added kind, const ValueRef &value, bool ask)
{
  QMdiSubWindow *win = addViewWindow(kind, value);
  // from the menu its value is asked first (the active device's first one
  // ticked); cancelled, there is no new view. With no device open there is
  // nothing to pick from.
  if (ask && kind == Added::Graph)
  {
    // ticked from the start: the values no other graph shows yet
    const QList<MeterController *> meters = m_session->controllers();
    graphViewOf(win)->model()->setValues(autofillGraphValues(win));
    // one device with one value has nothing to choose from
    if ((meters.size() > 1 || (meters.size() == 1 && meters.first()->valueCount() > 1)) && !editGraphSources(graphViewOf(win)))
    {
      removeAddedWindow(win);
      return nullptr;
    }
  }
  else if (ask && !m_session->controllers().isEmpty())
  {
    if (kind == Added::XY)
    {
      if (!editXYSources(xyViewOf(win)))
      {
        removeAddedWindow(win);
        return nullptr;
      }
    }
    else
    {
      MeterView *meter = meterViewOf(win);
      PoincareView *plot = poincareViewOf(win);
      HistogramView *histogram = histogramViewOf(win);
      HeatmapView *heatmap = heatmapViewOf(win);
      if (!editSources(meter ? ValueMenu::View::Meter : heatmap ? ValueMenu::View::Heatmap
                             : histogram ? ValueMenu::View::Histogram : ValueMenu::View::Poincare,
                       meter, plot, nullptr, histogram, heatmap))
      {
        removeAddedWindow(win);
        return nullptr;
      }
    }
  }
  win->show();
  m_mdi->setActiveSubWindow(win);
  growFor(win);
  m_arranger->arrange();
  return win;
}

void MainWindow::removeAddedWindow(QMdiSubWindow *win)
{
  if (!m_added.removeOne(win))
    return;
  if (MeterView *meter = meterViewOf(win))
    m_wid->removeMeter(meter);
  if (PoincareView *plot = poincareViewOf(win))
    m_wid->removePoincare(plot);
  if (HistogramView *histogram = histogramViewOf(win))
  {
    m_histogramViews.remove(histogram->plot());
    delete histogram;
  }
  if (HeatmapView *heatmap = heatmapViewOf(win))
  {
    m_heatmapViews.remove(heatmap->plot());
    delete heatmap;
  }
  if (XYView *view = xyViewOf(win))
  {
    m_xyViews.remove(view->plot());
    delete view;
  }
  if (GraphView *graph = graphViewOf(win))
  {
    m_graphViews.remove(graph->graph());
    delete graph;
  }
  m_grown.remove(win->widget());
  m_grown.remove(win);
  delete win;
  m_arranger->arrange();
}

MeterView *MainWindow::meterViewOf(const QMdiSubWindow *win) const
{
  for (MeterView *view : m_wid->meters())
    if (win && view->meter() == win->widget())
      return view;
  return nullptr;
}

PoincareView *MainWindow::poincareViewOf(const QMdiSubWindow *win) const
{
  for (PoincareView *view : m_wid->poincares())
    if (win && view->plot() == win->widget())
      return view;
  return nullptr;
}

HistogramView *MainWindow::histogramViewOf(const QMdiSubWindow *win) const
{
  for (HistogramView *view : m_histogramViews)
    if (win && view->plot() == win->widget())
      return view;
  return nullptr;
}

HeatmapView *MainWindow::heatmapViewOf(const QMdiSubWindow *win) const
{
  for (HeatmapView *view : m_heatmapViews)
    if (win && view->plot() == win->widget())
      return view;
  return nullptr;
}

QList<QMdiSubWindow *> MainWindow::heatmapWindows() const
{
  QList<QMdiSubWindow *> wins { m_heatmapWin };
  for (QMdiSubWindow *win : m_added)
    if (heatmapViewOf(win))
      wins << win;
  return wins;
}

XYView *MainWindow::xyViewOf(const QMdiSubWindow *win) const
{
  for (XYView *view : m_xyViews)
    if (win && view->plot() == win->widget())
      return view;
  return nullptr;
}

// A graph draws the marks of its meters' own recordings
RecordingStore *MainWindow::graphStoreFor(const MeterController *ctl) const
{
  for (const GraphView *view : m_graphViews)
  {
    const QList<ValueRef> shown = view->model()->values();
    if (std::any_of(shown.cbegin(), shown.cend(), [ctl](const ValueRef &v) { return v.source == ctl->source(); }))
      return ctl->recorder();
  }
  return nullptr;
}

void MainWindow::showGraphWindow(QMdiSubWindow *win)
{
  if (win == m_graphWin)
    action_Graph->setChecked(true);
  else if (win->isHidden())
  {
    win->show();
    growFor(win);
    m_arranger->arrange();
  }
}

QAction *MainWindow::hideAction(QMdiSubWindow *win)
{
  // a view added goes when closed (eventFilter()), the first of a kind hides;
  // not while the layout is locked
  QAction *hide = new QAction(m_added.contains(win) ? tr("&Close window") : tr("&Hide view"), win);
  connect(hide, &QAction::triggered, win, [this, win]
  {
    if (!m_arranger->locked())
      win->close();
  });
  return hide;
}

QList<QMdiSubWindow *> MainWindow::meterWindows() const
{
  QList<QMdiSubWindow *> wins { m_meterWin };
  for (QMdiSubWindow *w : m_added)
    if (meterViewOf(w))
      wins << w;
  return wins;
}

QList<QMdiSubWindow *> MainWindow::poincareWindows() const
{
  QList<QMdiSubWindow *> wins { m_poincareWin };
  for (QMdiSubWindow *w : m_added)
    if (poincareViewOf(w))
      wins << w;
  return wins;
}

QList<QMdiSubWindow *> MainWindow::histogramWindows() const
{
  QList<QMdiSubWindow *> wins { m_histogramWin };
  for (QMdiSubWindow *w : m_added)
    if (histogramViewOf(w))
      wins << w;
  return wins;
}

GraphView *MainWindow::graphViewOf(const QMdiSubWindow *win) const
{
  for (GraphView *view : m_graphViews)
    if (win && view->graph() == win->widget())
      return view;
  return nullptr;
}

QList<QMdiSubWindow *> MainWindow::graphWindows() const
{
  QList<QMdiSubWindow *> wins { m_graphWin };
  for (QMdiSubWindow *win : m_added)
    if (graphViewOf(win))
      wins << win;
  return wins;
}

void MainWindow::setPictureGraph(GraphView *view)
{
  if (m_pictureGraph == view)
    return;
  m_pictureGraph = view;
  updateRecorderActions();
}

void MainWindow::newGraph(const ValueRef &value)
{
  const MeterController *ctl = m_session->controllers().value(0);
  // from the button its values are asked; next to another graph it shows that one's first value
  newView(Added::Graph, !value.source.isEmpty() ? value : ctl ? ValueRef(0, ctl->source()) : ValueRef(),
          value.source.isEmpty());
}

// The Graph page of the settings on a graph: variant, colours, line,
// points and width.
void MainWindow::applyGraphLook(GraphView *view)
{
  const GraphPrefs *prefs = m_wid->settingsDialog()->graphPage();
  GraphLook::Settings settings;
  settings.background = prefs->bgColor();
  settings.grid = prefs->gridColor();
  settings.data = prefs->dataColor();
  settings.lineMode = prefs->lineMode();
  settings.pointMode = prefs->pointMode();
  settings.lineWidth = prefs->lineWidth();
  settings.cursor = prefs->cursorColor();
  settings.trigger = prefs->startColor();
  settings.crosshair = prefs->crosshair();
  settings.statsLeft = prefs->statsLeft();
  view->graph()->setLookSettings(settings);
  view->setDefaultVariant(prefs->variant());
}

QList<ValueRef> MainWindow::autofillGraphValues(const QMdiSubWindow *win) const
{
  QList<ValueRef> taken;
  QList<const QMdiSubWindow *> graphs{ m_graphWin };
  for (const QMdiSubWindow *w : m_added)
    graphs << w;
  for (const QMdiSubWindow *w : graphs)
    if (const GraphView *view = w != win ? graphViewOf(w) : nullptr)
      taken << view->model()->values();
  QList<GraphAutofill::Candidate> candidates;
  for (const MeterController *ctl : m_session->controllers())
    for (int id = 0; id < ctl->valueCount(); ++id)
      candidates << GraphAutofill::Candidate{ ValueRef(id, ctl->source()), ctl->valueUnit(id) };
  // the active meter: the one whose panel is active, else the first
  const MeterController *active = m_session->controllers().value(0);
  const QString activeSource = m_panelWins.key(m_mdi->activeSubWindow());
  for (const MeterController *ctl : m_session->controllers())
    if (!activeSource.isEmpty() && ctl->source() == activeSource)
      active = ctl;
  return GraphAutofill::pick(candidates, taken, active ? ValueRef(0, active->source()) : ValueRef());
}

// what an empty graph @p view takes of a meter connected: its channels no
// other graph shows (GraphAutofill)
QList<ValueRef> MainWindow::autofillFrom(const MeterController *ctl, const GraphView *view) const
{
  QList<ValueRef> taken;
  for (const GraphView *other : std::as_const(m_graphViews))
    if (other != view)
      taken << other->model()->values();
  QList<GraphAutofill::Candidate> candidates;
  for (int id = 0; id < ctl->valueCount(); ++id)
    candidates << GraphAutofill::Candidate{ ValueRef(id, ctl->source()), ctl->valueUnit(id) };
  return GraphAutofill::pick(candidates, taken, ValueRef(0, ctl->source()));
}

bool MainWindow::unitsKnown(const MeterController *ctl)
{
  for (int id = 0; id < ctl->valueCount(); ++id)
    if (ctl->valueUnit(id).isEmpty())
      return false;
  return true;
}

bool MainWindow::editGraphSources(GraphView *view)
{
  // the open meters with their values
  QList<SourcesDlg::Meter> meters;
  for (const MeterController *ctl : m_session->controllers())
  {
    SourcesDlg::Meter meter;
    meter.source = ctl->source();
    meter.name = ctl->deviceName();
    for (int id = 0; id < ctl->valueCount(); ++id)
      meter.values << otherValueRow(ctl, id).name;
    meters << meter;
  }
  SourcesDlg dlg(view->graph()->windowTitle(), true, meters, this);
  dlg.setChosen(view->model()->values());
  if (dlg.exec() != QDialog::Accepted)
    return false;
  view->model()->setValues(dlg.chosen());
  return true;
}

QList<QMdiSubWindow *> MainWindow::xyWindows() const
{
  QList<QMdiSubWindow *> wins { m_xyWin };
  for (QMdiSubWindow *win : m_added)
    if (xyViewOf(win))
      wins << win;
  return wins;
}

bool MainWindow::isColumn(const QMdiSubWindow *win) const
{
  return win == m_readingsWin || win == m_resultsWin || poincareViewOf(win) || xyViewOf(win) || histogramViewOf(win)
         || heatmapViewOf(win);
}

bool MainWindow::isInstrument(const QMdiSubWindow *win) const
{
  return meterViewOf(win) || panelOf(win);
}

FrontPanel *MainWindow::panelOf(const QMdiSubWindow *win)
{
  return win ? qobject_cast<FrontPanel *>(win->widget()) : nullptr;
}

QString MainWindow::lcdKey(const QMdiSubWindow *win)
{
  const FrontPanel *panel = win ? panelOf(win) : nullptr;
  const MeterController *ctl = panel ? panel->controller() : nullptr;
  if (!ctl)
    return {};
  // "panel-<id>" the main window, "panel-<id>.<function>" a further one
  const QString name = win->objectName();
  return name.contains('.') ? ctl->source() + '.' + name.section('.', -1) : ctl->source();
}

void MainWindow::applyLcdLook(QMdiSubWindow *win)
{
  FrontPanel *panel = panelOf(win);
  if (!panel)
    return;
  panel->setBlink(m_wid->settingsDialog()->alarmPage()->blink());
  const GuiPrefs *gui = m_wid->settingsDialog()->guiPage();
  LcdWidget *lcd = panel->display();
  lcd->setFaceColor(gui->displayBgColor());
  const MeterController *ctl = panel->controller();
  const int variant = m_panelLcd.value(lcdKey(win), gui->lcdVariant());
  lcd->setLcdVariant(static_cast<LcdWidget::LcdVariant>(variant));
  if (ctl)
  {
    const DmmDecoder::DMMInfo &info = ctl->sourceInfo();
    // the controller's count: a node's values are not a model's; a sum or a
    // formula has no range for a bar
    lcd->setDisplayMode(info.display, gui->showMinMax(), gui->showBar() && !ctl->isNode(), ctl->valueCount());
    lcd->setLook(LcdWidget::lookOf(DeviceType::of(info)));
  }
  panel->syncLook();
}

void MainWindow::setPanelLcdVariant(const QString &key, std::optional<int> variant)
{
  if (variant)
    m_panelLcd.insert(key, *variant);
  else
    m_panelLcd.remove(key);
  for (QMdiSubWindow *win : panelWindows())
    if (lcdKey(win) == key)
      applyLcdLook(win);
}

bool MainWindow::keepRecordingOf(const QString &id, const QString &text)
{
  const QStringList unsaved = m_wid->unsavedRecordings(id);
  if (unsaved.isEmpty())
    return true;
  return QMessageBox::question(this, tr("QtDMM: Unsaved data"), plainText(tr("%1: %2").arg(unsaved.first(), text)),
                               QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel)
         == QMessageBox::Discard;
}

void MainWindow::openPending()
{
  const QStringList ids = std::exchange(m_pendingOpen, {});
  {
    const QScopedValueRollback<QStringList> opening(m_openingPending, ids);
    for (const QString &id : ids)
      if (!m_session->controller("device:" + id))
        openBeside(id, true);   // one not plugged in yet: its panel waits for it
  }
  // those open already (a bench loaded over another) take the bench's order
  if (ids.size() > 1)
  {
    m_session->setOrder(ids);
    QList<QMdiSubWindow *> wins;
    for (const QString &id : ids)
      if (QMdiSubWindow *win = m_panelWins.value("device:" + id))
        wins << win;
    m_arranger->setOrder(wins);
    m_arranger->arrange();
    updateOpenDevices();
  }
  updateEmptyStart();
  // a layout naming panels takes once they are there
  if (!m_pendingLayout.isEmpty() && m_arranger->setLayoutText(m_pendingLayout))
    m_arranger->arrange();
  m_pendingLayout.clear();
}

void MainWindow::allOutputsOff()
{
  // a script in a loop would switch on again: it ends too, and until it has
  // it may switch off only
  ScriptService *scripts = m_session->host()->scripts();
  const int running = int(scripts->running().size());
  m_session->host()->scpi()->revokeOutputs();
  if (OutputRegistry::instance().count() > 0)
    m_session->host()->scpi()->lockRemote();   // nor may a client in the network
  scripts->stopAll();
  if (OutputRegistry::instance().allOff() > 0 && !OutputRegistry::instance().offPending().isEmpty())
    showOffMessage(tr("Switching all outputs off ..."), 6000);
  if (running > 0)
    Q_EMIT m_wid->error(tr("Emergency off: %n script(s) stopped", nullptr, running));
}

bool MainWindow::waitUntil(const std::function<bool()> &done, int ms)
{
  if (done())
    return true;
  QEventLoop loop;
  QTimer look, timeout;
  QObject::connect(&look, &QTimer::timeout, &loop, [&] { if (done()) loop.quit(); });
  QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
  timeout.setSingleShot(true);
  look.start(20);
  timeout.start(ms);
  loop.exec(QEventLoop::ExcludeUserInputEvents);
  return done();
}

QStringList MainWindow::outputsOffBeforeClose(const QList<MeterController *> &devices, bool everyOne)
{
  struct Asked
  {
    QString name;
    QPointer<OutputDevice> device;
    bool pending() const { return device && device->offPending(); }
  };
  QList<Asked> asked;
  for (const MeterController *ctl : devices)
  {
    OutputDevice *device = ctl->outputDevice();
    if (!device)
      continue;
    // one that is away and was off when last seen has nothing to confirm
    // a hidden output that is on counts too (R31-05)
    const QList<int> shown = device->shownChannels();
    bool reach = false;
    for (int ch = 0; ch < device->channelCount() && !reach; ++ch)
      reach = device->offReaches(ch) && (device->outputOn(ch) || (shown.contains(ch) && device->isConnected(ch)));
    if (!reach)
      continue;
    asked << Asked{ ctl->deviceName(), device };
    device->allOff(everyOne);
  }
  waitUntil([&asked] { return std::none_of(asked.cbegin(), asked.cend(), [](const Asked &a) { return a.pending(); }); }, kOffWaitMs);
  QStringList names;
  for (const Asked &a : std::as_const(asked))
    if (a.pending() && !names.contains(a.name))
      names << a.name;
  return names;
}

QStringList MainWindow::closeDevice(const QString &id, QList<int> *channels)
{
  // looked up each time: it may go while we wait
  auto pending = [this, &id]
  {
    const MeterController *ctl = m_session->controller("device:" + id);
    return ctl && ctl->offPending();
  };
  QStringList notOff;
  if (!waitUntil([&pending] { return !pending(); }, kOffWaitMs))
  {
    const MeterController *ctl = m_session->controller("device:" + id);
    notOff << ctl->deviceName();
    if (channels)
      *channels = ctl->offPendingChannels();
  }
  m_session->close(id);
  return notOff;
}

void MainWindow::removeFromBench(const QString &id)
{
  if (!keepRecordingOf(id, tr("Closing it discards its recording, which is not saved.")))
    return;
  const MeterController *ctl = m_session->controller("device:" + id);
  if (!ctl)
    return;
  // one asked off already is waited for in closeDevice()
  const QList<int> goingOff = ctl->offPendingChannels();
  auto isOn = [&goingOff](const OutputDevice *device)
  {
    if (!device)
      return false;
    // every channel: one hidden while on goes on without QtDMM too (R31-05)
    for (int ch = 0; ch < device->channelCount(); ++ch)
      if (device->outputOn(ch) && !goingOff.contains(ch))
        return true;
    return false;
  };
  // which: a hidden one is not on the front (R31 B2)
  auto onNames = [&goingOff](const OutputDevice *device)
  {
    QStringList names;
    const QList<int> shown = device->shownChannels();
    const auto *card = qobject_cast<const RelayCard *>(device);
    for (int ch = 0; ch < device->channelCount(); ++ch)
      if (device->outputOn(ch) && !goingOff.contains(ch))
      {
        const QString name = card ? card->name(ch) : tr("CH%1").arg(ch + 1);
        names << (shown.contains(ch) ? name : tr("%1 (hidden)").arg(name));
      }
    return names.join(QLatin1String(", "));
  };
  QStringList notOff;
  if (isOn(ctl->outputDevice()))
  {
    QMessageBox box(QMessageBox::Question, tr("QtDMM: Remove from bench"),
                    plainText(tr("On at %1: %2. Left on, it goes on without QtDMM.").arg(ctl->deviceName(), onNames(ctl->outputDevice()))),
                    QMessageBox::Cancel, this);
    QPushButton *off = box.addButton(tr("&Switch off and remove"), QMessageBox::AcceptRole);
    const QPushButton *leave = box.addButton(tr("&Leave on and remove"), QMessageBox::DestructiveRole);
    box.setDefaultButton(off);
    box.setEscapeButton(QMessageBox::Cancel);
    box.exec();
    const QAbstractButton *answer = box.clickedButton();
    if (answer != off && answer != leave)
      return;
    // a SCPI client may have closed it meanwhile
    MeterController *still = m_session->controller("device:" + id);
    if (!still)
      return;
    if (answer == off)
      notOff = outputsOffBeforeClose({ still }, true);
  }
  // what did not confirm has had its time
  if (notOff.isEmpty())
    notOff = closeDevice(id);
  else
    m_session->close(id);
  warnNotOff(notOff);
}

void MainWindow::endRemoteControl()
{
  const QScopedValueRollback<bool> ending(m_ending, true);
  ScriptService *scripts = m_session->host()->scripts();
  // a stopped script gets its time for `finally`, then it is ended
  scripts->stopAll();
  waitUntil([scripts] { return scripts->running().isEmpty(); }, 3000);
  m_session->host()->scpi()->releaseOutputs();
  auto pending = [] { return OutputRegistry::instance().offPending(); };
  if (waitUntil([&pending] { return pending().isEmpty(); }, kOffWaitMs))
    return;
  QStringList names;
  for (const QObject *device : pending())
    for (const MeterController *ctl : m_session->controllers())
      if (ctl->outputDevice() == device)
        names << ctl->deviceName();
  warnNotOff(names);
}

void MainWindow::warnNotOff(const QStringList &names)
{
  if (names.isEmpty())
    return;
  AppLog::warning("app", "closed without confirmation that the outputs are off: " + names.join(", "));
  // by a signal nobody is there to read it
  if (!m_bySignal)
    QMessageBox::warning(this, tr("Outputs"), plainText(tr("%1 did not confirm that its outputs are off. Switch them off at the device.")
                                                          .arg(names.join(", "))));
}

QStringList MainWindow::outputNames(const QList<QObject *> &devices) const
{
  // the names as in the sidebar
  QStringList names;
  for (const QObject *device : devices)
    for (const MeterController *ctl : m_session->controllers())
      if (NodeRunner::outputsOf(ctl) == device)   // a simulated one's too
        names << ctl->deviceName();
  return names;
}

void MainWindow::showStatus(const QString &text, const QString &tip, bool stays)
{
  m_error->setFullText(text);
  m_error->setToolTip(tip);
  // "Exported to ..." has been read after a while
  if (stays)
    m_errorAge.stop();
  else
    m_errorAge.start();
}

void MainWindow::showOffMessage(const QString &text, int ms)
{
  m_offMessage = text;
  statusBar()->showMessage(text, ms);
}

void MainWindow::endStatusMessage(const QString &text)
{
  if (!text.isEmpty() && statusBar()->currentMessage() == text)
    statusBar()->clearMessage();
}

void MainWindow::showOffPending()
{
  // who has not said "off"
  const QStringList names = outputNames(OutputRegistry::instance().offPending());
  m_offWarning->setVisible(!names.isEmpty());
  const QString text = tr("NOT CONFIRMED OFF: %1").arg(names.join(", "));
  if (names.isEmpty())
    m_offWarning->clear();   // the next time it is logged again
  if (names.isEmpty() || text == m_offWarning->fullText())
    return;
  m_offWarning->setFullText(text);
  AppLog::warning("app", "outputs not confirmed off: " + names.join(", "));
}

// Applies the settings and puts the window where it was, or sizes it to the views shown.
void MainWindow::placeWindow()
{
  QRect winRect = m_wid->settingsDialog()->winRect();

  m_wid->applySLOT();
  // the layout of the windows; the dock state of versions before the MDI
  // window (MainWindow/state) is not taken over
  restoreWindows();

  setMinimumSize(19 * em(), 13 * em());
  // winRect() falls back to 500 x 350: only a stored width means a stored
  // geometry; a first start lets the window manager place the window
  const bool stored = m_wid->settings()->getInt("Position/width", 0) > 0;
  if (stored && m_wid->settingsDialog()->generalPage()->saveWindowPosition())
    move(winRect.x(), winRect.y());
  // the views shown at the start count as grown for; the table column gets
  // the width the window has for it
  for (QMdiSubWindow *w : { m_meterWin, m_graphWin, m_readingsWin, m_poincareWin, m_histogramWin, m_heatmapWin })
    if (!w->isHidden())
      m_grown.insert(w);
  if (m_grown.contains(m_readingsWin) || m_grown.contains(m_poincareWin) || m_grown.contains(m_histogramWin) || m_grown.contains(m_heatmapWin))
    m_arranger->setTableWidth(growthFor(m_readingsWin).width());
  if (stored && m_wid->settingsDialog()->generalPage()->saveWindowSize())
  {
    resize(winRect.width(), winRect.height());
    m_userSized = m_wid->settings()->getBool("Windows/user-sized", false);
  }
  else
  {
    // from the content: an instrument, plus what each shown view adds; the
    // front panels grow it when their meters connect
    QSize start(28 * em(), 22 * em());
    for (QMdiSubWindow *w : { m_graphWin, m_readingsWin, m_poincareWin, m_histogramWin, m_heatmapWin })
      if (m_grown.contains(w))
        start += growthFor(w);
    // at least 800×600 at the first start, the views fill it; they grow
    // it once they need more
    m_content = start;
    start = start.expandedTo(QSize(800, 600));
    const QRect av = screen()->availableGeometry();
    resize(qMin(start.width(), int(av.width() * 0.84)), qMin(start.height(), int(av.height() * 0.84)));
  }
  if (!m_content.isValid())
    m_content = size();
  m_expectSize = size();
}

void MainWindow::updateEmptyStart()
{
  const QList<QMdiSubWindow *> graphWins = graphWindows();
  const bool showsFile = std::any_of(graphWins.cbegin(), graphWins.cend(), [this](QMdiSubWindow *w) { return graphViewOf(w)->showsFile(); });
  // a script's results are something to see too, without a device
  const bool empty = m_session->controllers().isEmpty() && m_pendingOpen.isEmpty() && !showsFile
                     && m_session->host()->results()->columns().isEmpty();
  const bool noDevices = m_wid->devices()->list().isEmpty();
  m_emptyConnect->setVisible(!noDevices);
  // nothing to see behind the start page; checked stays what comes back
  for (QAction *a : { m_displayAction, m_meterAction, m_poincareAction, m_xyAction, m_histogramAction, m_heatmapAction, action_Graph, m_readingsAction })
    a->setEnabled(!empty);
  // [E 09.11.] a project or a bench makes no sense without a device
  if (m_benchActions.constFirst()->isEnabled() == noDevices)
  {
    for (QAction *a : m_benchActions)
      a->setEnabled(!noDevices);
    updateProjectSidebar();
    updateRecentWorkspaces();
  }
  // nothing connected: nothing to save or move as a bench; loading stays
  for (QAction *a : { m_saveBench, m_saveBenchAs, m_newBench, m_benchIntoProject })
    a->setEnabled(!noDevices && !m_session->controllers().isEmpty());
  fillEmptyProject();
  // the project's window stays at hand beside the start page
  m_basketBeside = empty && !noDevices && !m_basketWin->isHidden();
  if (empty)
  {
    // the last device closed: its messages go with it
    if (m_emptyStart->isHidden())
      for (ElidedLabel *l : { m_error, m_info })
      {
        l->clear();
        l->setToolTip(QString());
      }
    m_emptyStart->raise();
  }
  m_emptyStart->setVisible(empty);
  placeEmptyStart();
}

void MainWindow::placeEmptyStart()
{
  const bool beside = m_basketBeside && !m_emptyStart->isHidden();
  // the others stay where they are, under the start page
  m_arranger->setHeld(beside);
  QRect r = m_mdi->rect();
  if (beside)
  {
    // the project's window over a column at the right, like the readings table
    const QWidget *vp = m_mdi->viewport();
    const int column = qMin(vp->width() / 2, qMax(320, m_basketWin->minimumSizeHint().width()));
    m_basketWin->setGeometry(vp->width() - column, 0, column, vp->height());
    m_basketWin->raise();
    r.setWidth(vp->x() + vp->width() - column);
  }
  m_emptyStart->setGeometry(r);
}

void MainWindow::addDevice(int start, const ValueRef &input)
{
  AddDeviceDlg dlg(m_wid->devices(), this);
  dlg.setPorts(Transport::availablePorts() + m_wid->settings()->customPorts());
  dlg.setSigrokExe(m_wid->settings()->getString("Port settings/sigrok_exe", "sigrok-cli"));
  dlg.setPlacesInUse(placesInUse());
  // a calculated value's settings, filled in for a new one
  dlg.setNodeEditors([this, input](AddDeviceDlg::Connection kind)
  {
    if (kind == AddDeviceDlg::Simulated)
      return makeNodeEditor(GeneratorNode::kType, QString(), nullptr, tr("Simulated"));
    if (kind == AddDeviceDlg::SimulatedPsu)
      return makeNodeEditor(SimPsuNode::kType, QString(), nullptr, tr("Power supply"));
    if (kind == AddDeviceDlg::SimulatedGen)
      return makeNodeEditor(SimGenNode::kType, QString(), nullptr, tr("Function generator"));
    if (kind == AddDeviceDlg::SimulatedLoad)
      return makeNodeEditor(SimLoadNode::kType, QString(), nullptr, tr("Electronic load"));
    if (kind == AddDeviceDlg::SimulatedRelay)
      return makeNodeEditor(SimRelayNode::kType, QString(), nullptr, tr("Relay card"));
    if (kind == AddDeviceDlg::Integral)
      return makeNodeEditor(IntegralNode::kType, QString(), nullptr, QString(), input);
    if (kind == AddDeviceDlg::Scripted)
      return makeNodeEditor(ScriptNode::kType, QString(), nullptr, tr("Script"));
    if (kind == AddDeviceDlg::Setpoint)
      return makeNodeEditor(SetpointNode::kType, QString(), nullptr, QString(), input);
    return makeNodeEditor(FormulaNode::kType, QString(), nullptr, tr("Calculated"));
  });
  // straight to a calculated value's settings ("Integrate..." of a value)
  if (start >= 0)
    dlg.chooseConnection(static_cast<AddDeviceDlg::Connection>(start));
  if (dlg.exec() != QDialog::Accepted)
    return;
  const bool node = AddDeviceDlg::isNode(dlg.connection());
  QVariantMap keys = dlg.keys();
  if (!node)
    keys.insert("Port settings/device", SerialDevice::stableDevice(keys.value("Port settings/device").toString()));
  const int before = int(m_wid->devices()->list().size());
  // a find that is one of My devices changes that entry: no second one
  QString id = dlg.knownDevice();
  if (id.isEmpty())
    id = m_wid->devices()->add(node ? m_wid->devices()->uniqueName(dlg.name()) : dlg.name(), keys);
  else
  {
    m_wid->devices()->update(id, keys);
    m_wid->devices()->rename(id, dlg.name());
  }
  // Connect: in My devices and connected; Save only: My devices alone
  if (dlg.target() == AddDeviceDlg::Connect)
    openBeside(id);
  // the second device: from now on there is a choice
  if (DeviceSidebar::opensAfterAdd(before, int(m_wid->devices()->list().size())))
  {
    showSidebar(true);
    m_wid->settings()->setBool("Windows/sidebar", true);
  }
}

QMap<QString, const MeterController *> MainWindow::placeOwners() const
{
  QMap<QString, const MeterController *> owners;
  auto add = [&owners](const QVariantMap &keys, const MeterController *ctl)
  {
    // a formula is no port: any number of meters may compute it
    const QString place = DeviceLibrary::place(keys);
    if (!place.isEmpty() && !place.startsWith(QLatin1String("calc ")))
      owners.insert(place, ctl);
  };
  for (const MeterController *ctl : m_session->controllers())
    if (const std::optional<MyDevice> device = m_wid->devices()->find(ctl->deviceId()))
      add(device->keys, ctl);
  return owners;
}

QMap<QString, QString> MainWindow::placesInUse() const
{
  QMap<QString, QString> inUse;
  const QMap<QString, const MeterController *> owners = placeOwners();
  for (auto it = owners.constBegin(); it != owners.constEnd(); ++it)
    inUse.insert(it.key(), tr("Connected: %1").arg(it.value()->deviceName()));
  return inUse;
}

// "Ripple › Bench 1 – QtDMM": the project and the bench in use, either
// alone when the other is not; without both the devices, "QtDMM: UT61E,
// Victron". With the --config-id when one is given
void MainWindow::updateWindowTitle()
{
  QString title = APP_NAME;
  if (!m_configId.isEmpty())
    title += QString(" [%1]").arg(m_configId);
  QStringList where;
  const QString project = m_basket ? m_basket->folder() : QString();
  if (!project.isEmpty() && projectShown())
    where << BasketWidget::projectName(project);
  // a bench without a name of its own by its file, as the sidebar has it;
  // with a project only one of it (in its folder), until saved there [V 09.11.]
  const bool benchInProject = project.isEmpty()
                              || (!m_workspaceFile.isEmpty()
                                  && BasketWidget::projectOf(m_workspaceFile, project) == project);
  if ((!m_workspaceName.isEmpty() || !m_workspaceFile.isEmpty()) && benchInProject)
    where << (m_workspaceName.isEmpty() ? QFileInfo(m_workspaceFile).completeBaseName() : m_workspaceName);
  if (!where.isEmpty())
  {
    setWindowTitle(where.join(QStringLiteral(" \u203A ")) + QStringLiteral(" \u2013 ") + title);
    return;
  }
  QStringList names;
  for (const MeterController *ctl : m_session->controllers())
    names << ctl->deviceName();
  setWindowTitle(names.isEmpty() ? title : QString("%1: %2").arg(title, names.join(", ")));
}

void MainWindow::setConsoleLogging(bool on)
{
  if (on)
    QLoggingCategory::setFilterRules("qtdmm.hid.debug=true\nqtdmm.ble.debug=true\nqtdmm.mdns.debug=true\nqtdmm.scpi.debug=true\nqtdmm.usbtmc.debug=true");
  m_wid->setConsoleLogging(on);
}

void MainWindow::setUseTextLabel(bool on)
{
  Qt::ToolButtonStyle Style = Qt::ToolButtonTextUnderIcon;
  if (!on)
    Style = Qt::ToolButtonIconOnly;
  toolBarDMM->setToolButtonStyle(Style);
  toolBarMenu->setToolButtonStyle(Style);
  // the script editor's toolbar looks the same
  if (m_scriptsMenu)
  {
    m_scriptsMenu->editor()->setToolButtonStyle(Style);
    placeScriptButtons();
  }
}

void MainWindow::toggleRecordingSLOT()
{
  if (m_running)
    action_Stop->trigger();
  else if (action_Start->isEnabled())
    action_Start->trigger();
}

void MainWindow::setFullScreen(bool on)
{
  if (on)
    showFullScreen();
  else
    showNormal();
}

void MainWindow::setToolbarsHidden(bool hide)
{
  // locked: they come back so when unlocked
  if (m_arranger && m_arranger->locked())
  {
    m_beforeLock.toolbars = !hide;
    return;
  }
  for (QToolBar *bar : { toolBarDMM, toolBarMenu })
    bar->setVisible(!hide);
}

void MainWindow::toolbarHiddenHint()
{
  Settings *settings = m_wid->settings();
  if (!m_toolbars->isChecked() || !settings->getBool("Windows/toolbar-hint", true))
    return;
  const QString key = m_toolbars->shortcut().toString(QKeySequence::NativeText);
  const QString menuKey = action_Menu->shortcut().toString(QKeySequence::NativeText);
  QString text = key.isEmpty() ? tr("The toolbar is hidden. The arrow at the right end of the status line "
                                    "brings it back.")
                               : tr("The toolbar is hidden. %1 brings it back, and so does the arrow at the right "
                                    "end of the status line.").arg(key);
  if (!menuKey.isEmpty())
    text += ' ' + tr("The menu opens with %1.").arg(menuKey);
  QMessageBox box(QMessageBox::Information, tr("Hide toolbar"), text, QMessageBox::Ok, this);
  auto *again = new QCheckBox(tr("&Do not show this again"), &box);
  box.setCheckBox(again);
  box.exec();
  if (again->isChecked())
  {
    settings->setBool("Windows/toolbar-hint", false);
    settings->save();   // set only stages it, get reads the file
  }
}

void MainWindow::startSLOT()
{
  // a recording viewed and not saved yet: the new one clears it
  if (!m_wid->confirmRecording())
    return;
  if (!m_wid->askRecordingLength())
    return;
  // all meters connected record, the leading one sets the pace (DeviceSession)
  m_wid->startSLOT();
}

void MainWindow::runningSLOT(bool on)
{
  m_running = on;
  if (on)
    action_Graph->setChecked(true);   // a recording wants to be seen

  action_Start->setEnabled(!on);
  action_Stop->setEnabled(on);
  action_Print->setEnabled(!on);
  action_Import->setEnabled(!on);
  updateRecorderActions();
}

void MainWindow::connectSLOT(bool on)
{
  action_Start->setEnabled(on);
  action_Stop->setEnabled(on && m_running);
  // whether it records is runningSLOT()'s: an alarm's program has the port
  // a while and the recording runs on
  updateRecorderActions();
}

void MainWindow::updateRecorderActions()
{
  const auto state = RecordingStore::State(m_wid->recordingState());
  const bool recording = state == RecordingStore::Record;
  action_Record->setEnabled(recording ? action_Stop->isEnabled() : action_Start->isEnabled());
  action_Record->setIcon(QIcon(new RecordIconEngine(recording)));
  action_Record->setText(recording ? tr("&Stop") : tr("Rec&ord"));
  const QString key = action_Record->shortcut().toString(QKeySequence::NativeText);
  action_Record->setToolTip(QString("%1 (%2)").arg(recording ? tr("Stop recording") : tr("Start recording"), key));
  // each graph's own record button
  for (const GraphView *view : std::as_const(m_graphViews))
    view->graph()->timeBar()->setRecordEnabled(action_Record->isEnabled(), action_Record->toolTip());
  action_Live->setEnabled(!recording);
  action_Live->setChecked(state == RecordingStore::Live);
  if (m_labPlotLive)
    m_labPlotLive->setEnabled(recording || (m_live && m_live->isRunning()));
}

void MainWindow::on_action_Help_triggered()
{
  if (!m_helpDlg)
    m_helpDlg = new HelpDlg(m_wid->settings(), this);
  m_helpDlg->show();
  m_helpDlg->raise();
  m_helpDlg->activateWindow();
}

void MainWindow::on_action_About_triggered()
{
  QMessageBox about(this);
  about.setWindowTitle(tr("About QtDMM"));
  about.setIconPixmap(QPixmap(":/Symbols/qtdmm_64.png"));
  about.setTextFormat(Qt::RichText);
  about.setText(tr("<h2>QtDMM %1</h2>"
                   "<p>A readout and transient recorder for digital multimeters.</p>"
                   "<p>Built with <b>Qt</b> %2. Licensed under the <b>GNU GPL 3 or later</b> "
                   "(versions before 0.9.0 under GPL 2 or later).</p>"
                   "<p>0.9.5 onwards: tuxmaster and contributors, see the AUTHORS file.<br>"
                   "0.9.3 and before: &copy; 2001-2016 M. Toussaint "
                   "&lt;<a href='mailto:qtdmm@mtoussaint.de'>qtdmm@mtoussaint.de</a>&gt;</p>"
                   "<p>Website: <a href='https://qtdmm.de'>qtdmm.de</a> &middot; "
                   "Contact: <a href='mailto:hello@qtdmm.de'>hello@qtdmm.de</a><br>"
                   "Source and bug reports: <a href='https://github.com/qtdmm/QtDMM'>github.com/qtdmm/QtDMM</a><br>"
                   "Symbols from the <b>Oxygen</b> and <b>Breeze</b> icon themes of the KDE community (LGPL 3); "
                   "QtDMM's own symbols are drawn in its style.</p>")
                .arg(APP_VERSION).arg(qVersion()));

  // The device list used to be pasted in here as a table; it lives in the
  // handbook now, where it is readable, searchable on the web and generated
  // from the decoders instead of maintained by hand.
  QPushButton *devices = about.addButton(tr("Supported devices..."), QMessageBox::ActionRole);
  about.addButton(QMessageBox::Close);
  about.setDefaultButton(QMessageBox::Close);
  about.exec();

  if (about.clickedButton() == devices)
  {
    on_action_Help_triggered();
    m_helpDlg->showPage("supported-devices.md");
  }
}

void MainWindow::showDeviceTerminal(const QString &id)
{
  MeterController *ctl = m_session->controller("device:" + id);
  if (!ctl || !ctl->dmm())
    return;
  showScpiTerminal();
  m_scpiTerminal->attachTo(ctl->dmm(), ctl->deviceName().isEmpty() ? ctl->sourceInfo().name : ctl->deviceName());
}

void MainWindow::showScpiTerminal(const QString &entry)
{
  if (!m_scpiTerminal)
    m_scpiTerminal = new ScpiTerminal(m_wid->settings(), this);
  if (!entry.isEmpty())
    m_scpiTerminal->connectTo(entry);
  m_scpiTerminal->show();
  m_scpiTerminal->raise();
  m_scpiTerminal->activateWindow();
}

void MainWindow::on_action_Menu_triggered()
{
  if (!m_menu)
  {
    m_menu = new QMenu(this);
    m_menu->addAction(action_Configure);
    m_menu->addAction(m_sidebarAction);
    // for the whole bench, also without the graph
    m_menu->addAction(action_Record);
    m_menu->addSeparator();
    // as on the toolbar
    m_menu->addAction(m_displayAction);
    m_menu->addAction(m_meterAction);
    m_menu->addAction(m_poincareAction);
    m_menu->addAction(m_histogramAction);
    m_menu->addAction(m_heatmapAction);
    m_menu->addAction(m_xyAction);
    m_menu->addAction(action_Graph);
    m_menu->addAction(m_readingsAction);
    m_menu->addAction(m_resultsAction);
    m_menu->addAction(m_basketAction);
    // Arrange has its button next to the menu's; here only while the toolbar is hidden
    m_arrangeEntry = new QAction(m_arrangeMenu->title(), m_menu);
    m_arrangeEntry->setMenu(m_arrangeMenu);
    m_menu->addAction(m_arrangeEntry);
    m_menu->addMenu(m_designMenu);
    m_menu->addAction(m_toolbars);
    m_menu->addAction(m_fullScreen);
    m_menu->addSeparator();
    m_menu->addAction(action_Help);
    m_menu->addAction(action_Direct_help);
    m_menu->addAction(m_logAction);
    m_menu->addAction(m_scpiTerminalAction);
    m_menu->addAction(action_About);
    m_menu->addAction(m_updateAction);
    m_menu->addSeparator();
    // other QtDMMs with settings of their own
    QAction *profiles = m_menu->addAction(QIcon::fromTheme("system-users"), tr("Profile&s..."));
    profiles->setObjectName("action_Profiles");
    connect(profiles, &QAction::triggered, this, [this]
    {
      ProfilesDlg dlg(m_wid->settings()->configDir(), m_configId, true, this);
      dlg.exec();
    });
    m_menu->addAction(action_Quit);
  }
  m_arrangeEntry->setVisible(m_toolbars->isChecked());

  // below the menu button; with the toolbar hidden at the top right of the window
  QWidget* widget = this->toolBarMenu->widgetForAction(this->action_Menu);
  if (widget && widget->isVisible())
  {
    m_menu->popup(widget->mapToGlobal(
      QPoint( widget->width() - m_menu->sizeHint().width(), widget->height())
    ));
  }
  else
    m_menu->popup(mapToGlobal(QPoint(width() - m_menu->sizeHint().width(), 0)));
}

void MainWindow::saveForQuit()
{
  // what is saved is the layout as it is unlocked: the window's size, the
  // bars, the title bars
  m_lockedAtQuit = m_arranger->locked();
  if (m_lockedAtQuit)
    setLayoutLocked(false);
  storeDisplaySLOT();
  // the settings dialog saves "Show display" as well: without auto-save it
  // keeps the start layout's
  if (!autoSaveBench())
    m_wid->settingsDialog()->guiPage()->setShowDisplay(m_startDisplay);
  // dock layout (meter position, floating state, size) and toolbar layout
  saveWindows();
  m_wid->settings()->setInt("ReadingLog/max-rows", m_readings->maxRows());
  // "last used" in the Profiles dialog
  m_wid->settings()->setString(Profiles::kLastUsed, QDateTime::currentDateTime().toString(Qt::ISODate));
  // the profile's picture in the Profiles dialog: the windows as they were left, as Save bench takes them
  if (isVisible())
  {
    const QPixmap shot = m_mdi->grab().scaledToWidth(480, Qt::SmoothTransformation);
    if (!shot.save(Profiles::previewFile(m_wid->settings()->fileName()), "JPG", 80))
      AppLog::info("app", "the profile's picture could not be written");
  }
}

void MainWindow::quitBySignal()
{
  m_bySignal = true;
  QCoreApplication::quit();   // closes the windows: closeEvent()
}

bool MainWindow::confirmQuitScripts(int running)
{
  QMessageBox box(QMessageBox::Question, tr("QtDMM: Quit"),
                  tr("%n script(s) still running. Quitting stops them.", nullptr, running), QMessageBox::NoButton, this);
  QPushButton *quit = box.addButton(tr("&Quit"), QMessageBox::AcceptRole);
  box.setDefaultButton(box.addButton(QMessageBox::Cancel));
  box.exec();
  return box.clickedButton() == quit;
}

void MainWindow::closeEvent(QCloseEvent *ev)
{
  // one question for the bench and the recordings; closeWin() asks no more.
  // By a signal (kill, Ctrl+C, logging out) nobody is there to answer: no
  // question, what is not saved goes to the log (R22-07)
  if (m_ending)
  {
    ev->ignore();   // under way already
    return;
  }
  const QScopedValueRollback<bool> quitting(m_quitting, true);
  {
    // an export under way is finished first, a signal meanwhile waits too
    const QScopedValueRollback<bool> ending(m_ending, true);
    m_wid->finishExport();
  }
  if (m_bySignal)
  {
    // the bench as at Ctrl+Q with "Save the bench on exit" (R22-08)
    if (!saveBenchAtExit())
      AppLog::warning("app", QString("Quit by signal: the bench %1 changed, not saved%2")
                               .arg(QFileInfo(m_workspaceFile).completeBaseName(),
                                    autoSaveBench() ? QString(": writing it failed") : QString(" (Save the bench on exit is off)")));
    if (const QStringList unsaved = m_wid->unsavedRecordings(); !unsaved.isEmpty())
      AppLog::warning("app", "Quit by signal: recordings not saved: " + unsaved.join(", "));
  }
  else if (const int n = int(m_session->host()->scripts()->running().size()); n > 0 && !confirmQuitScripts(n))
  {
    ev->ignore();
    return;
  }
  else if (!leaveBench(tr("QtDMM: Quit"), m_wid->unsavedRecordings(), tr("Quit without saving")))
  {
    ev->ignore();
    return;
  }
  endRemoteControl();
  saveForQuit();
  if (m_wid->closeWin(false))
    ev->accept();
  else
    ev->ignore();
}

// ---------------------------------------------------------------- MDI windows

QMdiSubWindow *MainWindow::addView(QWidget *view, const QString &title, int role, const QString &name)
{
  QMdiSubWindow *win = m_mdi->addSubWindow(view);
  // closing a window hides it; its action brings it back
  win->setAttribute(Qt::WA_DeleteOnClose, false);
  win->setWindowTitle(title);
  win->setWindowIcon(windowIcon());
  win->setObjectName(name);
  win->installEventFilter(this);
  m_arranger->addWindow(win, static_cast<MdiArranger::Role>(role));
  return win;
}

QAction *MainWindow::windowAction(QMdiSubWindow *win, const QString &text, const char *shortcut,
                               const char *icon, const QString &whatsThis)
{
  auto *action = new QAction(QIcon::fromTheme(icon), text, this);
  action->setShortcut(QKeySequence(shortcut));
  action->setWhatsThis(whatsThis);
  bindWindowAction(action, win);
  return action;
}

void MainWindow::bindWindowAction(QAction *action, QMdiSubWindow *win)
{
  action->setCheckable(true);
  action->setProperty("window", QVariant::fromValue<QObject *>(win));
  connect(action, &QAction::toggled, win, [this, win](bool on)
  {
    // the view inside may have been closed with the window before (Qt
    // closes it along): show it again, or the window stays empty
    if (on && win->widget())
      win->widget()->show();
    win->setVisible(on);
    if (on)
    {
      m_mdi->setActiveSubWindow(win);
      if (!m_restoring)
        growFor(win);
    }
  });
}

// A window was closed with its title bar button, or shown: its action follows.
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == m_mdi->viewport()
      && (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop))
  {
    auto *drag = static_cast<QDropEvent *>(event);
    const QMimeData *data = drag->mimeData();
    const bool value = data->hasFormat(DeviceSidebar::kValueMime);
    const QString id = QString::fromUtf8(data->data(DeviceSidebar::kDeviceMime));
    if (!value && (id.isEmpty() || m_session->controller("device:" + id)))
      return false;
    // taken, but the sidebar keeps its row (no move)
    drag->setDropAction(Qt::IgnoreAction);
    drag->accept();
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)
    {
      drag->setDropAction(Qt::CopyAction);
      return true;
    }
    if (value)
      dropValue(ValueRef::fromString(QString::fromUtf8(data->data(DeviceSidebar::kValueMime))),
                drag->position().toPoint());
    else
      openBeside(id);
    return true;
  }
  if (watched == m_mdi && event->type() == QEvent::Resize && !m_emptyStart->isHidden())
    placeEmptyStart();
  // closing a window (its title bar button, Ctrl+F4) only hides it: a real
  // close would close the view inside as well, and it would not come back
  if (event->type() == QEvent::Close)
    if (auto *win = qobject_cast<QMdiSubWindow *>(watched))
    {
      // an analog meter added goes; not inside its own event
      if (m_added.contains(win))
        QTimer::singleShot(0, this, [this, w = QPointer<QMdiSubWindow>(win)]
        {
          if (w)
            removeAddedWindow(w);
        });
      win->hide();
      event->ignore();
      return true;
    }
  // minimizing the main window hides its children spontaneously; they are
  // not closed, so only explicit show/hide counts (isHidden() stays false)
  if ((event->type() == QEvent::Show || event->type() == QEvent::Hide) && !event->spontaneous())
    for (QAction *a : { m_displayAction, m_meterAction, m_readingsAction, m_poincareAction, m_histogramAction, m_heatmapAction, action_Graph,
                        m_basketAction })
      if (a && a->property("window").value<QObject *>() == watched)
      {
        const bool visible = !static_cast<QWidget *>(watched)->isHidden();
        if (a->isChecked() != visible && !m_restoring)
        {
          QSignalBlocker block(a);
          a->setChecked(visible);
          // the settings dialog keeps its own "Show display": update it, or
          // the next OK there would bring the display back
          if (a == m_displayAction)
            storeDisplaySLOT();
        }
      }
  // the front panels share the LCD key: on while one of them shows. Hidden
  // one by one (their window menu), it stayed on, and its first click only
  // switched it off - the panels seemed gone for good
  if ((event->type() == QEvent::Show || event->type() == QEvent::Hide) && !event->spontaneous() && !m_restoring)
    if (auto *win = qobject_cast<QMdiSubWindow *>(watched); win && panelWindows().contains(win))
    {
      const QList<QMdiSubWindow *> panels = panelWindows();
      const bool anyShown = std::any_of(panels.cbegin(), panels.cend(), [](const QMdiSubWindow *w) { return !w->isHidden(); });
      if (m_displayAction->isChecked() != anyShown)
      {
        QSignalBlocker block(m_displayAction);
        m_displayAction->setChecked(anyShown);
        storeDisplaySLOT();
      }
    }
  return QMainWindow::eventFilter(watched, event);
}

void MainWindow::toggleGraphRecording(GraphView *graphView)
{
  if (m_session->isRecording())
  {
    action_Stop->trigger();
    return;
  }
  // only the devices whose values it shows; one with a file says nothing about them
  QStringList sources;
  if (!graphView->showsFile())
    for (const ValueRef &v : graphView->model()->values())
      sources << v.source;
  m_session->setRecordingScope(sources);
  action_Start->trigger();
  if (!m_session->isRecording())
    m_session->clearRecordingScope();   // cancelled
}

void MainWindow::graphToLive(GraphView *graphView)
{
  if (graphView->showsFile())
    graphView->closeFile();
  else
    action_Live->trigger();
}

void MainWindow::editLimits(MeterController *ctl, bool enable, int id)
{
  LimitTest t = ctl->limitTest();
  if (enable)
    t.enabled = true;
  if (id >= 0)
    t.value = ValueRef(id);
  const Reading r = ctl->lastReading(t.value.id);
  const double reading = r.overload || r.noNumber() || r.text.isEmpty() ? std::nan("") : r.value;
  LimitDlg dlg(t, r.baseUnit.isEmpty() && t.value.id == 0 ? ctl->baseUnit() : r.baseUnit, reading, this);
  QPointer<MeterController> meter(ctl);   // it may close meanwhile
  if (dlg.exec() == QDialog::Accepted && meter)
  {
    LimitTest chosen = dlg.limitTest();
    chosen.value = t.value;
    meter->setLimitTest(chosen);
  }
}

void MainWindow::addAlarm(const ValueRef &value)
{
  MeterController *ctl = m_session->controller(value);
  if (!ctl)
    return;
  AlarmPrefs *page = m_wid->settingsDialog()->alarmPage();
  const AlarmPrefs::Device device = page->device(ctl->source());
  QList<Alarm> alarms = ctl->alarms()->alarms();
  Alarm al;
  al.name = AlarmPrefs::alarmName(int(alarms.size()) + 1);
  al.value = ValueRef(value.id);
  AlarmDlg dlg(al, device.units, device.valueNames, this, device.scripts, device.outputs);
  QPointer<MeterController> meter(ctl);
  if (dlg.exec() != QDialog::Accepted || !meter)
    return;
  alarms << dlg.alarm();
  meter->setAlarms(alarms);
}

void MainWindow::showSidebar(bool show)
{
  // the views keep their room and their arrangement: the window grows by
  // the sidebar's width and shrinks again, unless it fills the screen
  const bool keep = isVisible() && !isMaximized() && !isFullScreen() && show != m_sidebarDock->isVisible();
  const int before = m_mdi->width();
  m_sidebarDock->setVisible(show);
  m_sidebarAction->setChecked(show);
  if (keep)
  {
    layout()->activate();
    const int dw = before - m_mdi->width();
    const int maxW = screen()->availableGeometry().width() - (frameGeometry().width() - width());
    m_content.rwidth() += dw;
    if (dw != 0)
      resizeOnScreen(QSize(qMin(width() + dw, maxW), height()));
  }
  updateOpenDevices();
}

void MainWindow::updateServices()
{
  QList<DeviceSidebar::Service> rows;
  for (const ServiceState &state : m_session->host()->services())
  {
    DeviceSidebar::Service row;
    row.id = state.id;
    row.name = state.name;
    row.running = state.running;
    row.active = state.clients > 0;
    row.address = state.address;
    row.failed = !state.running && !state.error.isEmpty();
    row.value = state.running ? QString::number(state.port) : row.failed ? tr("failed") : tr("off");
    const QString clients = state.clients == 1 ? tr("1 client") : tr("%1 clients").arg(state.clients);
    if (row.failed)
      row.tooltip = tr("%1 could not start: %2. Double-click for its settings.").arg(state.name, state.error);
    else if (!state.running)
      row.tooltip = tr("%1 is off. Double-click for its settings.").arg(state.name);
    else if (state.id == QLatin1String("hislip"))
      row.tooltip = tr("HiSLIP for VISA (NI-VISA, LabVIEW, PyVISA): %1, %2 connected.").arg(state.address, clients);
    else if (state.id == QLatin1String("webview"))
    {
      row.tooltip = state.clients == 1
                      ? tr("Web view: %1, 1 browser watching. Double-click opens it.").arg(state.address)
                      : tr("Web view: %1, %2 browsers watching. Double-click opens it.").arg(state.address).arg(state.clients);
      if (!state.announced.isEmpty())
        row.tooltip += ' ' + tr("Announced as \"%1\" (without the link's secret).").arg(state.announced);
    }
    else if (state.id == QLatin1String("vxi11"))
      row.tooltip = tr("VXI-11 for VISA and lxi-tools: %1, %2 connected.").arg(state.address, clients);
    else
      row.tooltip = tr("SCPI server (raw socket) on %1, %2 connected.").arg(state.address, clients);
    rows << row;
  }
  m_sidebar->setServices(rows);
}

void MainWindow::showWebViewCode()
{
  const QString url = m_session->host()->webViewUrl();
  if (url.isEmpty())
    return;
  auto *dlg = new QDialog(this);
  dlg->setAttribute(Qt::WA_DeleteOnClose);
  dlg->setWindowTitle(tr("Web view"));
  auto *layout = new QVBoxLayout(dlg);
  auto *code = new QLabel(dlg);
  code->setPixmap(QPixmap::fromImage(qrCodeImage(url, 6)));
  code->setAlignment(Qt::AlignCenter);
  layout->addWidget(code);
  auto *link = new QLabel(url, dlg);
  link->setTextInteractionFlags(Qt::TextSelectableByMouse);
  link->setAlignment(Qt::AlignCenter);
  layout->addWidget(link);
  auto *hint = new QLabel(tr("Scan it with a phone or tablet in the same network. Whoever has the link can watch."), dlg);
  hint->setWordWrap(true);
  layout->addWidget(hint);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
  connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
  layout->addWidget(buttons);
  dlg->show();
}

// A reading as the sidebar shows it: "1.5 V DC", "OL", "" without a number.
static QString readingText(const Reading &r)
{
  if (r.overload)
    return QStringLiteral("OL");
  if (r.noNumber())
    return QString();
  QString prefix;
  const QString value = SiPrefix::format(r.value, r.baseUnit, &prefix);
  // as the displays write the unit: °C, not the stored C
  return QString("%1 %2 %3").arg(value.left(8), SiPrefix::displayText(prefix + r.baseUnit), couplingText(r.port.defining))
    .trimmed();
}

bool MainWindow::editSources(ValueMenu::View view, MeterView *meter, PoincareView *plot, GraphView *graph,
                             HistogramView *histogram, HeatmapView *heatmap)
{
  if (view == ValueMenu::View::Graph)
  {
    if (!graph)
      graph = currentGraph();
    return editGraphSources(graph);
  }
  if (!meter)
    meter = meterViewOf(m_meterWin);
  if (!plot)
    plot = poincareViewOf(m_poincareWin);
  if (!histogram)
    histogram = histogramViewOf(m_histogramWin);
  if (!heatmap)
    heatmap = heatmapViewOf(m_heatmapWin);
  // the open meters with their values
  QList<SourcesDlg::Meter> meters;
  QList<ValueRef> all;
  for (const MeterController *ctl : m_session->controllers())
  {
    SourcesDlg::Meter meter;
    meter.source = ctl->source();
    meter.name = ctl->deviceName();
    for (int id = 0; id < ctl->valueCount(); ++id)
    {
      meter.values << otherValueRow(ctl, id).name;
      all << ValueRef(id, meter.source);
    }
    meters << meter;
  }
  const bool several = view == ValueMenu::View::Table || view == ValueMenu::View::Heatmap;
  QList<ValueRef> chosen;
  QString name;
  switch (view)
  {
    case ValueMenu::View::Table:
      name = tr("Readings table");
      for (const ValueRef &v : std::as_const(all))
        if (tableShows(v))
          chosen << v;
      break;
    case ValueMenu::View::Meter:
      name = meter->meter()->windowTitle();
      chosen << meter->value();
      break;
    case ValueMenu::View::Histogram:
      name = histogram->plot()->windowTitle();
      chosen << histogram->value();
      break;
    case ValueMenu::View::Heatmap:
      name = heatmap->plot()->windowTitle();
      chosen << heatmap->value(0) << heatmap->value(1) << heatmap->value(2);
      break;
    default:
      name = plot->plot()->windowTitle();
      chosen << plot->value();
      break;
  }
  QList<ValueRef> picked;
  ValueRef pickedZ;
  if (view == ValueMenu::View::Heatmap)
  {
    SourcesDlg dlg(name, meters, chosen.value(0), chosen.value(1), chosen.value(2), this);
    if (dlg.exec() != QDialog::Accepted)
      return false;
    picked << dlg.xValue() << dlg.yValue();
    pickedZ = dlg.zValue();
  }
  else
  {
    SourcesDlg dlg(name, several, meters, this);
    dlg.setChosen(chosen);
    if (dlg.exec() != QDialog::Accepted)
      return false;
    picked = dlg.chosen();
  }
  if (!several && picked.isEmpty())
    return false;
  switch (view)
  {
    case ValueMenu::View::Table:
    {
      // the meters of the values picked
      ReadingsModel *log = m_readings->log();
      QStringList sources;
      for (const ValueRef &v : std::as_const(all))
      {
        log->setValueHidden(v, !picked.contains(v));
        if (picked.contains(v) && !sources.contains(v.source))
          sources << v.source;
      }
      if (sources != tableSources())
      {
        m_tableMeters = sources;
        applyTableSources();
      }
      m_readingsAction->setChecked(true);
      break;
    }
    case ValueMenu::View::Meter:
      meter->setValue(picked.first());
      if (meter == meterViewOf(m_meterWin))
        m_meterAction->setChecked(true);
      break;
    case ValueMenu::View::Histogram:
      histogram->setValue(picked.first());
      if (histogram == histogramViewOf(m_histogramWin))
        m_histogramAction->setChecked(true);
      break;
    case ValueMenu::View::Heatmap:
      heatmap->setValues(picked[0], picked[1], pickedZ);
      if (heatmap == heatmapViewOf(m_heatmapWin))
        m_heatmapAction->setChecked(true);
      break;
    default:
      plot->setValue(picked.first());
      if (plot == poincareViewOf(m_poincareWin))
        m_poincareAction->setChecked(true);
      break;
  }
  updateOpenDevices();
  return true;
}

bool MainWindow::editXYSources(XYView *view)
{
  if (!view)
    return false;
  QList<SourcesDlg::Meter> meters;
  for (const MeterController *ctl : m_session->controllers())
  {
    SourcesDlg::Meter meter;
    meter.source = ctl->source();
    meter.name = ctl->deviceName();
    for (int id = 0; id < ctl->valueCount(); ++id)
      meter.values << otherValueRow(ctl, id).name;
    meters << meter;
  }
  SourcesDlg dlg(view->plot()->windowTitle(), meters, view->xValue(), view->yValue(), this);
  if (dlg.exec() != QDialog::Accepted)
    return false;
  view->setValues(dlg.xValue(), dlg.yValue());
  return true;
}

void MainWindow::dropValue(const ValueRef &value, const QPoint &pos)
{
  // the window under the drop, the topmost first
  QMdiSubWindow *win = nullptr;
  const QList<QMdiSubWindow *> wins = m_mdi->subWindowList(QMdiArea::StackingOrder);
  for (auto it = wins.crbegin(); it != wins.crend() && !win; ++it)
    if ((*it)->isVisible() && (*it)->geometry().contains(pos))
      win = *it;
  if (MeterView *meter = meterViewOf(win))
    meter->setValue(value);
  else if (PoincareView *plot = poincareViewOf(win))
    plot->setValue(value);
  else if (HistogramView *histogram = histogramViewOf(win))
    histogram->setValue(value);
  else if (HeatmapView *heatmap = heatmapViewOf(win))
    heatmap->setValues(value, heatmap->value(1), heatmap->value(2));
  else if (GraphView *graphView = graphViewOf(win))
  {
    // one more curve; a graph showing a file has none of a device
    if (graphView->showsFile())
    {
      statusBar()->showMessage(tr("A graph showing a loaded recording takes no values of a device: Back to the device in its menu"), 6000);
      return;
    }
    QList<ValueRef> values = graphView->model()->values();
    if (!values.contains(value))
      graphView->model()->setValues(values << value);
  }
  else if (win == m_readingsWin)
    setTableShown(value, true);
  else if (FrontPanel *panel = panelOf(win))
  {
    // a front panel shows its own device's values: the big line
    if (!panel->controller() || panel->controller()->source() != value.source)
    {
      statusBar()->showMessage(tr("A front panel shows the values of its own device"), 4000);
      return;
    }
    const int before = panel->value().id;
    QList<int> small = panel->secondaries();
    if (const qsizetype at = small.indexOf(value.id); at >= 0)
      small[at] = before;
    panel->setValue(value);
    panel->setSecondaries(small);
    panel->controller()->setMinMaxValue(value.id);
  }
  else
  {
    // the free area: a new view for it
    QMenu menu(this);
    QAction *meter = menu.addAction(m_newMeterAction->icon(), tr("New &needle meter"));
    QAction *plot = menu.addAction(m_newPoincareAction->icon(), tr("New &Poincaré plot"));
    QAction *histogram = menu.addAction(m_newHistogramAction->icon(), tr("New &histogram"));
    QAction *heatmap = menu.addAction(m_newHeatmapAction->icon(), tr("New &heatmap"));
    QAction *graph = menu.addAction(action_Graph->icon(), tr("In the &graph"));
    QAction *newGraph = menu.addAction(action_Graph->icon(), tr("New g&raph"));
    QAction *chosen = menu.exec(m_mdi->viewport()->mapToGlobal(pos));
    if (chosen == meter)
      newView(Added::Meter, value);
    else if (chosen == plot)
      newView(Added::Poincare, value);
    else if (chosen == histogram)
      newView(Added::Histogram, value);
    else if (chosen == heatmap)
      newView(Added::Heatmap, value, true);
    else if (chosen == newGraph)
      newView(Added::Graph, value);
    else if (chosen == graph)
    {
      // the first graph; one more curve
      GraphView *first = graphViewOf(m_graphWin);
      if (first->showsFile())
        first->closeFile();
      QList<ValueRef> values = first->model()->values();
      if (!values.contains(value))
        first->model()->setValues(values << value);
      showGraphWindow(m_graphWin);
    }
  }
  updateOpenDevices();
}

QString MainWindow::sourceName(const QString &source) const
{
  const QString id = source.startsWith("device:") ? source.mid(7) : QString();
  if (const std::optional<MyDevice> device = m_wid->devices()->find(id))
    return device->name;
  return source;
}

QStringList MainWindow::tableSources() const
{
  if (!m_tableMeters.isEmpty())
    return m_tableMeters;
  QStringList all;
  for (const MeterController *ctl : m_session->controllers())
    all << ctl->source();
  return all;
}

bool MainWindow::tableShows(const ValueRef &value) const
{
  return tableSources().contains(value.source) && !m_readings->log()->hiddenValues().contains(value);
}

void MainWindow::setTableShown(const ValueRef &value, bool shown)
{
  const QString source = value.source;
  auto refOf = [source](int id) { return ValueRef(id, source); };
  ReadingsModel *log = m_readings->log();
  const MeterController *ctl = m_session->controller(source);
  const int count = ctl ? ctl->valueCount() : kMaxValues;
  QStringList sources = tableSources();
  if (shown && !sources.contains(source))
  {
    // a meter comes in with this value only
    for (int id = 0; id < count; ++id)
      log->setValueHidden(refOf(id), id != value.id);
    m_tableMeters = sources << source;
    applyTableSources();
    return;
  }
  log->setValueHidden(refOf(value.id), !shown);
  // none of its values left: it goes out of the table
  bool any = false;
  for (int id = 0; id < count; ++id)
    any = any || !log->hiddenValues().contains(refOf(id));
  if (!any)
  {
    for (int id = 0; id < kMaxValues; ++id)
      log->setValueHidden(refOf(id), false);
    sources.removeAll(source);
    m_tableMeters = sources;
    applyTableSources();
  }
}

void MainWindow::applyTableSources()
{
  ReadingsModel *log = m_readings->log();
  const int rows = log->maxRows();
  const QStringList sources = tableSources();
  // a column with the meter's name with more than one, or with the
  // function's of an "x in 1" device
  const bool functions = std::any_of(sources.cbegin(), sources.cend(), [this](const QString &source)
  {
    const MeterController *ctl = m_session->controller(source);
    return ctl && ctl->functions().size() > 1;
  });
  log->setDevices(sources.size() > 1 || functions, QString(), [this](const QString &source) { return sourceName(source); });
  log->setValueDeviceNames([this](const QString &source, int id)
  {
    const MeterController *ctl = m_session->controller(source);
    return ctl ? ctl->nameOf(id) : sourceName(source);
  });
  // the rows the meters' recorders hold, merged by time, into the table's own store
  QList<LoggedReading> merged;
  for (const MeterController *ctl : m_session->controllers())
    if (sources.contains(ctl->source()))
      for (int i = 0; i < ctl->recorder()->readingCount(); ++i)
      {
        LoggedReading row = ctl->recorder()->readingAt(i);
        row.source = ctl->source();
        merged << row;
      }
  std::stable_sort(merged.begin(), merged.end(),
                   [](const LoggedReading &a, const LoggedReading &b) { return a.when < b.when; });
  log->setStore(nullptr);
  log->setMaxRows(rows);
  log->store()->logRows(merged);
  connectTableSources();
}

void MainWindow::connectTableSources()
{
  for (const QMetaObject::Connection &c : std::as_const(m_tableLinks))
    disconnect(c);
  m_tableLinks.clear();
  const QStringList sources = tableSources();
  ReadingsModel *log = m_readings->log();
  for (MeterController *ctl : m_session->controllers())
    if (sources.contains(ctl->source()))
    {
      m_tableLinks << connect(ctl, &MeterController::reading, log, &ReadingsModel::appendReading);
      // its alarms mark the table too
      m_tableLinks << connect(ctl, &MeterController::markRequested, log,
                              [log, ctl](const QColor &color, const QString &name, bool, bool table)
      {
        if (table)
          log->markLast(color, tr("%1: %2").arg(ctl->deviceName(), name));
      });
    }
}

DeviceSidebar::Value MainWindow::otherValueRow(const MeterController *ctl, int id) const
{
  const Reading r = ctl->lastReading(id);
  DeviceSidebar::Value row;
  row.id = id;
  if (r.msecs <= 0)
    row.name = tr("Value %1").arg(id + 1);
  else
  {
    row.name = ctl->valueName(id);
    row.text = readingText(r);
  }
  const ValueRef value(id, ctl->source());
  // a curve where one sees it
  QStringList inGraphs;
  for (QMdiSubWindow *win : graphWindows())
    if (const QColor color = win->isHidden() ? QColor() : graphViewOf(win)->graph()->drawnColor(value); color.isValid())
    {
      if (!row.color.isValid())
        row.color = color;   // the first graph's
      inGraphs << win->windowTitle();
    }
  // the views showing it, for the marks of its row
  // the device's panel, an "x in 1" device's function panels
  row.views << inGraphs;
  for (QMdiSubWindow *win : QList<QMdiSubWindow *>{ m_panelWins.value(ctl->source()) } + m_functionWins.values(ctl->source()))
    if (const FrontPanel *panel = win && !win->isHidden() ? panelOf(win) : nullptr;
        panel && (panel->value().id == id || panel->secondaries().contains(id)))
    {
      row.onPanel = true;
      row.views << win->windowTitle();
    }
  for (QMdiSubWindow *win : meterWindows())
    if (const MeterView *meter = meterViewOf(win); meter && !win->isHidden() && meter->value() == value)
    {
      ++row.meters;
      row.views << win->windowTitle();
    }
  for (QMdiSubWindow *win : poincareWindows())
    if (const PoincareView *plot = poincareViewOf(win); plot && !win->isHidden() && plot->value() == value)
    {
      ++row.poincares;
      row.views << win->windowTitle();
    }
  for (QMdiSubWindow *win : histogramWindows())
    if (const HistogramView *histogram = histogramViewOf(win); histogram && !win->isHidden() && histogram->value() == value)
    {
      ++row.histograms;
      row.views << win->windowTitle();
    }
  for (QMdiSubWindow *win : heatmapWindows())
    if (const HeatmapView *heatmap = heatmapViewOf(win); heatmap && !win->isHidden()
        && (heatmap->value(0) == value || heatmap->value(1) == value || heatmap->value(2) == value))
      row.views << win->windowTitle();
  return row;
}

void MainWindow::updateOpenDevices()
{
  // pressed while a device of the bench is connected (also by SCPI, its menu)
  bool any = false;
  for (const MeterController *ctl : m_session->controllers())
    any = any || ctl->isWanted();
  action_Connect->setChecked(any);
  action_Connect->setEnabled(!m_session->controllers().isEmpty());
  action_Reset->setEnabled(!m_session->controllers().isEmpty());
  if (!m_sidebarDock->isVisible())
    return;
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  QList<DeviceSidebar::OpenDevice> rows;
  for (const MeterController *ctl : m_session->controllers())
  {
    DeviceSidebar::OpenDevice row;
    row.id = ctl->deviceId();
    row.name = ctl->deviceName();
    row.connected = ctl->isWanted();
    // the dot green while readings come in; why none come is on the front panel
    const Reading &r = ctl->lastReading();
    row.active = row.connected && ctl->shortState().isEmpty() && r.msecs > 0 && now - r.msecs < 3000;
    // its values, with what the graph shows
    for (int value = 0; value < ctl->valueCount(); ++value)
      row.values << otherValueRow(ctl, value);
    // an "x in 1" device: a row for each function (concept redesign 29.11.)
    if (const QList<DeviceFunction> functions = ctl->functions(); functions.size() > 1)
      for (int f = 0; f < functions.size(); ++f)
      {
        DeviceSidebar::OpenDevice::Function fn;
        fn.key = functions[f].key;
        fn.name = functions[f].name;
        fn.ids = functions[f].ids;
        QMdiSubWindow *win = m_panelWins.value(ctl->source());
        for (QMdiSubWindow *w : m_functionWins.values(ctl->source()))
          if (f > 0 && w->objectName().endsWith('.' + fn.key))
            win = w;
        fn.shown = win && !win->isHidden();
        // what tripped stays with its function (OVP of the supply)
        if (functions[f].kind == DeviceFunction::Kind::Supply && ctl->powerSupply())
          for (int ch = 0; ch < ctl->powerSupply()->channelCount() && fn.fault.isEmpty(); ++ch)
            fn.fault = ctl->powerSupply()->state(ch).fault;
        row.functions << fn;
      }
    rows << row;
  }
  m_sidebar->setOpenDevices(rows);
}

void MainWindow::pointToViews(const ValueRef &value)
{
  const MeterController *ctl = m_session->controller(value.source);
  if (!ctl)
    return;
  const DeviceSidebar::Value row = otherValueRow(ctl, value.id);
  QList<QMdiSubWindow *> wins;
  if (row.onPanel)
    wins << m_panelWins.value(value.source);
  for (QMdiSubWindow *win : graphWindows())
    if (!win->isHidden() && graphViewOf(win)->graph()->drawnColor(value).isValid())
      wins << win;
  for (QMdiSubWindow *win : meterWindows())
    if (const MeterView *meter = meterViewOf(win); meter && !win->isHidden() && meter->value() == value)
      wins << win;
  for (QMdiSubWindow *win : poincareWindows())
    if (const PoincareView *plot = poincareViewOf(win); plot && !win->isHidden() && plot->value() == value)
      wins << win;
  for (QMdiSubWindow *win : histogramWindows())
    if (const HistogramView *histogram = histogramViewOf(win); histogram && !win->isHidden() && histogram->value() == value)
      wins << win;
  for (QMdiSubWindow *win : heatmapWindows())
    if (const HeatmapView *heatmap = heatmapViewOf(win); heatmap && !win->isHidden()
        && (heatmap->value(0) == value || heatmap->value(1) == value || heatmap->value(2) == value))
      wins << win;
  // a frame in the selection colour for a moment, above what the view draws
  for (QMdiSubWindow *win : std::as_const(wins))
  {
    auto *mark = new QFrame(win);
    mark->setAttribute(Qt::WA_TransparentForMouseEvents);
    mark->setStyleSheet(QString("QFrame { border: 3px solid %1; background: transparent; }")
                          .arg(palette().color(QPalette::Highlight).name()));
    mark->setGeometry(win->rect());
    mark->show();
    mark->raise();
    QTimer::singleShot(900, mark, &QObject::deleteLater);
  }
}

void MainWindow::editPanelValues(FrontPanel *panel)
{
  MeterController *ctl = panel->controller();
  QStringList names;
  for (int id = 0; id < ctl->valueCount(); ++id)
    names << otherValueRow(ctl, id).name;
  PanelValuesDlg dlg(names, panel->value().id, panel->secondaries(), this);
  QPointer<FrontPanel> open(panel);   // they may close meanwhile
  QPointer<MeterController> meter(ctl);
  if (dlg.exec() != QDialog::Accepted || !open || !meter)
    return;
  panel->setValue(ValueRef(dlg.mainValue(), ctl->source()));
  // its min/max memory follows the big line
  ctl->setMinMaxValue(dlg.mainValue());
  panel->setSecondaries(dlg.secondaries());
  updateOpenDevices();
}

void MainWindow::deviceSettings(const QString &id, bool settingsTab)
{
  const std::optional<MyDevice> device = m_wid->devices()->find(id);
  if (!device)
    return;
  // a calculated or simulated value (also one of before): its node, no meter settings
  if (device->isNode() || LegacyNodes::isLegacy(device->keys))
  {
    QString name = device->name;
    const std::optional<QVariantMap> keys = editNode(id, device->keys, &name);
    if (!keys)
      return;
    if (name != device->name)
      m_wid->devices()->rename(id, m_wid->devices()->uniqueName(name));
    if (*keys != device->keys)
      applyEntryKeys(id, *keys);
    return;
  }
  DeviceSettingsDlg dlg(device->name, this);
  dlg.settings()->setPorts(Transport::availablePorts() + m_wid->settings()->customPorts());
  dlg.settings()->setSigrokExe(m_wid->settings()->getString("Port settings/sigrok_exe", "sigrok-cli"));
  dlg.load(device->keys);
  dlg.setStatus([this, id] { return deviceStatus(id); });
  dlg.setFrameSource([this, id]
  {
    const MeterController *ctl = m_session->controller("device:" + id);
    return ctl ? ctl->dmm() : nullptr;
  });
  // the Data tab marks the range of the reading on the display
  dlg.setReading([this, id]() -> std::optional<Reading>
  {
    const MeterController *ctl = m_session->controller("device:" + id);
    if (!ctl)
      return std::nullopt;
    return ctl->lastReading();
  });
  // the names of a connected microcontroller's values, beside their units
  if (const MeterController *ctl = m_session->controller("device:" + id))
  {
    QStringList names;
    for (int i = 0; i < kMaxValues; ++i)
      names << ctl->valueName(i);
    dlg.settings()->setValueNames(names);
  }
  // Connect, as the sidebar's menu
  dlg.setConnect([this, id] { return m_sidebar->isConnected(id); }, [this, id] { openBeside(id); });
  if (settingsTab)
    dlg.showTab(DeviceSettingsDlg::SettingsTab);
  // the help beside the dialog: a child of it, the dialog blocks the others
  connect(&dlg, &DeviceSettingsDlg::helpRequested, &dlg, [this, &dlg](const QString &page)
  {
    auto *help = new HelpDlg(m_wid->settings(), &dlg);
    help->setAttribute(Qt::WA_DeleteOnClose);
    help->showPage(page);
    help->show();
  });
  if (dlg.exec() != QDialog::Accepted)
    return;
  QVariantMap keys = dlg.keys();
  keys.insert("Port settings/device", SerialDevice::stableDevice(keys.value("Port settings/device").toString()));
  if (DeviceLibrary::entryKeys(keys) == device->keys)
    return;   // nothing changed: the meter stays connected, the recording too
  applyEntryKeys(id, keys);
}

void MainWindow::applyEntryKeys(const QString &id, const QVariantMap &keys)
{
  const std::optional<MyDevice> before = m_wid->devices()->find(id);
  const bool samePlace = before && DeviceLibrary::place(before->keys) == DeviceLibrary::place(keys);
  m_wid->devices()->update(id, keys);
  // a device connected takes them at once: connected anew, its panel stays
  // as it was; its recording not saved: only when asked, else next time
  MeterController *ctl = m_session->controller("device:" + id);
  if (ctl && !keepRecordingOf(id, tr("The changes connect it anew, which discards its recording, which is not saved.")))
  {
    statusBar()->showMessage(tr("%1: the changes take effect when it is connected next").arg(ctl->deviceName()), 6000);
    return;
  }
  if (ctl)
  {
    if (QMdiSubWindow *win = m_panelWins.value(ctl->source()))
    {
      FrontPanel *panel = panelOf(win);
      PanelState state;
      state.value = panel->value();
      state.folded = panel->foldChosen();
      if (panel->secondariesChosen())
        state.secondaries = panel->secondaries();
      state.shown = !win->isHidden();
      if (m_panelLcd.contains(ctl->source()))
        state.lcdVariant = m_panelLcd.value(ctl->source());
      m_panelStates.insert(id, state);
    }
    // a calculated value keeps its state (an integral its sum) when its
    // inputs stay: only its settings changed
    QJsonObject nodeState;
    QList<ValueRef> nodeInputs;
    QString nodeType;
    if (const NodeRunner *runner = NodeRunner::of(ctl))
    {
      nodeState = runner->node()->state();
      nodeInputs = runner->node()->inputs();
      nodeType = runner->node()->type();
    }
    QList<int> offChannels;
    const QStringList notOff = closeDevice(id, &offChannels);
    openBeside(id);
    // the same device: it still has to switch off; at another port it may be another one
    if (MeterController *again = m_session->controller("device:" + id); again && samePlace)
      again->switchOff(offChannels);
    if (NodeRunner *runner = NodeRunner::of(m_session->controller("device:" + id));
        runner && !nodeState.isEmpty() && runner->node()->type() == nodeType)
    {
      QStringList before, after;
      for (const ValueRef &r : std::as_const(nodeInputs))
        before << r.toString();
      for (const ValueRef &r : runner->node()->inputs())
        after << r.toString();
      if (before == after)
        runner->node()->setState(nodeState);
    }
    warnNotOff(notOff);
  }
}

QString MainWindow::deviceStatus(const QString &id) const
{
  const std::optional<MyDevice> device = m_wid->devices()->find(id);
  if (!device)
    return QString();
  auto para = [](const QString &text) { return QString("<p>%1</p>").arg(text.toHtmlEscaped()); };
  const MeterController *ctl = m_session->controller("device:" + id);
  if (!ctl)
  {
    const MeterController *owner = placeOwners().value(DeviceLibrary::place(device->keys));
    return para(owner ? tr("Its port is in use by %1.").arg(owner->deviceName())
                      : tr("Not connected. Connect takes it out of My devices."));
  }
  QString state;
  const Reading last = ctl->lastReading();
  const qint64 ago = last.msecs > 0 ? (QDateTime::currentMSecsSinceEpoch() - last.msecs) / 1000 : -1;
  switch (ctl->linkState())
  {
    case MeterConnection::LinkState::Closed:     state = tr("Not connected."); break;
    case MeterConnection::LinkState::Connecting: state = tr("Connecting ..."); break;
    case MeterConnection::LinkState::Timeout:    state = tr("Connected, but the meter sends nothing."); break;
    case MeterConnection::LinkState::Error:      state = tr("The connection went away; QtDMM tries again."); break;
    case MeterConnection::LinkState::Connected:
      state = ago >= 0 && ago < 3 ? tr("Connected, readings are coming in.")
                                  : tr("Connected, no reading for %n s.", "", int(qMax(qint64(0), ago)));
      break;
  }
  QString html = para(state);
  if (ago >= 0)
    html += para(tr("Last reading %n s ago.", "", int(ago)));
  if (last.battery == Battery::Low)
    html += para(tr("The meter's battery is low."));
  else if (last.battery == Battery::Mid)
    html += para(tr("The meter's battery is half full."));
  else if (last.battery == Battery::Full)
    html += para(tr("The meter's battery is full."));
  // its values with their readings
  QString rows;
  for (int value = 0; value < ctl->valueCount(); ++value)
  {
    const DeviceSidebar::Value row = otherValueRow(ctl, value);
    rows += QString("<tr><td>%1&nbsp;&nbsp;</td><td>%2&nbsp;&nbsp;</td><td align=\"right\">%3</td></tr>")
              .arg(value + 1).arg(row.name.toHtmlEscaped(), row.text.toHtmlEscaped());
  }
  if (!rows.isEmpty())
    html += "<table cellspacing=\"0\" cellpadding=\"2\">" + rows + "</table>";
  return html;
}

void MainWindow::openBeside(const QString &id, bool waitForDevice)
{
  const std::optional<MyDevice> device = m_wid->devices()->find(id);
  if (!device)
    return;
  // one port, one reader
  if (const MeterController *owner = placeOwners().value(DeviceLibrary::place(device->keys)))
  {
    statusBar()->showMessage(owner->deviceId() == id ? tr("%1 is connected already").arg(device->name)
                                                     : tr("%1: its port is in use by %2").arg(device->name, owner->deviceName()),
                             4000);
    return;
  }
  QString error;
  if (const MeterController *ctl = m_session->open(id, &error, waitForDevice); ctl && ctl->dmm() && !ctl->dmm()->isOpen())
    statusBar()->showMessage(tr("%1: waiting for the device").arg(device->name), 4000);
  else if (ctl)
    statusBar()->showMessage(tr("%1 connected").arg(device->name), 4000);
  // one that does not connect said why in the status bar already
  else if (!error.startsWith("-240,"))
    m_error->setFullText(error.section(',', 1));
}

void MainWindow::syncArrangeActions()
{
  m_arrangeTop->setChecked(m_arranger->mode() == MdiArranger::DisplaysOnTop);
  m_arrangeLeft->setChecked(m_arranger->mode() == MdiArranger::DisplaysOnLeft);
  m_arrangeFixed->setChecked(m_arranger->mode() == MdiArranger::Fixed);
  m_arrangeFree->setChecked(m_arranger->mode() == MdiArranger::Free);
  m_titleBars->setChecked(m_arranger->titleBarsHidden());
}

void MainWindow::setLayoutLocked(bool locked)
{
  if (locked == m_arranger->locked())
    return;
  // what shows, hides, adds or closes windows, and the ways to the bars
  QList<QAction *> actions { m_titleBars, m_toolbars, m_sidebarAction, action_Menu, m_arrangeTop, m_arrangeLeft,
                             m_arrangeFixed, m_arrangeFree, m_displayAction, m_meterAction, m_readingsAction,
                             m_poincareAction, m_histogramAction, m_heatmapAction, m_basketAction, m_projectAction,
                             action_Graph };
  actions.removeAll(nullptr);
  if (locked)
  {
    m_beforeLock.sidebar = !m_sidebarDock->isHidden();   // also before the window shows (a locked start)
    m_beforeLock.toolbars = !m_toolbars->isChecked();
    m_beforeLock.size = size();
    m_beforeLock.content = m_content;
    m_beforeLock.enabled.clear();
    for (QAction *a : std::as_const(actions))
    {
      m_beforeLock.enabled.insert(a, a->isEnabled());
      a->setEnabled(false);
    }
    // the window keeps its size, the views take the sidebar's room
    if (m_beforeLock.sidebar)
    {
      m_sidebarDock->hide();
      m_sidebarAction->setChecked(false);
      updateOpenDevices();
    }
    setToolbarsHidden(true);   // not by m_toolbars: no hint, and it comes back as it was
    m_emptyStart->setEnabled(false);   // its buttons add windows
    m_toolbarButton->hide();
    m_lockButton->show();
    m_arranger->setLocked(true);
  }
  else
  {
    m_arranger->setLocked(false);
    for (auto it = m_beforeLock.enabled.cbegin(); it != m_beforeLock.enabled.cend(); ++it)
      it.key()->setEnabled(it.value());
    m_beforeLock.enabled.clear();
    setToolbarsHidden(!m_beforeLock.toolbars);
    m_emptyStart->setEnabled(true);
    m_toolbarButton->show();
    m_lockButton->hide();
    if (m_beforeLock.sidebar)
    {
      m_sidebarDock->show();
      m_sidebarAction->setChecked(true);
      updateOpenDevices();
    }
    // the size it had, in case something moved it meanwhile
    if (!isMaximized() && !isFullScreen() && m_beforeLock.size.isValid())
    {
      m_content = m_beforeLock.content;
      resizeOnScreen(m_beforeLock.size);
    }
  }
  m_lockLayout->setChecked(locked);
}

void MainWindow::askUnlockLayout()
{
  if (QMessageBox::question(this, tr("QtDMM: Layout locked"), tr("Unlock the layout?"))
      == QMessageBox::Yes)
    setLayoutLocked(false);
}

void MainWindow::showLockHint()
{
  // at the start the window comes later: the 3 s count once it is there
  if (!isVisible())
  {
    QTimer::singleShot(200, this, &MainWindow::showLockHint);
    return;
  }
  const QString key = m_lockLayout->shortcut().toString(QKeySequence::NativeText);
  // over the main window, above the area's start page and windows
  auto *hint = new QLabel(tr("Layout locked - %1 unlocks it").arg(key), this);
  hint->setObjectName("ui_lockHint");
  hint->setAttribute(Qt::WA_TransparentForMouseEvents);
  hint->setAlignment(Qt::AlignCenter);
  hint->setMargin(16);
  QFont big = hint->font();
  big.setPointSizeF(big.pointSizeF() * 1.4);
  hint->setFont(big);
  hint->setStyleSheet(QStringLiteral("background: rgba(0, 0, 0, 170); color: white; border-radius: 8px;"));
  hint->adjustSize();
  hint->move(rect().center() - QPoint(hint->width() / 2, hint->height() / 2));
  hint->show();
  hint->raise();
  QTimer::singleShot(3000, hint, &QObject::deleteLater);
}

void MainWindow::updateToolbarButton()
{
  // an arrow where the toolbar goes or comes from
  const bool hidden = m_toolbars->isChecked();
  m_toolbarButton->setArrowType(hidden ? Qt::DownArrow : Qt::UpArrow);
  const QString key = m_toolbars->shortcut().toString(QKeySequence::NativeText);
  const QString tip = hidden ? tr("Show the toolbar") : tr("Hide the toolbar");
  m_toolbarButton->setToolTip(key.isEmpty() ? tip : QString("%1 (%2)").arg(tip, key));
}

void MainWindow::photoSetup()
{
  const QString project = m_basket->folder();
  if (project.isEmpty())
    return;
  if (!m_photoDlg)
  {
    m_photoDlg = new PhotoDlg(project, this);
    m_photoDlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(m_photoDlg, &PhotoDlg::error, m_wid, &InstanceWidget::error);
    // each photo: a mark in the table at its time, and a note in the graph
    // where one is shown
    connect(m_photoDlg, &PhotoDlg::photoAdded, this, [this](const QString &path, const QDateTime &when)
    {
      const QString title = tr("Photo");
      m_readings->log()->markAt(when, QColor::fromRgba(RecordingStore::kNoteColor), title);
      if (GraphView *view = currentGraph())
        view->graph()->addNote(-1, title, QFileInfo(path).fileName(), PhotoStore::relative(m_basket->folder(), path));
    });
    // a photo deleted in the dialog: its marks go along, in every graph
    connect(m_photoDlg, &PhotoDlg::photoRemoved, this, [this](const QString &path, const QDateTime &when)
    {
      m_readings->log()->unmarkAt(when, tr("Photo"));
      const QString photo = PhotoStore::relative(m_basket->folder(), path);
      for (QMdiSubWindow *w : m_mdi->subWindowList())
        if (GraphView *view = graphViewOf(w))
          for (int mark = view->graph()->markCount() - 1; mark >= 0; --mark)
            if (view->graph()->markPhoto(mark) == photo)
              view->graph()->removeMark(mark);
    });
  }
  m_photoDlg->show();
  m_photoDlg->raise();
  m_photoDlg->activateWindow();
}

void MainWindow::showPhoto(const QString &photo)
{
  const QString path = PhotoStore::absolute(m_basket->folder(), photo);
  if (!PhotoView::showPhoto(path, this))
    m_wid->error(tr("The photo %1 cannot be shown: not found in the open project.").arg(QDir::toNativeSeparators(photo)));
}

void MainWindow::resetGraph(GraphView *view)
{
  if (view->showsFile())
  {
    view->closeFile();
    return;
  }
  // a recording under way is the session's, one time base, saved as one:
  // all of it goes, as Clear in the toolbar
  if (m_session->isRecording())
  {
    action_Clear->trigger();
    return;
  }
  QStringList sources;
  bool unsaved = false;
  for (const ValueRef &v : view->model()->values())
    if (!sources.contains(v.source))
    {
      sources << v.source;
      if (const MeterController *ctl = m_session->controller(v.source))
        unsaved = unsaved || !m_wid->unsavedRecordings(ctl->deviceId()).isEmpty();
    }
  if (unsaved && !m_wid->keepUnsavedData(QCoreApplication::translate("InstanceWidget", "Clear deletes it."),
                                         QCoreApplication::translate("InstanceWidget", "Clear without saving")))
    return;
  m_session->resetRecordings(sources);
}

GraphView *MainWindow::currentGraph() const
{
  // the graph whose window is active, else the one used last, else the first
  if (GraphView *view = graphViewOf(m_mdi->activeSubWindow()))
    return view;
  return pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin);
}

GraphView *MainWindow::pictureGraph() const
{
  return m_pictureGraph && m_pictureGraph->graph()->isVisibleTo(m_mdi) ? m_pictureGraph.data() : nullptr;
}

// ---------------------------------------------------------------- window size

int MainWindow::em() const
{
  return QFontMetrics(font()).height();
}

QSize MainWindow::growthFor(QMdiSubWindow *win) const
{
  if (graphViewOf(win))
    return QSize(0, 18 * em());    // below the instruments
  if (isColumn(win))
    return QSize(19 * em(), 0);    // a column on the right
  if (isInstrument(win))
    return QSize(20 * em(), 0);    // next to the other instruments
  return QSize();
}

void MainWindow::growFor(QMdiSubWindow *win)
{
  if (m_grown.contains(win))
    return;
  m_grown.insert(win);
  // the front panels and the analog meter share the top row: the first of
  // them needs no room of its own
  if (isInstrument(win)
      && std::none_of(m_grown.cbegin(), m_grown.cend(), [this, win](const QObject *o)
                      { return o != win && isInstrument(qobject_cast<const QMdiSubWindow *>(o)); }))
    return;
  // the same for the readings table and the Poincaré plots in the column
  if (isColumn(win)
      && std::any_of(m_grown.cbegin(), m_grown.cend(), [this, win](const QObject *o)
                     { return o != win && isColumn(qobject_cast<const QMdiSubWindow *>(o)); }))
    return;
  const QSize before = size();
  autoGrow(growthFor(win));
  if (isColumn(win))
    m_arranger->setTableWidth(size().width() - before.width());
}

void MainWindow::autoGrow(const QSize &delta)
{
  if (m_userSized || !m_growEnabled)
    return;
  // maximized: the room is kept for when the window comes back
  if (isMaximized() || isFullScreen())
  {
    m_pendingGrow += delta;
    return;
  }
  const QRect av = screen()->availableGeometry();
  // Wayland neither tells a window where it is nor lets it move, so a
  // grown frame cannot be pulled back onto the screen: grow less there.
  // Compositors place new windows in the upper left part (Miriway at a
  // quarter of the width, KWin further left), which leaves room for 70 %.
  const double limit = QGuiApplication::platformName().startsWith("wayland") ? 0.70 : 0.84;
  const int maxW = int(av.width() * limit), maxH = int(av.height() * limit);
  const QSize s = size();
  m_content += delta;
  const QSize n(qMax(s.width(), qMin(m_content.width(), maxW)), qMax(s.height(), qMin(m_content.height(), maxH)));
  if (n != s)
    resizeOnScreen(n);
}

void MainWindow::resizeOnScreen(const QSize &n)
{
  const QRect av = screen()->availableGeometry();
  const QSize frameExtra = frameGeometry().size() - size();
  m_expectSize = n;
  resize(n);
  // stay on screen: move up/left when the grown frame would stick out
  QPoint p = pos();
  p.setX(qMax(av.left(), qMin(p.x(), av.right() + 1 - (n.width() + frameExtra.width()))));
  p.setY(qMax(av.top(), qMin(p.y(), av.bottom() + 1 - (n.height() + frameExtra.height()))));
  if (p != pos())
    move(p);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
  QMainWindow::resizeEvent(event);
  if (m_growEnabled && !m_unmaximizing && event->size() != m_expectSize && event->oldSize().isValid()
      && !isMaximized() && !isFullScreen())
    m_userSized = true;
}

void MainWindow::changeEvent(QEvent *event)
{
  QMainWindow::changeEvent(event);
  // the desktop switched between light and dark: the design afresh, or the
  // palettes set on the views and the sidebar's background stay the old
  // ones. Not again for the palette change the design itself makes
  if ((event->type() == QEvent::ThemeChange || event->type() == QEvent::ApplicationPaletteChange)
      && !m_designPending && (!m_designApplied.isValid() || m_designApplied.elapsed() > 500))
  {
    m_designPending = true;
    QTimer::singleShot(0, this, [this]
    {
      m_designPending = false;
      setDesign(Designs::current());
    });
  }
  if (event->type() != QEvent::WindowStateChange)
    return;
  // maximized is no size chosen: back from it, the window grows once for
  // the views shown meanwhile
  const bool full = isMaximized() || isFullScreen();
  if (!full && m_wasFull)
  {
    m_unmaximizing = true;
    // the window manager restores the size in steps; what it settles on is
    // the size the window had
    QTimer::singleShot(300, this, [this]
    {
      m_unmaximizing = false;
      m_expectSize = size();
      const QSize pending = m_pendingGrow;
      m_pendingGrow = QSize(0, 0);
      if (!pending.isNull() && !isMaximized() && !isFullScreen())
        autoGrow(pending);
    });
  }
  m_wasFull = full;
}

void MainWindow::showEvent(QShowEvent *event)
{
  QMainWindow::showEvent(event);
  // the window manager may still adjust the first size; what it settles on
  // is the start, not a size the user chose
  if (!m_growEnabled)
    QTimer::singleShot(300, this, [this]
    {
      m_expectSize = size();
      m_growEnabled = true;
    });
}

// ---------------------------------------------------------------- meter keys

void MainWindow::updateControls()
{
  for (QMdiSubWindow *win : panelWindows())
  {
    // the keys below the LCD are part of its window
    FrontPanel *panel = panelOf(win);
    m_arranger->setContentAspect(win, panel->minAspect(), panel->maxAspect(), panel->keysHeight(),
                                 panel->readableHeight(), panel->foldHeight(), panel->isOutput());
    // the first time a panel's keys appear, the window grows for them
    if (panel->keysShown() && !m_grown.contains(panel))
    {
      m_grown.insert(panel);
      autoGrow(QSize(0, 2 * em()));
    }
  }
  m_arranger->arrange();
}

void MainWindow::setDesign(int design)
{
  const auto d = static_cast<Designs::Design>(design);
  m_designApplied.start();
  Designs::apply(d);
  m_mdi->setBackground(Designs::areaBrush(d));
  QPalette empty = m_emptyStart->palette();
  empty.setBrush(QPalette::Window, Designs::areaBrush(d));
  m_emptyStart->setPalette(empty);
  // the instruments are drawn on a transparent background: the window's
  // (metal in Silver and Brushed metal) shows around them. The front
  // panels, not the LCDs: the meters' keys below them stand on the same sheet
  const QBrush frame = Designs::frameBrush(d);
  for (QMdiSubWindow *win : meterWindows())
    applyFrame(win->widget());
  applyFrame(m_readings, false);
  for (QMdiSubWindow *win : panelWindows())
    applyFrame(win->widget());
  const Designs::GraphColors g = Designs::graphColors(d);
  for (const GraphView *view : std::as_const(m_graphViews))
    view->graph()->setThemeColors(g.background, g.grid, g.labels, g.data);
  for (QMdiSubWindow *win : poincareWindows())
    applyPoincareColors(static_cast<PoincarePlot *>(win->widget()));
  for (QMdiSubWindow *win : xyWindows())
    applyPlotColors(static_cast<GraphCommon *>(win->widget()));
  for (QMdiSubWindow *win : histogramWindows())
    applyPlotColors(static_cast<GraphCommon *>(win->widget()));
  for (QMdiSubWindow *win : heatmapWindows())
    if (HeatmapView *view = heatmapViewOf(win))
      applyPlotColors(view->plot());
  applyPlotColors(m_results->plot());
  applyFrame(m_results, false);
  for (QAction *a : m_designMenu->actions())
    a->setChecked(a->data().toInt() == design);
  // at once, so the settings dialog shows the design of the menu (and its
  // OK does not set the one of before again)
  m_wid->settings()->setString("Windows/design", Designs::name(d));
  m_wid->settingsDialog()->guiPage()->setDesign(Designs::name(d));
}

void MainWindow::applyPoincareColors(PoincarePlot *plot)
{
  const Designs::Design d = Designs::current();
  const QBrush frame = Designs::frameBrush(d);
  const Designs::GraphColors g = Designs::graphColors(d);
  // the Poincaré plot on the background around the instruments, not on the
  // graph's: it stands next to the display and the meter. Not on a texture
  // though, the points would get lost in it: there on the graph's
  QBrush background = frame.style() != Qt::NoBrush ? frame : QApplication::palette().window();
  if (frame.style() == Qt::TexturePattern)
    background = g.background;
  plot->setThemeColors(background, g.grid, g.labels, g.data);
}

// The side plots on QCustomPlot (XY diagram, histogram, heatmap) on the
// design's frame, the graph's background where that is a texture: the points
// would get lost in it
void MainWindow::applyPlotColors(GraphCommon *plot)
{
  const Designs::Design d = Designs::current();
  const QBrush frame = Designs::frameBrush(d);
  const Designs::GraphColors g = Designs::graphColors(d);
  QBrush background = frame.style() != Qt::NoBrush ? frame : QApplication::palette().base();
  if (frame.style() == Qt::TexturePattern)
    background = g.background;
  plot->setThemeColors(background, g.grid, g.labels, g.data);
}

void MainWindow::applyFrame(QWidget *view, bool instrument)
{
  const Designs::Design design = Designs::current();
  const QBrush frame = instrument && design == Designs::Silver ? Designs::areaBrush(design) : Designs::frameBrush(design);
  const bool own = frame.style() != Qt::NoBrush;
  QPalette pal = view->palette();
  pal.setBrush(QPalette::Window, own ? frame : QApplication::palette().window());
  view->setPalette(pal);
  view->setAutoFillBackground(own);
  Designs::fitTexture(view, frame.style() == Qt::TexturePattern);
  view->update();
}

void MainWindow::storeDisplaySLOT()
{
  m_wid->settingsDialog()->guiPage()->setShowDisplay(m_displayAction->isChecked());
}

void MainWindow::connectBench(bool on)
{
  // all devices of the bench; the button stays pressed while one is
  for (MeterController *ctl : m_session->controllers())
    ctl->connectMeter(on);
  updateOpenDevices();
}

void MainWindow::showDisplaySLOT(bool show)
{
  m_displayAction->setChecked(show);
}

void MainWindow::setupIcons()
{
  // theme icons exist on Linux desktops only; Windows and macOS get the
  // bundled ones
  QIcon iconConnectOn = QIcon::fromTheme("network-connect");
  QIcon iconConnectOff = QIcon::fromTheme("network-disconnect");

  this->action_Connect->setIcon(iconConnectOff);
  connect(this->action_Connect, &QAction::toggled, this, [=, this](bool checked)
  {
    this->action_Connect->setIcon(checked ? iconConnectOn : iconConnectOff);
  });
}

void MainWindow::bringMainWindowToFront()
{
  QWidget *mainWin = nullptr;
  const auto topWidgets = QApplication::topLevelWidgets();

  for (QWidget *w : topWidgets)
  {
    if (w->inherits("MainWindow"))
    {
      mainWin = w;
      break;
    }
  }

  if (!mainWin)
    return;

  mainWin->showNormal();
  mainWin->raise();
  mainWin->activateWindow();
}
