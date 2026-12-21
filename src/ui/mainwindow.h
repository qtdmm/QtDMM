//======================================================================
// File:		mainwin.h
// Author:	Matthias Toussaint
// Created:	Sun Sep  2 12:14:07 CEST 2001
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

#pragma once

#include "recording/recordingexport.h"
#include "recording/recordingimport.h"
#include "ui/dialogs/formulanodedlg.h"
#include "ui/dialogs/scriptnodedlg.h"
#include "ui/dialogs/setpointnodedlg.h"
#include <QPointer>
#include <functional>
#include <optional>

#include <QtGui>
#include <QtWidgets>
#include <QMenu>
#include <QCommandLineParser>

#include "ui_uimainwindow.h"
#include "core/limittest.h"
#include "core/projectfolder.h"
#include "core/recentfiles.h"
#include "core/valueref.h"
#include "recording/recordingfile.h"
#include "ui/devicesidebar.h"
#include "ui/elidedlabel.h"
#include "ui/views/basketwidget.h"
#include "ui/valuemenu.h"

class NodeEditor;
class LabPlotLive;
class InstanceWidget;
class DeviceSession;
class WorkspaceFile;
struct MyDevice;
class MeterController;
class RecordingStore;
class LcdWidget;
class HelpDlg;
class CaptureDlg;
class LogDlg;
class ScpiTerminal;
class AnalogMeter;
class MeterView;
class PoincareView;
class ReadingsWidget;
class ResultsWidget;
class ScriptsMenu;
class PoincarePlot;
class XYPlot;
class XYView;
class GraphWidget;
class GraphView;
class HistogramPlot;
class HistogramView;
class GraphCommon;
class HeatmapPlot;
class HeatmapView;
class AlarmBar;
class ShortcutRegistry;
class FrontPanel;
class MdiArranger;
class QMdiArea;
class QToolButton;
class QPushButton;
class QDockWidget;
class DeviceSidebar;
class QMdiSubWindow;

/// The application window: toolbars, status bar, the alarm banner and an
/// MDI area with four windows - LCD display, analog meter, graph (InstanceWidget)
/// and readings table - placed by an MdiArranger.
///
/// The meters of the process are in a DeviceSession (sidebar "Connected
/// devices", --connect, SCPI), each with its front panel; they record
/// together.
class MainWindow : public QMainWindow, private Ui::UIMainWindow
{
  Q_OBJECT
public:
  /// @param parser the processed command line (--debug, --config-dir, --config-id)
  /// @param parent parent widget, normally none
  MainWindow(QCommandLineParser &parser, QWidget *parent = nullptr);
  /// Shows the recording in @p path in the graph used last (Ctrl+I, --load);
  /// read in the background; a message when it cannot be read. @p done is
  /// called at the end, with whether the graph shows it.
  void importRecording(const QString &path, const std::function<void(bool shown)> &done = {});
  /// Opens @p path by its kind (command line, file manager): a project
  /// (project.qtdmm, *.qtdmm-project), a bench (*.qtdmm-workspace) or a
  /// recording (*.qtdmm-rec, CSV). False (and a message) when it cannot.
  bool openFile(const QString &path);
  /// openFile() once no dialog is open and no other file is opening (a
  /// second start, the command line): the files keep their order (R28-02)
  void openFileLater(const QString &path);
  /// Shows the SCPI terminal; connects it to @p entry when one is given.
  void showScpiTerminal(const QString &entry = QString());
  /// The SCPI terminal through the open device @p id of My devices.
  void showDeviceTerminal(const QString &id);
  /// The views' lookups (m_graphViews, ...) go before the windows: the
  /// MDI area must not report a window activated while they are torn down.
  ~MainWindow() override;
  /// What quitting keeps, asking nothing: the display, the bench (auto-save),
  /// the window layout, the table's rows; closeEvent() after its question.
  void        saveForQuit();
  /// Quit for a signal (kill, Ctrl+C, logging out): as Ctrl+Q, but asking
  /// nothing; recordings not saved go to the log.
  void        quitBySignal();
  /// --debug: frame dump and the qtdmm.hid logging category.
  void      setConsoleLogging(bool);

protected Q_SLOTS:
  /// Recording state changed; enables/disables Start/Stop.
  void      runningSLOT(bool);
  /// Record and Start are there while a meter is connected (@p on).
  void      connectSLOT(bool);
  /// Start action: asks about a recording not saved and its length, then records.
  void      startSLOT();
  void      on_action_About_triggered();
  void      on_action_Help_triggered();
  /// Shows the popup menu (the window has no menu bar).
  void      on_action_Menu_triggered();
  /// Shows the front panels as the settings say.
  void      showDisplaySLOT(bool show);
  /// The front panels were shown/hidden: the settings keep it.
  void      storeDisplaySLOT();
  /// Toolbar button style: icons only or icons with text.
  void      setUseTextLabel(bool on);
  /// Title = app name, instance id and the configured meter.
  void      updateWindowTitle();
  /// Record (Space): starts the recorder, or stops it when it is running.
  void      toggleRecordingSLOT();
  /// Record and Live follow the recorder: grey dot or red square, Live
  /// pressed while live and locked while recording.
  void      updateRecorderActions();
  /// F11
  void      setFullScreen(bool on);
  /// Ctrl+M: all toolbars at once
  void      setToolbarsHidden(bool hide);
  void      toolbarHiddenHint();   ///< after hiding the toolbar by hand: how it comes back (until switched off)
  /// Arrange actions and the title-bar action follow the arranger.
  void      syncArrangeActions();
  /// Ctrl+L, Arrange > Lock layout: sidebar, toolbars and title bars go,
  /// the windows stay as they are (MdiArranger::setLocked()); unlocked,
  /// everything comes back as it was.
  void      setLayoutLocked(bool locked);
  /// "Layout locked - Ctrl+L unlocks it" over the windows for 3 s: a
  /// layout that comes locked (start, a bench loaded) says how to get out.
  void      showLockHint();
  void      askUnlockLayout();
  /// The arrow of the toolbar button at the end of the status line.
  void      updateToolbarButton();

protected:
  /// @name Parts of the constructor, in this order
  /// @{
  void      createViews();
  void      createSidebar();
  void      fillViewToolbar();
  QList<QAction *> createArrangeMenu();
  void      createDesignMenu();
  void      createStatusBar();
  /// The emergency off: every output of every power supply and generator.
  /// Also ends the scripts that run; "All outputs off" is said once the
  /// devices have confirmed it.
  void      allOutputsOff();
  /// Switches the outputs of @p devices off and waits for their answer,
  /// kOffWaitMs at most, before they are closed: closing drops a command
  /// still on its way. Returns the names of those that did not confirm it.
  QStringList outputsOffBeforeClose(const QList<MeterController *> &devices, bool everyOne = false);
  /// Closes device @p id; an output asked off and not confirmed yet gets
  /// kOffWaitMs first. Returns its name when it did not confirm in time,
  /// the outputs in @p channels.
  QStringList closeDevice(const QString &id, QList<int> *channels = nullptr);
  /// "Remove from bench": asks about a recording not saved and about an output
  /// that is on, then closes device @p id. On Cancel it stays open.
  void      removeFromBench(const QString &id);
  /// The scripts end, what they and the SCPI clients switched on goes off,
  /// before the devices close with the program.
  void      endRemoteControl();
  void      warnNotOff(const QStringList &names);
  static constexpr int kOffWaitMs = 2000;
  /// Runs the event loop, without input, until @p done or @p ms are over.
  static bool waitUntil(const std::function<bool()> &done, int ms);
  bool      m_ending = false;   ///< endRemoteControl() waits: closing again does nothing
  /// The names in the sidebar of @p devices (OutputDevice).
  QStringList outputNames(const QList<QObject *> &devices) const;
  /// The red field in the status line with the devices that have not.
  void      showOffPending();
  /// How far @p job is, with a key to cancel it, in the status bar. @p text
  /// with %p for the percent.
  void      addFileProgress(FileJob *job, const QString &text, const QString &cancelTip);
  /// In the status bar until an output is asked on again.
  void      showOffMessage(const QString &text, int ms);
  /// Takes @p text away when the status bar still shows it.
  void      endStatusMessage(const QString &text);
  /// In the connection field of the status bar, @p tip on it; one that is
  /// not @p stays goes after a while.
  void      showStatus(const QString &text, const QString &tip, bool stays);
  void      placeWindow();
  /// @}

