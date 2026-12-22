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

#include <algorithm>
#include <memory>

#include <QActionGroup>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QHostInfo>
#include <QJsonObject>
#include <QtGui>
#include <QtWidgets>
#include <QFrame>
#include <QProgressBar>
#include <QResizeEvent>
#include <QTimer>
#include <QMenu>
#include <cmath>

#include "automation/ui/newscriptdlg.h"
#include "core/relaycard.h"
#include "core/safefile.h"
#include "core/applog.h"
#include "ui/scpiterminal.h"
#include "ui/mainwindow.h"
#include "core/powersupply.h"
#include "ui/frameclock.h"
#include "ui/meterview.h"
#include "ui/poincareview.h"
#include "ui/resultswidget.h"
#include "ui/scripteditor.h"
#include "ui/scriptsmenu.h"
#include "ui/views/graphtimebar.h"
#include "ui/views/resultplot.h"
#include "ui/xyview.h"
#include "ui/graphmodel.h"
#include "ui/graphdisplaygroups.h"
#include "ui/graphview.h"
#include "ui/settings/graphprefs.h"
#include "ui/views/graphautofill.h"
#include "ui/views/graphwidget.h"
#include "ui/histogramview.h"
#include "ui/heatmapview.h"
#include "ui/dialogs/profilesdlg.h"
#include "ui/dialogs/helpdlg.h"
#include "ui/dialogs/devicesettingsdlg.h"
#include "ui/devicesettings.h"
#include "ui/devicesidebar.h"
#include "ui/valuemenu.h"
#include "automation/ui/tilebutton.h"
#include "ui/dialogs/adddevicedlg.h"
#include "device/metersetup.h"
#include "logic/formulanode.h"
#include "logic/generatornode.h"
#include "logic/integralnode.h"
#include "service/profiles.h"
#include "service/noderunner.h"
#include "ui/dialogs/integralnodedlg.h"
#include "ui/dialogs/scriptnodedlg.h"
#include "logic/scriptnode.h"
#include "logic/setpointnode.h"
#include "logic/legacynodes.h"
#include "ui/dialogs/generatornodedlg.h"
#include "ui/dialogs/simgennodedlg.h"
#include "ui/dialogs/simloadnodedlg.h"
#include "ui/dialogs/simrelaynodedlg.h"
#include "ui/dialogs/simpsunodedlg.h"
#include "ui/dialogs/limitdlg.h"
#include "device/transport.h"
#include "device/transports/serial.h"
#include "core/projectfolder.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include "service/scriptlibrary.h"
#include "service/webviewserver.h"
#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "core/sampletypes.h"
#include "core/siprefix.h"
#include "recording/labplotlive.h"
#include "recording/recordingfile.h"
#include "recording/recordingstore.h"
#include "ui/instancewidget.h"
#include "ui/views/lcdwidget.h"
#include "ui/views/poincareplot.h"
#include "ui/views/xyplot.h"
#include "ui/views/histogramplot.h"
#include "ui/views/heatmapplot.h"
#include "ui/views/colormap.h"
#include "ui/settings/settingsdialog.h"
#include "ui/settings/alarmprefs.h"
#include "ui/settings/generalprefs.h"
#include "ui/settings/guiprefs.h"
#include "ui/settings/keyboardprefs.h"
#include "ui/views/analogmeter.h"
#include "ui/views/basketwidget.h"

static const char *kWorkspaceSuffix = "qtdmm-workspace";
// the project's window shown: kept with the window, not in a bench file
static const char *kBasketKey = "Windows/basket";
#include "ui/views/readingswidget.h"
#include "ui/dialogs/capturedlg.h"
#include "ui/dialogs/photodlg.h"
#include "core/photostore.h"
#include "ui/dialogs/logdlg.h"
#include "ui/dialogs/panelvaluesdlg.h"
#include "ui/dialogs/sourcesdlg.h"
#include "core/settings.h"
#include "core/alarm.h"
#include "ui/alarmbar.h"
#include "ui/updatebar.h"
#include "core/flatpakupdate.h"
#include "ui/alarmservice.h"
#include "ui/qrcodeimage.h"
#include "ui/mdiarranger.h"
#include "service/metercontroller.h"
#include "device/devicetype.h"
#include "device/meterconnection.h"
#include "ui/designs.h"
#include "ui/controlbar.h"
#include "ui/frontpanel.h"
#include "ui/shortcuts.h"
#include "service/devicesession.h"
#include "service/scpiserver.h"
#include "recording/resulttable.h"
#include "service/servicehost.h"
#include "service/scriptservice.h"
#include "core/workspacefile.h"
#include "ui/dialogs/exportdlg.h"
#include "ui/labplot.h"
#include "ui/dialogs/workspacedlg.h"
#include "ui/plaintext.h"
#include <QBuffer>
#include <QMdiArea>
#include <QDirIterator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QMdiSubWindow>
#include <QLoggingCategory>
#include <QIconEngine>

namespace
{
/// What the workspace keeps of @p panel's keys folded away; invalid: not chosen.
QVariant foldedKey(const FrontPanel *panel)
{
  const std::optional<bool> folded = panel->foldChosen();
  return folded ? QVariant(*folded) : QVariant();
}

// An icon drawn by its paint(): the pixmap is the same drawing.
class PaintedIconEngine : public QIconEngine
{
public:
  QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
  {
    QPixmap pm(size);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    paint(&painter, QRect(QPoint(0, 0), size), mode, state);
    return pm;
  }
};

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
}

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

void MainWindow::loadIntoGraph(GraphView *view)
{
  if (const QString path = askRecordingPath(); !path.isEmpty())
    loadRecordingInto(view, path);
}

QString MainWindow::askRecordingPath()
{
  return QFileDialog::getOpenFileName(this, tr("Load recording"), m_wid->settings()->getString("QtDMM/LastUsesPath"),
                                      tr("Recordings (*.%1 *.csv *.txt);;All files (*)").arg(RecordingFile::kSuffix));
}

void MainWindow::loadRecordingInto(GraphView *view, const QString &path, const std::function<void(bool)> &done)
{
  m_wid->settings()->setString("QtDMM/LastUsesPath", QDir().absoluteFilePath(path));
  readRecording(view, path, done, {});
}

void MainWindow::readRecording(GraphView *view, const QString &path, const std::function<void(bool)> &done,
                               const std::function<void()> &failed)
{
  if (m_import->running())
  {
    // the one chosen last counts
    m_importNext = [this, graph = QPointer<GraphView>(view), path, done, failed]
    {
      if (graph)
        readRecording(graph, path, done, failed);
    };
    m_import->cancel();
    return;
  }
  m_import->start(path, [this, graph = QPointer<GraphView>(view), path, done, failed, recorded = m_running]
                        (const std::shared_ptr<const RecordingStore::Loaded> &loaded, const QString &error)
  {
    if (const auto next = std::exchange(m_importNext, {}))
    {
      if (done)
        done(false);
      return next();
    }
    // a recording begun meanwhile keeps its graph, as when it ends the look at a file
    const bool late = loaded && m_running && !recorded;
    const bool shown = loaded && graph && !late;
    if (shown)
      graph->showFile(*loaded, path);
    if (done)
      done(shown);
    if (late)
      Q_EMIT m_wid->error(tr("%1 is not shown: a recording was started meanwhile").arg(QFileInfo(path).fileName()));
    else if (!loaded && error.isEmpty())
      Q_EMIT m_wid->error(tr("Loading cancelled"));
    else if (!loaded)
    {
      // after the job has ended, so that "Load 0 %" is gone behind the box
      QTimer::singleShot(0, this, [this, failed, error]
      {
        if (failed)
          failed();
        else
          QMessageBox::warning(this, tr("Load recording"), plainText(error));
      });
    }
  });
  // a load or export cancelled before is over now
  if (const QString shown = m_error->fullText();
      shown == tr("Loading cancelled") || shown == InstanceWidget::tr("Export cancelled"))
    m_error->clear();
}

void MainWindow::importRecording()
{
  if (const QString path = askRecordingPath(); !path.isEmpty())
    importRecording(path);
}

GraphView *MainWindow::importGraph() const
{
  // the graph used last, else the first one
  return pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin);
}

void MainWindow::showImported(GraphView *view)
{
  for (QMdiSubWindow *win : graphWindows())
    if (graphViewOf(win) == view)
      showGraphWindow(win);
  // it is the one used now, so Record and Live follow its file
  setPictureGraph(view);
}