  DeviceSession     *m_session;   ///< the meters of this process and their network services
  InstanceWidget    *m_wid;
  /// @name The front panels of the meters connected
  /// One MDI window each (role Instrument), by MeterController::source().
  /// Its X hides it, the meter stays connected. LCD (Ctrl+1) shows and
  /// hides them all.
  /// @{
  QMap<QString, QMdiSubWindow *> m_panelWins;
  /// The panels of an "x in 1" device's further functions (DeviceFunction),
  /// by its source; the main function is in m_panelWins.
  QMultiMap<QString, QMdiSubWindow *> m_functionWins;
  /// What a workspace said of a panel, by the entry of My devices, until
  /// its meter is open.
  struct PanelState
  {
    ValueRef value;
    std::optional<bool> folded;   ///< unset: not chosen (FrontPanel::foldChosen())
    std::optional<QList<int>> secondaries;   ///< the LCD's small line, unset: not chosen
    bool     shown = true;
    QString  geometry;   ///< "x y w h" in Free mode
    std::optional<int> lcdVariant;   ///< its own LCD colours, unset: the settings'
  };
  QMap<QString, PanelState> m_panelStates;
  /// The entries a workspace had connected, to open (openPending()).
  QStringList m_pendingOpen;
  /// The entry of My devices that was the window's meter before 26.4
  /// (InstanceWidget::takeOldDevice(), WorkspaceFile::windowDevice): the
  /// next applyWorkspace() connects it first, values without a source are its.
  QString     m_oldDevice;
  /// The layout tree of the workspace, set again once its panels are there.
  QString     m_pendingLayout;
  /// A front panel for @p ctl, in its state of the workspace.
  void        addPanel(MeterController *ctl);
  /// A front panel's window for @p ctl, named @p name ("panel-<id>", for a
  /// further function "panel-<id>.<key>"), with its signals.
  QMdiSubWindow *makePanel(MeterController *ctl, const QString &name, const QString &title);
  void        removePanel(const QString &source);
  /// The workspace's @p state of a panel on its window @p win.
  void        applyPanelState(QMdiSubWindow *win, const PanelState &state);
  /// The LCD's look on @p panel: its colours (its own or the Appearance
  /// page's), the tint, its meter's display.
  void        applyLcdLook(QMdiSubWindow *win);
  /// The key of @p win's own LCD colours in m_panelLcd: its source, for an
  /// "x in 1" device's further function source.function (each window its own).
  static QString lcdKey(const QMdiSubWindow *win);
  /// The LCD colours of the panel of @p source, unset: the settings' again.
  void        setPanelLcdVariant(const QString &key, std::optional<int> variant);
  /// The LCD colours chosen in a panel's context menu (LcdWidget::LcdVariant),
  /// by source; gone with its meter closed.
  QHash<QString, int> m_panelLcd;
  /// Opens the entries of m_pendingOpen.
  void        openPending();
  /// Before device @p id is closed: true when its recording is saved, or
  /// the user discards it after @p text.
  bool        keepRecordingOf(const QString &id, const QString &text);
  /// The front panel windows.
  QList<QMdiSubWindow *> panelWindows() const { return m_panelWins.values() + m_functionWins.values(); }
  /// Whether @p win shows an instrument: a front panel or an analog meter.
  bool        isInstrument(const QMdiSubWindow *win) const;
  /// Connect (@p on) or disconnect all devices of the bench: Connect in the
  /// toolbar and the graph's menu. One device by its own context menu.
  void        connectBench(bool on);
  /// The panel in @p win, nullptr for another view.
  static FrontPanel *panelOf(const QMdiSubWindow *win);
  /// The window's background behind @p view: the design's frame (metal) or the palette's.
  /// An @p instrument (front panel, analog meter) in Silver stands on the
  /// area's colour: its rounded bezel fills the window, and the corners
  /// would show the top of the frame's gradient, nearly white.
  void        applyFrame(QWidget *view, bool instrument = true);
  /// @}
  AnalogMeter   *m_meter;
  /// @name Added analog meters and Poincaré plots
  /// The first of each (m_meter "meter", m_poincare "poincare") is always
  /// there, shown or hidden; more ("meter-2", "poincare-2", ...) come from
  /// the menu, each with its value (a meter also its style), and go when
  /// closed.
  /// @{
  enum class Added { Meter, Poincare, XY, Histogram, Heatmap, Graph };
  QList<QMdiSubWindow *> m_added;
  QAction    *m_newMeterAction = nullptr;
  QAction    *m_newPoincareAction = nullptr;
  QAction    *m_xyAction = nullptr;
  QAction    *m_resultsAction = nullptr;
  QAction    *m_scriptsAction = nullptr;
  ScriptsMenu *m_scriptsMenu = nullptr;
  QList<QAction *> m_scriptButtons;   ///< the scripts' buttons on toolBarDMM, after m_scriptsAction
  void        placeScriptButtons();
  ResultsWidget *m_results = nullptr;
  QMdiSubWindow *m_resultsWin = nullptr;
  QAction    *m_newXYAction = nullptr;
  XYPlot     *m_xyPlot = nullptr;
  QMdiSubWindow *m_xyWin = nullptr;
  QHash<XYPlot *, XYView *> m_xyViews;
  /// The graphs: the first one in m_graphWin, more added.
  QHash<GraphWidget *, GraphView *> m_graphViews;
  /// The graph (QCP) the window's picture actions are for (Print, the export's
  /// picture, Into the project): the one used last; nullptr: none used yet.
  QPointer<GraphView> m_pictureGraph;
  /// m_pictureGraph set: Record and Live show the state of what it shows.
  void        setPictureGraph(GraphView *view);
  /// m_pictureGraph while its window is shown: a hidden one is no longer the one used.
  GraphView *pictureGraph() const;
  /// The graph whose window is active, else pictureGraph(), else the first
  /// one: zoom, note, copy image and Sources... are for it.
  GraphView *currentGraph() const;
  /// Reset in a graph's menu: the file it shows closes; outside a recording
  /// the readings of the devices whose values it shows are cleared - that
  /// graph's only; a recording under way goes as a whole (toolbar Clear).
  void      resetGraph(GraphView *view);
  /// What Export writes for a graph (QCP): the file it shows, else the
  /// recording of its values. In the background, @p done at the end; when
  /// it failed, why was said.
  void        writeGraphRecording(GraphView *view, const QString &path, bool everyReading,
                                  const RecordingFile::Columns &columns, const std::function<void(bool ok)> &done);
  /// What writes the file @p view shows; nothing when it has no readings.
  static std::optional<RecordingExport::Job> fileJob(const GraphView *view, const QString &path, bool everyReading,
                                                     const RecordingFile::Columns &columns);
  QAction    *m_newHistogramAction = nullptr;
  QAction    *m_newHeatmapAction = nullptr;
  QAction    *m_heatmapAction = nullptr;
  QAction    *m_histogramAction = nullptr;
  QAction    *m_newGraphAction = nullptr;
  /// A window with another view of @p kind showing @p value, numbered
  /// @p number (the next free one for 0); not shown yet.
  QMdiSubWindow *addViewWindow(Added kind, const ValueRef &value, int number = 0);
  /// Another view of @p kind for @p value, shown and placed; with @p ask
  /// its Sources dialog first, cancelled no view.
  QMdiSubWindow *newView(Added kind, const ValueRef &value, bool ask = false);
  /// Another graph showing @p value, without one the first meter's main value.
  void        newGraph(const ValueRef &value = ValueRef());
  /// The dialog of the values a graph shows; false when cancelled.
  bool        editGraphSources(GraphView *view);
  void        applyGraphLook(GraphView *view);
  /// Asks for a recording and shows it in the graph of @p view.
  void        loadIntoGraph(GraphView *view);
  /// The recording file the user picks to load; empty when cancelled.
  QString     askRecordingPath();
  /// Shows the recording in @p path in the graph of @p view; false (and a
  /// message) when it cannot be read.
  void        loadRecordingInto(GraphView *view, const QString &path, const std::function<void(bool shown)> &done = {});
  /// @p failed: what to do with a file that is no recording, instead of the message.
  void        readRecording(GraphView *view, const QString &path, const std::function<void(bool shown)> &done,
                            const std::function<void()> &failed);
  /// The graph the recording of the toolbar and the project goes into.
  GraphView  *importGraph() const;
  /// It shows a file now: in front, Record and Live follow it.
  void        showImported(GraphView *view);
  RecordingImport *m_import;
  std::function<void()> m_importNext;   ///< asked for while another is read: that one ends
  /// A recording from the toolbar or the project: into the graph used last,
  /// without one into a new graph.
  void        importRecording();
  void        newMeter(const ValueRef &value) { newView(Added::Meter, value); }
  void        removeAddedWindow(QMdiSubWindow *win);
  /// The analog meter or Poincaré plot in @p win, nullptr for another window.
  MeterView  *meterViewOf(const QMdiSubWindow *win) const;
  PoincareView *poincareViewOf(const QMdiSubWindow *win) const;
  XYView      *xyViewOf(const QMdiSubWindow *win) const;
  QList<QMdiSubWindow *> xyWindows() const;
  bool        editXYSources(XYView *view);
  /// The design's colours on a side plot (XY diagram, histogram, heatmap).
  void        applyPlotColors(GraphCommon *plot);
  HistogramView *histogramViewOf(const QMdiSubWindow *win) const;
  HeatmapView *heatmapViewOf(const QMdiSubWindow *win) const;
  /// @name Graphs
  /// The first one ("graph") is always there, more ("graph-2", ...) come
  /// from the menu and go when closed. All work alike on the session's
  /// readings: each with its curves, axes, time window, cursors and
  /// statistics. The window's actions (print, export, zoom, note) are for
  /// the one used last (pictureGraph()).
  /// @{
  /// The window of a graph @p name ("graph", "graph-2") with @p title,
  /// showing @p value; not shown yet, not among m_added.
  QMdiSubWindow *addGraphWindow(const QString &name, const QString &title, const ValueRef &value);
  GraphView *graphViewOf(const QMdiSubWindow *win) const;
  /// What a new graph @p win starts with ticked (GraphAutofill).
  QList<ValueRef> autofillGraphValues(const QMdiSubWindow *win) const;
  QList<ValueRef> autofillFrom(const MeterController *ctl, const GraphView *view) const;
  /// Every value of @p ctl has said its unit.
  static bool unitsKnown(const MeterController *ctl);
  /// Readings an empty graph waits for the units before it fills anyway.
  static constexpr int kAutofillReadings = 20;
  /// The graph windows, the first one first.
  QList<QMdiSubWindow *> graphWindows() const;
  /// The recording of @p ctl when a graph shows a value of it, else nullptr:
  /// a mark of an alarm or SCPI goes there.
  RecordingStore *graphStoreFor(const MeterController *ctl) const;
  /// Shows a graph's window: the first one by its action.
  void        showGraphWindow(QMdiSubWindow *win);
  /// The window's entry of a view's own menu: Hide view, Close window for one added.
  QAction    *hideAction(QMdiSubWindow *win);
  /// @}
  /// The windows of all analog meters or Poincaré plots, the first one first.
  QList<QMdiSubWindow *> meterWindows() const;
  QList<QMdiSubWindow *> poincareWindows() const;
  QList<QMdiSubWindow *> histogramWindows() const;
  QList<QMdiSubWindow *> heatmapWindows() const;
  /// The readings table or a Poincaré plot: a window of the column on the right.
  bool        isColumn(const QMdiSubWindow *win) const;
  /// @p value dragged out of the sidebar and dropped at @p pos of the area:
  /// onto a view (analog meter, Poincaré plot, graph, readings table, the
  /// big line of its device's front panel), or a menu of new views.
  void        dropValue(const ValueRef &value, const QPoint &pos);
  /// The design's colours for @p plot.
  void        applyPoincareColors(PoincarePlot *plot);
  /// @}
  ReadingsWidget *m_readings;
  BasketWidget *m_basket = nullptr;
  PoincarePlot *m_poincare;
  HistogramPlot *m_histogram = nullptr;
  QHash<HistogramPlot *, HistogramView *> m_histogramViews;
  HeatmapPlot *m_heatmap = nullptr;
  QHash<HeatmapPlot *, HeatmapView *> m_heatmapViews;
  AlarmBar   *m_alarmBar;
  class UpdateBar *m_updateBar;
  class AlarmService *m_alarmService;
  QMdiArea   *m_mdi;
  MdiArranger *m_arranger;
  QLabel      *m_remoteLabel = nullptr;     ///< "Remote control: n scripts", while SCPI clients control outputs
  QToolButton *m_lockButton = nullptr;      ///< shown while the layout is locked; a click asks to unlock
  QToolButton *m_toolbarButton = nullptr;   ///< toolbar on/off, at the end of the status line
  QToolButton *m_allOffButton = nullptr;    ///< the emergency off, while a device with outputs is open
  ElidedLabel *m_offWarning = nullptr;      ///< devices that did not confirm it
  QToolButton *m_remoteLock = nullptr;      ///< SCPI clients locked by it, a click allows them again
  QMdiSubWindow *m_meterWin;
  QMdiSubWindow *m_graphWin;
  QMdiSubWindow *m_readingsWin;
  QMdiSubWindow *m_poincareWin;
  QMdiSubWindow *m_histogramWin = nullptr;
  QMdiSubWindow *m_heatmapWin = nullptr;
  QMdiSubWindow *m_basketWin;
  QAction    *m_displayAction = nullptr;
  QAction    *m_meterAction = nullptr;
  QAction    *m_readingsAction = nullptr;
  QAction    *m_poincareAction = nullptr;
  QAction    *m_basketAction = nullptr;
  QAction    *m_graphToBasket = nullptr;   ///< the recording and the graph into the project basket
  QAction    *m_labPlotLive = nullptr;     ///< Live in LabPlot, while it records
  QAction    *m_projectAction = nullptr;   ///< the toolbar's project button: its window or a new one, the arrow the rest
  QAction    *m_benchIntoProject = nullptr;   ///< "Move bench to project", the menu of fillMoveBenchMenu()
  QList<QAction *> m_benchActions;   ///< bench and project: off while My devices is empty
  bool        m_basketBeside = false;   ///< the project's window beside the start page
  QPointer<LabPlotLive> m_live;            ///< the recording live in LabPlot, while it goes on
  QAction    *m_tableToBasket = nullptr;   ///< the readings into the project basket
  QAction    *m_graphExport = nullptr;     ///< the export dialog, from the graph (Ctrl+E)
  QAction    *m_tableExport = nullptr;     ///< the export dialog, from the readings table
  QAction    *m_addDeviceAction = nullptr;
  QDockWidget   *m_sidebarDock = nullptr;
  QElapsedTimer  m_designApplied;          ///< since setDesign(): its own palette change is no switch
  bool           m_designPending = false;  ///< the desktop switched: setDesign() on its way
  QAction       *m_sidebarAction = nullptr; ///< shows and hides the sidebar
  DeviceSidebar *m_sidebar = nullptr;     ///< "My devices" at the left
  /// "Settings..." of an entry: its meter's settings; a device connected
  /// takes them at once (connected anew), unchanged ones change nothing.
  /// Info and settings of the entry @p id, on its Info tab or the Settings tab.
  void        deviceSettings(const QString &id, bool settingsTab = false);
  /// The Info tab's state of the entry @p id: in use where, connected,
  /// the last reading, the values; rich text.
  QString     deviceStatus(const QString &id) const;
  /// Connects the entry @p id (DeviceSession::open()), unless its port is in use.
  /// Opens the entry @p id of My devices; @p waitForDevice: a workspace's
  /// meter that is not there stays, its panel says so, and connects when it
  /// comes (DeviceSession::open()).
  void        openBeside(const QString &id, bool waitForDevice = false);
  void        showSidebar(bool show);
  /// The node "Open devices" anew: the meters of the session with their
  /// readings (each second while the sidebar is shown).
  void        updateOpenDevices();
  /// The node "Services": the SCPI server and HiSLIP of this window.
  void        updateServices();
  /// The web view's link as a QR code, for a phone or tablet.
  void        showWebViewCode();
  QTimer     *m_openTimer = nullptr;
  /// The places (DeviceLibrary::place()) the open devices use, with the
  /// meter that uses each.
  QMap<QString, const MeterController *> placeOwners() const;
  /// The places (DeviceLibrary::place()) the open devices use, with
  /// "Connected: x" for the assistant's cards.
  QMap<QString, QString> placesInUse() const;
  /// The assistant "Add device": the device into My devices, connected
  /// unless "Save only". @p start: an AddDeviceDlg::Connection to begin
  /// with (a calculated value's settings), -1 page 1; @p input: a new
  /// integral's value.
  void        addDevice(int start = -1, const ValueRef &input = ValueRef(0));
  /// The assistant at the settings of a new logic node of @p type
  /// ("formula", "generator", "integral"; "Integrate..." of a value).
  void        addNode(const QString &type, const ValueRef &input = ValueRef(0));
  /// The settings of a logic node of @p type for the entry @p id (empty: a
  /// new one) as stored (@p stored, null: a new one), with what it may take.
  NodeEditor *makeNodeEditor(const QString &type, const QString &id, const LogicNode *stored,
                             const QString &name, const ValueRef &input = ValueRef(0));
  /// Whether inputs taken by the node of entry @p id close a loop through
  /// the calculated values of My devices.
  /// What a script node's settings ask of QtDMM: scripts, a new one, the editor, trust.
  ScriptNodeEditor::Host scriptNodeHost();
  std::function<bool(const QList<ValueRef> &)> loopCheck(const QString &id) const;
  /// The dialog of a node's entry (its NodeEditor; one of before too,
  /// LegacyNodes): its keys as set, none when cancelled; @p name the new
  /// name on the way out.
  std::optional<QVariantMap> editNode(const QString &id, const QVariantMap &keys, QString *name);
  /// The node of an entry's @p keys (Node/json, or one of before), null for
  /// a device; why not in @p why.
  std::unique_ptr<LogicNode> nodeOf(const QVariantMap &keys, QString *why = nullptr) const;
  /// The values of My devices a formula may take (all but the entry @p id).
  QList<FormulaNodeDlg::Choice> formulaChoices(const QString &id) const;
  /// The supplies and generators of My devices a setpoint node may set.
  QList<SetpointNodeEditor::Target> setpointTargets() const;
  /// The entry @p id of My devices takes @p keys; a device connected takes
  /// them at once (connected anew, its panel as it was).
  void        applyEntryKeys(const QString &id, const QVariantMap &keys);
  /// The empty start: without a meter connected (or about to be) the window
  /// shows the big button "Add device", and "Connect from My devices" when
  /// it has entries, over the area instead of the views.
  void        updateEmptyStart();
  /// The start page over the area, or left of the project's window while
  /// that one shows (the arrangement keeps the left free for it).
  void        placeEmptyStart();
  QString     projectTip() const;
  QWidget    *m_emptyStart = nullptr;   ///< covers the area, with the buttons
  QPushButton *m_emptyConnect = nullptr;   ///< "Connect a device from My devices"
  QWidget    *m_emptyProject = nullptr;    ///< the start page's projects (fillEmptyProject())
  QAction    *m_arrangeTop;
  QAction    *m_arrangeLeft;
  QAction    *m_arrangeFixed;
  QAction    *m_arrangeFree;
  QAction    *m_titleBars;
  QAction    *m_lockLayout = nullptr;
  bool        m_lockedAtQuit = false;   ///< saveForQuit() unlocked it: saved as locked
  /// What the lock hid or switched off, to give back as it was
  struct BeforeLock
  {
    bool sidebar = false;
    bool toolbars = true;    ///< the toolbars were shown
    QSize size;              ///< the main window's (shrunk by the sidebar going)
    QSize content;           ///< m_content
    QHash<QAction *, bool> enabled;
  } m_beforeLock;
  bool        m_bySignal = false;   ///< quitBySignal(): closeEvent() asks nothing
  bool        m_quitting = false;   ///< in closeEvent(): leaveBench() asks as at exit
  bool        m_startDisplay = true;   ///< Display/show of the start layout (auto-save off)
  QMenu      *m_arrangeMenu;
  QMenu      *m_recentMenu = nullptr;   ///< Arrange > Recent workspaces
  QMenu      *m_designMenu;
  bool        m_restoring = false;   ///< restoreWindows() is setting the actions
  QStringList m_openingPending;   ///< openPending(): the meters still to come, a view's among them waits
  /// The panel windows make room for the keys (FrontPanel::keysHeight()).
  void        updateControls();
  // Window size (package 26.2, 4a): the window starts at the size its
  // content needs and grows when a view is shown for the first time, up to
  // 84 % of the screen per side. It never shrinks by itself and stops
  // growing for good once the user sized it. Views shown while it is
  // maximized or full screen get their room once when it comes back.
  bool        m_userSized = false;   ///< persisted as Windows/user-sized
  bool        m_growEnabled = false; ///< off until the window is on screen
  QSize       m_expectSize;          ///< the size we asked for last
  QSize       m_pendingGrow{0, 0};   ///< growth asked for while maximized
  QSize       m_content;             ///< what the views need; the window may be bigger (the first start)
  bool        m_wasFull = false;     ///< maximized or full screen before the last state change
  bool        m_unmaximizing = false;   ///< back from maximized, the size settling
  QSet<QObject *> m_grown;           ///< views the window already grew for
  int         em() const;            ///< a font height, the unit of all sizes
  /// Width and height a view adds to the window (0 = none in that direction).
  QSize       growthFor(QMdiSubWindow *win) const;
  /// Grows the window by @p delta within the limits, moving it up/left when
  /// the frame would stick out of the screen.
  void        autoGrow(const QSize &delta);
  /// Resizes to @p size, moving up/left when the frame would stick out.
  void        resizeOnScreen(const QSize &size);
  /// A view was shown: grow for it once per session.
  void        growFor(QMdiSubWindow *win);
  QAction    *m_fullScreen;
  QAction    *m_toolbars;
  QAction    *m_zoomIn;
  QAction    *m_zoomOut;
  QAction    *m_zoomFit;
  QAction    *m_copyImage;
  QAction    *m_noteAction;   ///< a note in the graph (Ctrl+Shift+N)
  ShortcutRegistry *m_shortcuts = nullptr;
  bool        m_running;
  ElidedLabel *m_error;
  QString     m_offMessage;   ///< the last showOffMessage()
  QTimer      m_errorAge;   ///< a message of one line goes after a while
  ElidedLabel *m_info;
  QMenu      *m_menu;
  QAction    *m_arrangeEntry = nullptr;   ///< Arrange in m_menu, shown while the toolbar is hidden
  HelpDlg    *m_helpDlg;
  QAction    *m_logAction = nullptr;
  QAction    *m_updateAction = nullptr;   ///< Check for updates (not in package builds)
  LogDlg     *m_logDlg = nullptr;   ///< made when first opened
  QAction    *m_scpiTerminalAction = nullptr;
  ScpiTerminal *m_scpiTerminal = nullptr;   ///< made when first opened
  /// The capture windows of the open devices by their sidebar id, made when
  /// first opened, gone with the device.
  QHash<QString, QPointer<CaptureDlg>> m_captureDlgs;
  QString     m_configId;
  QPointer<class PhotoDlg> m_photoDlg;   ///< "Photo of the setup", while open