void MainWindow::importRecording(const QString &path, const std::function<void(bool)> &done)
{
  GraphView *view = importGraph();
  loadRecordingInto(view, path, [this, done, graph = QPointer<GraphView>(view)](bool shown)
  {
    if (shown && graph)
      showImported(graph);
    if (done)
      done(shown);
  });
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

namespace
{
/// A progress bar that says "Load 33 %" where there is room and else "33 %".
class FileBar : public QProgressBar
{
public:
  FileBar(const QString &format, QWidget *parent) : QProgressBar(parent), m_format(format)
  {
    fit();
    // narrow, two of them say only "33 %": which one, in the tooltip
    connect(this, &QProgressBar::valueChanged, this, [this](int value)
            { setToolTip(QString(m_format).replace(QStringLiteral("%p"), QString::number(value))); });
  }

protected:
  void resizeEvent(QResizeEvent *event) override
  {
    QProgressBar::resizeEvent(event);
    fit();
  }

private:
  void fit()
  {
    QString widest = m_format;
    widest.replace(QStringLiteral("%p"), QStringLiteral("100"));
    setFormat(fontMetrics().horizontalAdvance(widest) + 12 <= width() ? m_format : QStringLiteral("%p %"));
  }

  QString m_format;
};
}   // namespace

void MainWindow::addFileProgress(FileJob *job, const QString &text, const QString &cancelTip)
{
  auto *box = new QWidget(statusBar());
  box->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);   // else it takes the room of the fields a message hides
  auto *row = new QHBoxLayout(box);
  row->setContentsMargins(0, 0, 0, 0);
  auto *bar = new FileBar(text, box);
  bar->setRange(0, 100);
  bar->setMinimumWidth(60);   // two of them and the emergency off in a narrow window
  bar->setMaximumWidth(140);
  auto *cancel = new QToolButton(box);
  cancel->setAutoRaise(true);
  cancel->setIcon(QIcon::fromTheme(QStringLiteral("process-stop")));
  cancel->setToolTip(cancelTip);
  row->addWidget(bar);
  row->addWidget(cancel);
  box->hide();
  statusBar()->addPermanentWidget(box);
  connect(cancel, &QToolButton::clicked, job, &FileJob::cancel);
  connect(job, &FileJob::progressed, bar, &QProgressBar::setValue);
  // a small file is done before anybody could read it
  auto *soon = new QTimer(box);
  soon->setSingleShot(true);
  soon->setInterval(500);
  connect(soon, &QTimer::timeout, box, &QWidget::show);
  connect(job, &FileJob::runningChanged, box, [box, bar, soon](bool running)
  {
    bar->setValue(0);
    box->hide();
    if (running)
      soon->start();
    else
      soon->stop();
  });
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

QString MainWindow::projectTip() const
{
  return tr("Show or hide the project's window; without a project: a new one. The arrow: new, open, the last ones");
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

QList<FormulaNodeDlg::Choice> MainWindow::formulaChoices(const QString &id) const
{
  QList<FormulaNodeDlg::Choice> out;
  for (const MyDevice &device : m_wid->devices()->list())
  {
    if (device.id == id)
      continue;
    FormulaNodeDlg::Choice c;
    c.source = "device:" + device.id;
    c.name = device.name;
    const MeterController *ctl = m_session->controller(c.source);
    c.connected = ctl != nullptr;
    // not connected: its values by number, units unknown; a calculated
    // one: its outputs as set. DMM/number-of-values is the frames per
    // reading, not the values: the model's count (MeterSetup)
    std::unique_ptr<LogicNode> node = nodeOf(device.keys);
    // a node by its kind, as on the tiles of Add device
    if (node)
      c.icon = node->type() == QLatin1String(IntegralNode::kType) ? QStringLiteral("qtdmm-integration")
               : node->type() == QLatin1String(ScriptNode::kType)  ? QStringLiteral("text-x-python")
               : node->type() == QLatin1String(SetpointNode::kType) ? QStringLiteral("qtdmm-setpoint")
               : node->type() == QLatin1String(SimLoadNode::kType)   ? QStringLiteral("qtdmm-load")
               : node->type() == QLatin1String(SimRelayNode::kType)  ? QStringLiteral("qtdmm-relay")
               : node->type() == QLatin1String(GeneratorNode::kType) || node->type() == QLatin1String(SimPsuNode::kType)
                   || node->type() == QLatin1String(SimGenNode::kType)
                 ? QStringLiteral("qtdmm-simulated")
                 : QStringLiteral("qtdmm-calculated");
    const QList<LogicNode::Output> outputs = node ? node->outputs() : QList<LogicNode::Output>();
    const int count = ctl ? ctl->valueCount() : node ? int(outputs.size())
                                                     : qBound(1, MeterSetup::fromKeys(device.keys).valueCount, kMaxValues);
    for (int i = 0; i < count && i < kMaxValues; ++i)
    {
      QString value = ctl ? ctl->valueName(i) : QString();
      if (value.isEmpty() && node)
        value = outputs[i].name;
      c.values << (value.isEmpty() ? tr("value %1").arg(i + 1) : value);
      c.units << (ctl ? ctl->lastReading(i).baseUnit : node ? SiPrefix::split(outputs[i].unit).baseUnit : QString());
    }
    // the same name more than once (four "Voltage DC (V)"): told apart by number
    const QStringList names = c.values;
    for (int i = 0; i < c.values.size(); ++i)
      if (names.count(names[i]) > 1)
        c.values[i] = QStringLiteral("%1 · %2").arg(tr("value %1").arg(i + 1), names[i]);
    out << c;
  }
  return out;
}

QList<SetpointNodeEditor::Target> MainWindow::setpointTargets() const
{
  QList<SetpointNodeEditor::Target> out;
  for (const MyDevice &device : m_wid->devices()->list())
  {
    SetpointNodeEditor::Target t;
    t.source = "device:" + device.id;
    t.name = device.name;
    const MeterController *ctl = m_session->controller(t.source);
    const NodeRunner *runner = ctl ? NodeRunner::of(ctl) : nullptr;
    PowerSupply *supply = ctl ? ctl->powerSupply() : nullptr;
    FunctionGenerator *generator = ctl ? ctl->functionGenerator() : nullptr;
    ElectronicLoad *load = ctl ? ctl->electronicLoad() : nullptr;
    if (runner && !supply && !generator)
    {
      supply = runner->node()->powerSupply();
      generator = runner->node()->functionGenerator();
      load = runner->node()->electronicLoad();
    }
    std::unique_ptr<LogicNode> node = nodeOf(device.keys);
    if (node)
    {
      // a simulated supply, generator or load: also when it is not open
      const bool psu = node->type() == QLatin1String(SimPsuNode::kType);
      const bool gen = node->type() == QLatin1String(SimGenNode::kType);
      t.load = node->type() == QLatin1String(SimLoadNode::kType);
      if (!psu && !gen && !t.load)
        continue;
      if (const auto *sim = dynamic_cast<const SimLoadNode *>(node.get()))
        t.quantity = SetpointNode::loadQuantities().value(int(sim->mode()));
      t.simulated = true;
      t.generator = gen;
    }
    else if (supply || generator || load)
    {
      t.generator = generator && !supply;
      t.load = load && !supply && !generator;
    }
    else
    {
      // not open: by the kind of its model
      const DeviceType::Type type = DeviceType::of(MeterSetup::fromKeys(device.keys).info);
      if (type != DeviceType::PowerSupply && type != DeviceType::FunctionGenerator && type != DeviceType::ElectronicLoad)
        continue;
      t.generator = type == DeviceType::FunctionGenerator;
      t.load = type == DeviceType::ElectronicLoad;
    }
    if (supply)
      for (int ch = 0; ch < supply->channelCount(); ++ch)
        t.channels << supply->channel(ch).name;
    else if (generator)
      for (int ch = 0; ch < generator->channelCount(); ++ch)
        t.channels << generator->channel(ch).name;
    else if (load)
    {
      for (int ch = 0; ch < load->channelCount(); ++ch)
        t.channels << load->channel(ch).name;
      t.quantity = SetpointNode::loadQuantities().value(int(load->state(0).mode()));
    }
    out << t;
  }
  return out;
}

std::unique_ptr<LogicNode> MainWindow::nodeOf(const QVariantMap &keys, QString *why) const
{
  if (keys.contains("Node/json"))
    return LogicNode::fromJsonText(keys.value("Node/json").toString());
  if (LegacyNodes::isLegacy(keys))
    return LegacyNodes::fromKeys(keys, [this](const QString &v) { return m_session->sourceOfVariable(v); }, why);
  return nullptr;
}

NodeEditor *MainWindow::makeNodeEditor(const QString &type, const QString &id, const LogicNode *stored,
                                       const QString &name, const ValueRef &input)
{
  if (type == QLatin1String(IntegralNode::kType))
  {
    auto *editor = new IntegralNodeEditor;
    editor->setSources(formulaChoices(id));
    // one open: where it is now, and setting it to 0
    if (!id.isEmpty())
      if (MeterController *ctl = m_session->controller("device:" + id); NodeRunner::of(ctl))
        editor->setState([this, id]() -> std::optional<Reading>
                         {
                           const MeterController *c = m_session->controller("device:" + id);
                           return c && c->lastReading().msecs > 0 ? std::optional(c->lastReading()) : std::nullopt;
                         },
                         [this, id]
                         {
                           if (NodeRunner *runner = NodeRunner::of(m_session->controller("device:" + id)))
                             runner->reset();
                         });
    const auto *integral = dynamic_cast<const IntegralNode *>(stored);
    IntegralNode fresh;
    if (!input.source.isEmpty())
      fresh.setInputs({ input });
    editor->load(name, integral ? *integral : fresh);
    if (!id.isEmpty())
      editor->setLoopCheck(loopCheck(id));
    return editor;
  }

  if (type == QLatin1String(SetpointNode::kType))
  {
    auto *editor = new SetpointNodeEditor;
    editor->setSources(formulaChoices(id));
    const auto *setpoint = dynamic_cast<const SetpointNode *>(stored);
    SetpointNode fresh;
    if (!input.source.isEmpty())
      fresh.setInputs({ input });
    editor->load(name, setpoint ? *setpoint : fresh);
    editor->setTargets(setpointTargets());
    if (!id.isEmpty())
      editor->setLoopCheck(loopCheck(id));
    return editor;
  }

  if (type == QLatin1String(ScriptNode::kType))
  {
    auto *editor = new ScriptNodeEditor;
    editor->setChoices(formulaChoices(id));
    editor->setHost(scriptNodeHost());
    const auto *script = dynamic_cast<const ScriptNode *>(stored);
    if (script)
      editor->load(name, *script);
    else
      editor->load(name, ScriptNode());
    if (!id.isEmpty())
      editor->setLoopCheck(loopCheck(id));
    return editor;
  }

  if (type == QLatin1String(GeneratorNode::kType))
  {
    auto *editor = new GeneratorNodeEditor;
    const auto *generator = dynamic_cast<const GeneratorNode *>(stored);
    editor->load(name, generator ? *generator : GeneratorNode());
    return editor;
  }

  if (type == QLatin1String(SimRelayNode::kType))
  {
    auto *editor = new SimRelayNodeEditor;
    if (const auto *card = dynamic_cast<const SimRelayNode *>(stored))
      editor->load(name, *card);
    else
      editor->load(name, SimRelayNode());
    return editor;
  }

  if (type == QLatin1String(SimLoadNode::kType))
  {
    auto *editor = new SimLoadNodeEditor;
    // no copy: the node keeps its load
    if (const auto *load = dynamic_cast<const SimLoadNode *>(stored))
      editor->load(name, *load);
    else
      editor->load(name, SimLoadNode());
    return editor;
  }

  if (type == QLatin1String(SimPsuNode::kType))
  {
    auto *editor = new SimPsuNodeEditor;
    const auto *supply = dynamic_cast<const SimPsuNode *>(stored);
    // no copy: the node keeps its supply
    if (supply)
      editor->load(name, *supply);
    else
      editor->load(name, SimPsuNode());
    return editor;
  }

  if (type == QLatin1String(SimGenNode::kType))
  {
    auto *editor = new SimGenNodeEditor;
    // no copy: the node keeps its generator
    const auto *generator = dynamic_cast<const SimGenNode *>(stored);
    if (generator)
      editor->load(name, *generator);
    else
      editor->load(name, SimGenNode());
    return editor;
  }

  auto *editor = new FormulaNodeEditor;
  editor->setChoices(formulaChoices(id));
  editor->setCurrent([this](const ValueRef &ref) -> std::optional<Reading>
  {
    const MeterController *ctl = m_session->controller(ref.source);
    if (!ctl)
      return std::nullopt;
    const Reading r = ctl->lastReading(ref.id);
    return r.msecs > 0 ? std::optional(r) : std::nullopt;
  });
  const auto *formula = dynamic_cast<const FormulaNode *>(stored);
  editor->load(name, formula ? *formula : FormulaNode());
  // the inputs of the calculated values of My devices, for loops
  if (!id.isEmpty())
    editor->setLoopCheck(loopCheck(id));
  return editor;
}

ScriptNodeEditor::Host MainWindow::scriptNodeHost()
{
  ScriptService *service = m_session->host()->scripts();
  Settings *settings = m_wid->settings();
  ScriptNodeEditor::Host host;
  // the project's scripts and one's own; of blocks only logic nodes
  host.scripts = [settings]
  {
    // a logic node block in them (R29-03)
    const auto isNode = [](const QString &blocks)
    {
      QFile f(blocks);
      return f.open(QIODevice::ReadOnly) && f.readAll().contains("\"qtdmm_node\"");
    };
    // an x.py changed by hand runs as it is: listed as itself, not as blocks
    const auto ofBlocks = [&isNode](const ScriptLibrary::Entry &e)
    {
      return isNode(e.blocks) && (!QFileInfo::exists(e.path) || ScriptLibrary::isGeneratedFromBlocks(e.path));
    };
    QList<ScriptNodeEditor::Script> out;
    for (const ScriptLibrary::Entry &e : ScriptLibrary::list(ProjectFolder::current(), settings->configDir()))
      if (e.origin != ScriptLibrary::Example && (e.blocks.isEmpty() || ofBlocks(e)))
      {
        // blocks: their x.py, written before the node starts
        QStringList shown { e.name };
        if (!e.blocks.isEmpty())
          shown << tr("blocks");
        if (e.origin == ScriptLibrary::Project)
          shown << tr("project");
        out << ScriptNodeEditor::Script { shown.join(QStringLiteral(" \u00b7 ")), e.path };
      }
    return out;
  };
  host.create = [this, settings](QWidget *parent, const QString &nodeName) -> QString
  {
    // blocks or Python, the tiles of a new script
    NewScriptDlg how(parent);
    if (how.exec() != QDialog::Accepted)
      return QString();
    const bool blocks = how.choice() == NewScriptDlg::Blocks;
    // Python: a template and a name; the name follows the template until typed in
    QDialog dlg(parent);
    dlg.setWindowTitle(tr("New logic node script"));
    auto *kind = new QComboBox(&dlg);
    for (const ScriptNode::Template &t : ScriptNode::templates())
      kind->addItem(t.title, QStringList { t.file, t.name });
    kind->setVisible(!blocks);
    const QString dir = m_scriptsMenu ? m_scriptsMenu->targetDir() : ScriptLibrary::ownDir(settings->configDir());
    // the name: the node's, else the template's; one not taken yet (R2-4)
    const auto fileBase = [dir](const QString &n) { return QDir(dir).filePath(QString(n).replace(QRegularExpression("[^\\w.-]+"), "_")); };
    const auto taken = [fileBase](const QString &n)
    {
      return QFileInfo::exists(fileBase(n) + ".py") || QFileInfo::exists(fileBase(n) + ".blocks.json");
    };
    const auto free = [taken](const QString &n)
    {
      QString out = n;
      for (int i = 2; taken(out) && i < 1000; ++i)
        out = QString("%1_%2").arg(n).arg(i);
      return out;
    };
    auto *nameEdit = new QLineEdit(&dlg);
    const QString fromNode = nodeName.trimmed();
    nameEdit->setText(free(!fromNode.isEmpty() ? fromNode : blocks ? tr("logic_node") : kind->currentData().toStringList().value(1)));
    QObject::connect(kind, &QComboBox::currentIndexChanged, nameEdit, [kind, nameEdit, fromNode, free]
    {
      if (!nameEdit->isModified() && fromNode.isEmpty())
        nameEdit->setText(free(kind->currentData().toStringList().value(1)));
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto *form = new QFormLayout(&dlg);
    if (!blocks)
      form->addRow(tr("&Template:"), kind);
    form->addRow(tr("&Name of the script:"), nameEdit);
    form->addRow(buttons);
    const QString name = dlg.exec() == QDialog::Accepted ? nameEdit->text().trimmed() : QString();
    if (name.isEmpty())
      return QString();
    QDir().mkpath(dir);
    const QString base = fileBase(name);
    // blocks: x.blocks.json with the start block; the node runs its x.py, written before it starts
    const QString path = base + ".py";
    const QString file = blocks ? base + ".blocks.json" : path;
    if (QFileInfo::exists(path) || QFileInfo::exists(base + ".blocks.json"))
    {
      QMessageBox::warning(parent, tr("New logic node script"), plainText(tr("%1 exists already.").arg(QDir::toNativeSeparators(file))));
      return QString();
    }
    const QByteArray text = blocks ? ScriptNode::blocksTemplate().toUtf8()
                                   : ScriptNode::templateScript(kind->currentData().toStringList().value(0)).toUtf8();
    if (!SafeFile::write(file, text))
    {
      QMessageBox::warning(parent, tr("New logic node script"), plainText(tr("Could not save %1.").arg(QDir::toNativeSeparators(file))));
      return QString();
    }
    ScriptLibrary(settings).trust(file);   // written here: no question about where it comes from
    if (blocks)
      ScriptLibrary(settings).trust(path);
    return path;
  };
  host.edit = [this](const QString &path) -> bool
  {
    // a script of blocks: the blocks, not the Python written from them
    // (also when x.py is not written yet)
    const QString blocks = path.endsWith(".py") ? path.chopped(3) + QStringLiteral(".blocks.json") : QString();
    const bool ofBlocks = !blocks.isEmpty() && QFileInfo::exists(blocks)
                          && (!QFileInfo::exists(path) || ScriptLibrary::isGeneratedFromBlocks(path));
    const QString target = ofBlocks ? blocks : path;
    // a modal dialog (the node's settings) takes all input: the editor
    // opens once it is closed
    // opens once it is closed, only the script asked for last (R2-2)
    if (auto *modal = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
    {
      const bool hooked = modal->property("qtdmm_scriptToEdit").isValid();
      modal->setProperty("qtdmm_scriptToEdit", target);
      if (!hooked)
      {
        QPointer<ScriptsMenu> menu = m_scriptsMenu;
        QPointer<QDialog> dlg = modal;
        connect(modal, &QDialog::finished, this, [menu, dlg]
        {
          if (menu && dlg)
            menu->edit(dlg->property("qtdmm_scriptToEdit").toString());
        }, Qt::SingleShotConnection);
      }
      return false;
    }
    if (m_scriptsMenu)
      m_scriptsMenu->edit(target);
    return true;
  };
  host.isTrusted = [service, settings](const QString &path) { return ScriptLibrary(settings).isTrusted(service->entryOf(path)); };
  host.trust = [settings](const QString &path) { ScriptLibrary(settings).trust(path); };
  host.wasTrusted = [settings](const QString &path) { return ScriptLibrary(settings).wasTrusted(path); };
  host.mayUseOutputs = [settings](const QString &path) { return ScriptLibrary(settings).mayUseOutputs(path); };
  host.setMayUseOutputs = [settings](const QString &path, bool on) { ScriptLibrary(settings).setMayUseOutputs(path, on); };
  return host;
}

std::function<bool(const QList<ValueRef> &)> MainWindow::loopCheck(const QString &id) const
{
  // the inputs of the calculated values of My devices
  const QString source = "device:" + id;
  return [this, source](const QList<ValueRef> &inputs)
  {
    return LogicNode::makesLoop(source, inputs, [this](const QString &s) -> QList<ValueRef>
    {
      const std::optional<MyDevice> d = m_wid->devices()->find(s.mid(int(qstrlen("device:"))));
      const std::unique_ptr<LogicNode> n = d ? nodeOf(d->keys) : nullptr;
      return n ? n->inputs() : QList<ValueRef>();
    });
  };
}

std::optional<QVariantMap> MainWindow::editNode(const QString &id, const QVariantMap &keys, QString *name)
{
  QString why;
  std::unique_ptr<LogicNode> stored = nodeOf(keys, &why);
  // a calculated value of before naming a device no longer there: set up anew
  if (!stored && LegacyNodes::isLegacy(keys))
    QMessageBox::warning(this, *name, plainText(tr("%1\nSet up its formula anew.").arg(why)));
  const QString type = stored ? stored->type() : QString::fromLatin1(FormulaNode::kType);
  const QString title = type == QLatin1String(IntegralNode::kType)    ? tr("Integral")
                        : type == QLatin1String(ScriptNode::kType)    ? tr("Logic node")
                        : type == QLatin1String(SetpointNode::kType)  ? tr("Setpoint")
                        : type == QLatin1String(GeneratorNode::kType) ? tr("Simulated values")
                        : type == QLatin1String(SimPsuNode::kType)    ? tr("Power supply")
                        : type == QLatin1String(SimGenNode::kType)    ? tr("Function generator")
                        : type == QLatin1String(SimLoadNode::kType)   ? tr("Electronic load")
                        : type == QLatin1String(SimRelayNode::kType)  ? tr("Relay card")
                                                                       : tr("Calculated value");
  NodeDlg dlg(makeNodeEditor(type, id, stored.get(), *name), title, this);
  dlg.resize(type == QLatin1String(GeneratorNode::kType) ? QSize(760, 360)
             : type == QLatin1String(SimPsuNode::kType) ? QSize(720, 560)
             : type == QLatin1String(SimGenNode::kType) ? QSize(820, 640)
             : type == QLatin1String(SimLoadNode::kType) ? QSize(560, 360)
             : type == QLatin1String(SimRelayNode::kType) ? QSize(640, 560)
             : type == QLatin1String(ScriptNode::kType) ? QSize(680, 680)
             : type == QLatin1String(SetpointNode::kType) ? QSize(640, 560)
                                                         : QSize(640, 480));
  if (dlg.exec() != QDialog::Accepted)
    return std::nullopt;
  *name = dlg.editor()->name();
  return QVariantMap { { "DMM/model", dlg.editor()->model() }, { "Node/json", dlg.editor()->logicNode()->toJsonText() } };
}

void MainWindow::addNode(const QString &type, const ValueRef &input)
{
  addDevice(type == QLatin1String(GeneratorNode::kType) ? AddDeviceDlg::Simulated
            : type == QLatin1String(SimPsuNode::kType)  ? AddDeviceDlg::SimulatedPsu
            : type == QLatin1String(SimGenNode::kType)  ? AddDeviceDlg::SimulatedGen
            : type == QLatin1String(SimLoadNode::kType) ? AddDeviceDlg::SimulatedLoad
            : type == QLatin1String(SimRelayNode::kType) ? AddDeviceDlg::SimulatedRelay
            : type == QLatin1String(IntegralNode::kType) ? AddDeviceDlg::Integral
            : type == QLatin1String(ScriptNode::kType)  ? AddDeviceDlg::Scripted
            : type == QLatin1String(SetpointNode::kType) ? AddDeviceDlg::Setpoint
                                                          : AddDeviceDlg::Calculated,
            input);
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

/// "histogram_2026-12-10_143205": a name for a file written without asking
static QString stampedName(const QString &name)
{
  return name + QDateTime::currentDateTime().toString("_yyyy-MM-dd_HHmmss");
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

void MainWindow::savePlotAs(GraphCommon *plot, const QString &name)
{
  const QPointer<GraphCommon> open(plot);   // it may go while the dialog is open
  const QString jpg = tr("JPEG image (*.jpg *.jpeg)"), svg = tr("Scalable vector graphics (*.svg)");
  QStringList filters{ tr("PNG image (*.png)"), jpg };
  if (plot->exportsSvg())
    filters << svg;
  QString filter = filters.first();
  const ProjectFolder::Proposal where(name + ".png", ProjectFolder::Images);
  QString path = QFileDialog::getSaveFileName(this, tr("Save image"), where.path(), filters.join(";;"), &filter);
  if (path.isEmpty() || !open)
    return;
  // a name typed without a suffix follows the chosen filter
  if (QFileInfo(path).suffix().isEmpty())
    path += filter == jpg ? ".jpg" : filter == svg ? ".svg" : ".png";
  if (!open->exportImageFile(path))
    QMessageBox::warning(this, tr("Save image"), tr("Could not save the image."));
}

void MainWindow::savePictureToProject(GraphCommon *plot, const QString &name)
{
  const QString png = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Images),
                                             stampedName(name) + ".png");
  if (!plot->exportImageFile(png))
    Q_EMIT m_wid->error(tr("Project: cannot write %1").arg(QDir::toNativeSeparators(png)));
  else
    Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(png).fileName()));
}

void MainWindow::resultsToProject()
{
  const QString csv = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Analysis),
                                             stampedName(m_results->fileBase()) + ".csv");
  QString error;
  if (!m_results->writeTable(csv, &error))
  {
    Q_EMIT m_wid->error(tr("Project: cannot write %1: %2").arg(QDir::toNativeSeparators(csv), error));
    return;
  }
  const QString png = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Images),
                                             QFileInfo(csv).completeBaseName() + ".png");
  if (!m_results->plot()->exportImageFile(png))
    Q_EMIT m_wid->error(tr("Project: cannot write %1").arg(QDir::toNativeSeparators(png)));
  else
    Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(csv).completeBaseName()));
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

// A workspace file (WorkspaceFile): the window's keys, the devices connected,
// a name, a description and a picture.
QString MainWindow::basketName(ProjectFolder::Kind kind, const QString &suffix) const
{
  // "recordings/2026-11-08 0714 Sim A.csv": sorts by time, the folder says what it is
  const QString device = m_session->lead() ? m_session->lead()->deviceName() : QString();
  QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HHmm") + (device.isEmpty() ? "" : " " + device);
  name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  return BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), kind), name + "." + suffix);
}

void MainWindow::graphToBasket()
{
  // the graph used last, else the first one
  graphToBasketOf(pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin));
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

void MainWindow::writeGraphRecording(GraphView *view, const QString &path, bool everyReading,
                                     const RecordingFile::Columns &columns, const std::function<void(bool)> &done)
{
  if (view->showsFile())
    m_wid->exportJob(fileJob(view, path, everyReading, columns), done);   // that recording, all its values
  else
    m_wid->writeRecordingTo(path, everyReading, view->model()->values(), columns, done);
}

std::optional<RecordingExport::Job> MainWindow::fileJob(const GraphView *view, const QString &path, bool everyReading,
                                                        const RecordingFile::Columns &columns)
{
  RecordingStore *store = view ? view->graph()->store() : nullptr;
  if (!store || store->count() == 0)
    return std::nullopt;
  QList<int> extras;
  for (int i = 0; i < store->extraCount(); ++i)
    extras << i;
  RecordingExport::Job job;
  job.snapshot = store->snapshot(everyReading, extras);
  job.path = path;
  job.columns = columns;
  job.add(store);
  return job;
}