  /// Opens "Photo of the setup" for the open project.
  void        photoSetup();
  /// A note's photo @p photo (its path in the project) in a window of its own.
  void        showPhoto(const QString &photo);

  void        setupIcons();
  void        createActions();
  /// Menu-only actions and their shortcuts (the window has no menu bar).
  void        createExtraActions();
  /// The commands with a key for the page Keyboard (ShortcutRegistry);
  /// the user's keys applied, the tooltips name them: "Record (Space)".
  /// @p workspace: the menu's Load/Save workspace.
  void        createShortcuts(const QList<QAction *> &workspace);
  /// Adds @p view as an MDI window with @p title (@p role: MdiArranger::Role;
  /// @p name identifies it in the settings).
  QMdiSubWindow *addView(QWidget *view, const QString &title, int role, const QString &name);
  /// The context menu of the sidebar's row of @p value (ValueMenu).
  void        valueMenu(const ValueRef &value, const QPoint &globalPos);
  /// Frames the views showing @p value for a moment (a click on the marks
  /// of its row in the sidebar).
  void        pointToViews(const ValueRef &value);
  /// @name The readings table's meters
  /// The meters in it (m_tableMeters; none chosen: all connected). The
  /// table logs the readings of all of them in its own store, in the order
  /// they come, with the Device column.
  /// @{
  QStringList m_tableMeters;   ///< sources ("device:<id>"); empty: all connected
  /// The meters the table shows now: m_tableMeters, or all connected.
  QStringList tableSources() const;
  QList<QMetaObject::Connection> m_tableLinks;
  /// The table anew for tableSources(): its rows from before, merged by time.
  void        applyTableSources();
  /// The readings of the meters in the table to it (the open ones of them).
  void        connectTableSources();
  /// The table shows @p value (its meter is in it, the value not hidden).
  bool        tableShows(const ValueRef &value) const;
  /// Shows or hides @p value in the table; another meter's first value
  /// shown brings it in (its other values hidden), its last one hidden takes it out.
  void        setTableShown(const ValueRef &value, bool shown);
  /// "Sources..." of a view: the values of the open meters it shows.
  /// "Sources..." of a view; for View::Meter the analog meter @p meter,
  /// nullptr for the first. False when cancelled.
  bool        editSources(ValueMenu::View view, MeterView *meter = nullptr, PoincareView *plot = nullptr,
                          GraphView *graph = nullptr, HistogramView *histogram = nullptr, HeatmapView *heatmap = nullptr);
  /// Values... of a front panel: its device's values on the big and small line.
  void        editPanelValues(FrontPanel *panel);
  QAction    *m_graphSources = nullptr;   ///< in the graph's menu, with more than one meter
  QAction    *m_tableSources = nullptr;   ///< in the table's menu, the same
  /// A meter's name by its source, also after it was closed.
  QString     sourceName(const QString &source) const;
  /// @}
  /// The sidebar's row of value @p id of a meter open beside.
  DeviceSidebar::Value otherValueRow(const MeterController *ctl, int id) const;
  /// Fills @p menu for @p value of an open meter (ValueMenu).
  void        fillValueMenu(QMenu *menu, const ValueRef &value);
  /// A checkable action that shows/hides @p win.
  /// The arrow of @p action's button in the toolbar: @p fill lists the views.
  void        addViewMenu(QAction *action, const std::function<void(QMenu *)> &fill);
  /// An entry of such a list: @p win shown or not, ticked.
  void        addViewEntry(QMenu *menu, QMdiSubWindow *win, const QString &name);
  /// @p win's title with the device of @p value, for such a list.
  QString     viewName(const QMdiSubWindow *win, const ValueRef &value) const;
  QAction    *windowAction(QMdiSubWindow *win, const QString &text, const char *shortcut,
                           const char *icon, const QString &whatsThis);
  void        bindWindowAction(QAction *action, QMdiSubWindow *win);
  /// The window's context menu (from its header line).
  void        windowMenu(QMdiSubWindow *win, const QPoint &globalPos);
  /// "View": hold, copy, save, save as and print, the same in every graph.
  /// @p name starts the file's name ("histogram").
  void        addViewMenu(QMenu *menu, GraphCommon *plot, const QString &name, const std::function<void()> &saveAs,
                          const std::function<void()> &print);
  /// The same for a side plot, with its own save dialog and printing.
  void        addPlotViewMenu(QMenu *menu, GraphCommon *plot, const QString &name);
  /// "Reset" of a side plot, in the menu itself: it deletes its readings.
  void        addPlotReset(QMenu *menu, GraphCommon *plot);
  /// A side plot's picture into a file asked for.
  void        savePlotAs(GraphCommon *plot, const QString &name);
  /// @p plot's picture into the project, without a question.
  void        savePictureToProject(GraphCommon *plot, const QString &name);
  /// The results' table as CSV and their graph as a picture, into the project.
  void        resultsToProject();
  void        addPanelColourMenu(QMenu *menu, QMdiSubWindow *win);
  void        addGraphMarkActions(QMenu *menu, GraphWidget *graph, int mark);
  /// Starts a recording of the devices whose values @p graphView shows, as
  /// its menu and its record button do; stops one that runs.
  void        toggleGraphRecording(GraphView *graphView);
  /// Back to Live from a recording or a file @p graphView stands on.
  void        graphToLive(GraphView *graphView);
  void        addGraphMenu(QMenu *menu, GraphView *graphView, const QPoint &globalPos);
  /// The limit test's dialog for the meter @p ctl; @p enable ticks "Check
  /// the limits" in it (switched on from the menu without limits yet),
  /// @p id >= 0 sets the value it judges.
  void        editLimits(MeterController *ctl, bool enable, int id = -1);
  /// The rules of the meter @p ctl in a submenu of @p parent, "Limits & alarms":
  /// PASS/FAIL test, limits, alarms.
  void        addRulesMenu(QMenu *parent, MeterController *ctl);
  /// A new alarm on @p value, edited in AlarmDlg and given to its meter.
  void        addAlarm(const ValueRef &value);
  /// Window layout from/to the settings (Windows/... keys).
  void        restoreWindows();
  /// The bench into the settings, for the next start; without Windows/auto-save
  /// only when \a always.
  void        saveWindows(bool always = false);
  /// Windows/auto-save (General: Save the bench on exit), on by default.
  bool        autoSaveBench() const;
  /// @name Workspace: the window layout, from the settings or a file
  /// @{
  /// Reads a key; the type of @p def says bool or string.
  using WorkspaceGet = std::function<QVariant(const QString &key, const QVariant &def)>;
  using WorkspaceSet = std::function<void(const QString &key, const QVariant &value)>;
  /// Shows the windows, mode, tree, title bars, design and (Free) positions.
  void        applyWorkspace(const WorkspaceGet &get);
  void        storeWorkspace(const WorkspaceSet &set);
  /// One graph's part of it, under its key (GraphView::key()); the
  /// first one also reads the values of a bench from before 26.4.
  void        applyGraphState(GraphView *view, const WorkspaceGet &get,
                              const std::function<ValueRef(const QString &)> &valueOf);
  void        loadWorkspace();
  /// Loads the workspace @p file; false (with a message) when it is none.
  bool        loadWorkspaceFile(const QString &file);
  /// Save bench as: the set-up under a name and a description, into a file.
  /// Name and description asked; the file chosen when \a chooseFile (Save
  /// bench as), else named after it in the project's benches [E 25.11.].
  void        saveWorkspace(bool chooseFile = true);
  /// Save bench: into the file of the bench in use, without a question;
  /// none yet: saveWorkspace().
  void        saveBench();
  /// Writes the set-up, a picture of the windows and the devices' entries
  /// into @p file as the bench in use; false (with a message) when it fails.
  bool        writeWorkspace(const QString &file, const QString &name, const QString &description);
  /// The set-up a changed bench is told by, as text by key: the window's
  /// @p keys and the entries of @p devices without what is turned while
  /// they run (LogicNode::setUpText()).
  static QMap<QString, QString> benchState(const QVariantMap &keys, const QList<MyDevice> &devices);
  /// The star of the bench in use: the set-up against its file.
  void        updateBenchChanged();
  /// Before the bench in use goes (another loaded, a new one, the project
  /// left, quit): one question for a changed bench and the recordings
  /// @p unsaved names (devices) that would be lost - save (the bench, then
  /// export the recordings), @p discard or cancel. True: go on.
  /// @p moveInto, when given (the name of the bench): the same question
  /// offers first to move the bench along (Leave::New); asked then also for
  /// a bench unchanged, true and @p moved when it moves.
  /// At exit: a named bench changed is saved into its file when "Save the
  /// bench on exit" is on. False: it stays changed (the setting is off).
  bool        saveBenchAtExit();
  bool        leaveBench(const QString &title, const QStringList &unsaved, const QString &discard,
                         const QString &moveInto = QString(), bool *moved = nullptr, const QString &project = QString());
  /// New empty bench: outputs off, every device closed, the windows as at
  /// a first start; the project stays open. Save bench then asks its name.
  void        newEmptyBench();
  /// The bench now is a new empty one: "Bench (new)" in the sidebar.
  void        markNewBench();
  /// Before the open project is left (closed, another one): the question
  /// of leaveBench() for a changed bench; true: go on.
  bool        leaveProject(BasketWidget::Leave why);
  /// Closes the bench in use: the question of leaveBench(), the outputs off,
  /// every device closed, the windows as at a first start. False: cancelled.
  /// Not @p ask: asked already, it closes.
  bool        closeBench(const QString &title, bool ask = true);
  /// The bench into @p project: its file moved there (benches/), one never
  /// saved goes along; @p project is the open one then.
  void        moveBenchTo(const QString &project);
  /// The bench @p file (read as @p ws, @p changed: ws differs from the file)
  /// copied, or moved (@p move), into the benches of @p project under a file
  /// and a bench name no bench there has (BasketWidget::freeBenchName()).
  /// The new path; empty when it failed (a message said so).
  QString     placeBench(const QString &file, WorkspaceFile ws, bool changed, const QString &project, bool move);
  /// The submenu "Move bench to project": the last projects (the default
  /// one too) but the open one, a new project, another one.
  void        fillMoveBenchMenu(QMenu *menu);
  /// [E 25.11.] The open project shows by its name once there is more than
  /// the default project (one of the last projects is another).
  bool        projectShown() const;
  /// The project's node in the sidebar: its benches, the one in use.
  void        updateProjectSidebar();
  /// The benches of the project in @p project (its folder and the folders
  /// under it), by name.
  QList<DeviceSidebar::Workspace> projectBenches(const QString &project) const;
  /// A project just opened (made, imported, chosen): with nothing on the
  /// bench its bench used last there, else its only one; more without one
  /// used last: the start page lists them. A bench in use stays.
  void        openProjectBench();
  /// The start page's projects: open, import, the last ones; with a project
  /// open its name and benches.
  void        fillEmptyProject();
  /// The recording as CSV and the graph as PNG, into the project basket.
  void        graphToBasket();
  /// The same for a graph (QCP): its values' recording, its picture.
  void        graphToBasketOf(GraphView *view);
  /// Asks for a file (SVG, PDF, PNG, JPEG) and writes the picture of a graph (QCP) into it.
  void        exportGraphImage(GraphView *view);
  /// The readings table as CSV, into the project basket.
  void        tableToBasket();
  /// The export dialog (ExportDlg::What @p view preselected), then writes.
  void        exportDialog(int view);
  /// The export dialog for a graph (QCP): its picture, its values.
  void        exportDialogFor(int view, GraphView *graphView);
  /// LabPlot follows the recording that goes on (LabPlotLive): a CSV and
  /// a project in the project basket, else in Documents/QtDMM; again while
  /// it runs: LabPlot opens that project once more.
  void        labPlotLive();
  /// A free path in the project's folder for @p kind: date, time, the leading device.
  QString     basketName(ProjectFolder::Kind kind, const QString &suffix) const;
  /// The workspaces used last, shared by all instances (workspaces.conf).
  RecentFiles recentWorkspaces() const;
  /// The project baskets opened last, shared by all instances (projects.conf).
  RecentFiles recentProjects() const;
  /// The sidebar's node and the menu "Recent workspaces" anew.
  void        updateRecentWorkspaces();
  /// The workspace in use: loaded or saved last (Windows/workspace-current).
  void        setCurrentWorkspace(const QString &file);
  /// For a tooltip: name, description, picture and path of @p file.
  static QString workspaceTooltip(const QString &file, const WorkspaceFile &ws);
  QString     m_workspaceFile;          ///< setCurrentWorkspace()
  QString     m_workspaceName;
  QString     m_workspaceDescription;
  QMap<QString, QString> m_benchSaved;  ///< benchState() of the file in use; empty: none
  bool        m_benchChanged = false;   ///< updateBenchChanged()
  void        openNextFile();          ///< openFileLater()'s queue, one file
  QStringList m_filesToOpen;            ///< openFileLater(), in order
  bool        m_openingFile = false;   ///< openFile() runs (its dialogs too)
  bool        m_benchLeft = false;     ///< loadWorkspaceFile(): the bench of before settled already
  bool        m_benchNew = false;       ///< newEmptyBench(), not saved yet
  bool        m_benchBaseline = false;  ///< the next updateBenchChanged() takes the state as unchanged
  bool        m_benchIntoProjectRuns = false;   ///< moveBenchTo() runs: leaving the project asks nothing
  bool        m_moveBenchPending = false;       ///< a new project takes the bench along (leaveProject())
  QAction    *m_saveBench = nullptr;
  QAction    *m_saveBenchAs = nullptr;
  QAction    *m_newBench = nullptr;
  QList<QAction *> m_benchMenuActions;  ///< the node Bench's menu, nullptr a separator
  /// @}
  /// Applies a colour design (Designs::Design) to the window and the views.
  void        setDesign(int design);
  /// Keeps the window actions checked when a window is closed or shown.
  bool        eventFilter(QObject *watched, QEvent *event) override;
  /// Saves window state; vetoed by InstanceWidget::closeWin() on unsaved data.
  void        closeEvent(QCloseEvent *)Q_DECL_OVERRIDE;
  /// Asks before quitting stops @p running scripts; true: quit.
  bool        confirmQuitScripts(int running);
  /// No context menu to hide the toolbars: they are always there.
  QMenu      *createPopupMenu() override;
  /// A size we did not ask for came from the user (or the window manager
  /// on their behalf, like snapping to a screen half): no more growing.
  void        resizeEvent(QResizeEvent *) override;
  void        changeEvent(QEvent *) override;
  void        showEvent(QShowEvent *) override;
  /// Raises this window when another instance asks for it ("RAISE_<id>").
  void        bringMainWindowToFront();
};