void MainWindow::graphToBasketOf(GraphView *view)
{
  if (m_wid->exportBusy())
    return;
  const QString csv = basketName(ProjectFolder::Recordings, "csv");
  const QString png = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Images),
                                             QFileInfo(csv).completeBaseName() + ".png");
  // the picture now, of the same readings; gone again without the recording
  const bool pictured = view->graph()->exportImageFile(png);
  writeGraphRecording(view, csv, true, {}, [this, csv, png, pictured](bool ok)
  {
    if (!ok)
    {
      if (pictured)
        QFile::remove(png);
    }
    else if (!pictured)
      Q_EMIT m_wid->error(tr("Project: cannot write %1").arg(QDir::toNativeSeparators(png)));
    else
      Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(csv).completeBaseName()));
  });
}

// The dialog of a graph's picture, with its last place
void MainWindow::exportGraphImage(GraphView *view)
{
  auto word = [](const char *text) { return QCoreApplication::translate("GraphWidget", text); };
  Settings *cfg = m_wid->settings();
  const QFileInfo last(cfg->getString("QtDMM/LastImagePath"));
  const QStringList suffixes = { "svg", "pdf", "png", "jpg" };
  const QString suffix = suffixes.contains(last.suffix().toLower()) ? last.suffix().toLower() : "svg";
  const QString name = last.baseName().isEmpty() ? QString("graph") : last.absolutePath() + "/" + last.baseName();
  const QString svgFilter = word("Scalable vector graphics (*.svg)"), pdfFilter = word("PDF (*.pdf)"),
                pngFilter = word("PNG image (*.png)"), jpgFilter = word("JPEG image (*.jpg)");
  QString filter = suffix == "pdf" ? pdfFilter : suffix == "png" ? pngFilter : suffix == "jpg" ? jpgFilter : svgFilter;
  const ProjectFolder::Proposal where(name + "." + suffix, ProjectFolder::Images);
  QString path = QFileDialog::getSaveFileName(this, word("Export image"), where.path(),
                                              svgFilter + ";;" + pdfFilter + ";;" + pngFilter + ";;" + jpgFilter, &filter);
  if (path.isEmpty())
    return;
  // a name typed without a suffix follows the chosen filter
  if (!suffixes.contains(QFileInfo(path).suffix().toLower()))
    path += "." + QString(filter == pdfFilter ? "pdf" : filter == pngFilter ? "png" : filter == jpgFilter ? "jpg" : "svg");
  cfg->setString("QtDMM/LastImagePath", QDir().absoluteFilePath(path));
  if (!view->graph()->exportImageFile(path))
    Q_EMIT m_wid->error(word("Could not write %1").arg(QDir::toNativeSeparators(path)));
}

void MainWindow::exportDialog(int view)
{
  exportDialogFor(view, pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin));
}

void MainWindow::exportDialogFor(int view, GraphView *graphView)
{
  // before the dialog is filled in for nothing
  if (view == ExportDlg::Recording && m_wid->exportBusy())
    return;
  ExportDlg dlg(static_cast<ExportDlg::What>(view), m_basket->folder(), m_wid->settings(), this);
  // the recording that is written (as writeGraphRecording(), writeRecordingTo()):
  // a file shown, else the leading meter's; its note to edit
  const GraphView *fileView = graphView && graphView->showsFile() ? graphView
                              : pictureGraph() && pictureGraph()->showsFile() ? pictureGraph() : nullptr;
  const QPointer<MeterController> lead = m_session->lead();
  RecordingStore *store = fileView ? fileView->graph()->store() : lead ? lead->recorder() : nullptr;
  if (store)
    dlg.setNote(store->note());
  if (dlg.exec() != QDialog::Accepted)
    return;
  if (store && dlg.what() == ExportDlg::Recording && dlg.note() != store->note())
    store->setNote(dlg.note());
  QString path = dlg.file();
  if (dlg.toBasket())
    path = basketName(dlg.what() == ExportDlg::Picture ? ProjectFolder::Images
                      : dlg.format() == QLatin1String(RecordingFile::kLabPlotProjectSuffix) ? ProjectFolder::Analysis
                                                        : ProjectFolder::Recordings, dlg.format());
  auto exported = [this, path, open = dlg.openInLabPlot()]
  {
    QString error;
    if (open && !LabPlot::open(path, m_wid->settings()->getString("Programs/labplot"), &error))
      Q_EMIT m_wid->error(error);
    else
      Q_EMIT m_wid->fileMessage(tr("Exported to %1").arg(QFileInfo(path).fileName()), path);
  };
  bool ok = false;
  QString error;
  switch (dlg.what())
  {
    case ExportDlg::Recording:
    {
      // in the background; says itself why not
      auto done = [exported](bool written)
      {
        if (written)
          exported();
      };
      if (graphView && (dlg.graphValuesOnly() || graphView->showsFile()))
        writeGraphRecording(graphView, path, dlg.everyReading(), dlg.columns(), done);
      else
        m_wid->writeRecordingTo(path, dlg.everyReading(), {}, dlg.columns(), done);
      return;
    }
    case ExportDlg::Table:
      ok = m_readings->log()->writeAny(path, &error);
      break;
    case ExportDlg::Picture:
      ok = graphView && graphView->graph()->exportImageFile(path);
      break;
  }
  if (ok)
    exported();
  else
    Q_EMIT m_wid->error(tr("Export failed: %1").arg(error.isEmpty() ? QDir::toNativeSeparators(path) : error));
}

void MainWindow::labPlotLive()
{
  const QString program = m_wid->settings()->getString("Programs/labplot");
  QString error;
  if (m_live && m_live->isRunning())   // again: the same project
  {
    if (!LabPlot::open(m_live->projectPath(), program, &error))
      Q_EMIT m_wid->error(error);
    return;
  }
  QPointer<MeterController> lead = m_session->lead();
  if (!lead || lead->recorder()->state() != RecordingStore::Record)
  {
    Q_EMIT m_wid->error(tr("Live in LabPlot: start a recording first"));
    return;
  }
  QString dir = ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Analysis);
  const bool inProject = !dir.isEmpty();
  if (!inProject)
  {
    dir = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath("QtDMM");
    QDir().mkpath(dir);
  }
  // "analysis/2026-11-09 1030 Sim A.csv" and ".lml" beside it, both new;
  // outside a project "... Sim A live.csv"
  QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HHmm") + " " + lead->deviceName();
  if (!inProject)
    name += " " + tr("live");
  name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  QString base = name;
  auto taken = [&dir](const QString &b)
  {
    return QFileInfo::exists(QDir(dir).filePath(b + ".csv")) || QFileInfo::exists(QDir(dir).filePath(b + ".lml"));
  };
  for (int n = 2; taken(base); ++n)
    base = QString("%1 (%2)").arg(name).arg(n);
  if (m_live)
    m_live->deleteLater();
  m_live = new LabPlotLive([lead] { return lead ? lead->recording() : Recording(); },
                           [lead] { return lead && lead->recorder()->state() == RecordingStore::Record; }, this);
  connect(m_live, &LabPlotLive::stopped, this, [this, csv = QDir(dir).filePath(base + ".csv")]
  {
    if (m_live->writeFailed())
      Q_EMIT m_wid->error(tr("Live in LabPlot: cannot write %1, stopped").arg(QDir::toNativeSeparators(csv)));
    else
      Q_EMIT m_wid->error(tr("Live in LabPlot: the recording ended, the file has all of it"));
    updateRecorderActions();
  });
  const QString csv = QDir(dir).filePath(base + ".csv"), project = QDir(dir).filePath(base + ".lml");
  if (!m_live->start(csv, project, &error))
  {
    Q_EMIT m_wid->error(tr("Live in LabPlot: %1").arg(error));
    return;
  }
  if (!LabPlot::open(project, program, &error))
    Q_EMIT m_wid->error(error);
  else
    Q_EMIT m_wid->error(tr("Live in LabPlot: %1").arg(QDir::toNativeSeparators(csv)));
}

void MainWindow::tableToBasket()
{
  const QString csv = basketName(ProjectFolder::Recordings, "csv");
  QString error;
  if (!m_readings->log()->write(csv, &error))
    Q_EMIT m_wid->error(tr("Project: cannot write %1: %2").arg(QDir::toNativeSeparators(csv), error));
  else
    Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(csv).fileName()));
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
  const QStringList notOff = outputsOffBeforeClose(m_session->controllers());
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
  const QStringList notOff = outputsOffBeforeClose(closing);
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

QMenu *MainWindow::createPopupMenu()
{
  // the toolbars are always there: no menu to hide them
  return nullptr;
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
