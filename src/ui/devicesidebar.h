// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTimer>
#include <QTreeWidget>
#include <QVariant>

#include "core/valueref.h"

class DeviceLibrary;
class QAction;
class QMenu;

/// The sidebar "Devices": the node "My devices" with the entries of the
/// DeviceLibrary in their order: the cupboard, each with its picture. A click
/// does nothing; one on the bench is bold. The
/// context menu has Info and settings (also a double click), Rename (in
/// place), Connect and Remove; dragging an entry changes the order, dragged
/// onto "Open devices" it connects.
///
/// The node "Open devices" (shown as Bench) lists the meters of the process
/// (MainWindow gives them with setOpenDevices()) with a dot, green while
/// readings come in, one not connected greyed. No readings and no states:
/// the front panels have them. Their context menu shows the front panel
/// (also a double click), connects or disconnects, and closes; dragged back
/// onto My devices one closes. Below each meter a row for each of its values,
/// its name with the unit and the marks of where it is shown; its context
/// menu says which window shows it where, dragged onto a view it shows there.
///
/// The node "Services" shows what this window offers to other programs
/// (setServices()): the SCPI server and HiSLIP, with their port or "off";
/// a double click or the context menu opens their settings, the menu also
/// copies the address.
///
/// The node "Workspaces" (shown as Recent benches) on top lists the workspace files used last
/// (setWorkspaces()) by their names, folded at the start and hidden while
/// there are none. The name of the workspace in use stands after "Bench"
/// (setCurrentWorkspace()). A double click or Enter loads one, the context
/// menu also takes it off the list or opens its folder.
class DeviceSidebar : public QTreeWidget
{
  Q_OBJECT
public:
  /// One of the meter's values, a row below its open device (fillValues()).
  struct Value
  {
    int     id = 0;         ///< Reading::id, 0 the main value
    QString name;           ///< shown: "Current DC (A)", "Value 2" before a reading
    QString text;           ///< its reading with the unit, "OL" (the device's info, not the sidebar)
    QColor  color;          ///< its curve's colour while the graph shows it, else invalid
    bool    onPanel = false;   ///< on its device's front panel, big or small
    int     meters = 0;        ///< the needle meters showing it
    int     poincares = 0;     ///< the Poincaré plots showing it
    int     histograms = 0;    ///< histograms showing it
    QStringList views;      ///< the windows showing it, for the marks' tooltip
  };

  /// One row of the node "Open devices".
  struct OpenDevice
  {
    QString id;             ///< the entry of My devices, or MeterController::source()
    QString name;
    bool    active = false; ///< readings come in
    QList<Value> values;    ///< a row each below the device
    bool    connected = true; ///< its connection is wanted (MeterConnection::isWanted())
    /// An "x in 1" device's functions (more than one), a row each above
    /// its values; a double click shows its window.
    struct Function
    {
      QString key;          ///< DeviceFunction::key; the main one's window is the device's
      QString name;
      bool    shown = true; ///< its window is open
      QString fault;        ///< what it reports (OVP ...), empty: none
      QList<int> ids;       ///< its values: their rows go below it
    };
    QList<Function> functions;
  };

  /// One row of the node "Services".
  /// A workspace used last.
  struct Workspace
  {
    QString file;
    QString name;           ///< empty: the file's name without the suffix
    QString tooltip;        ///< empty: the path
    bool    favorite = false;   ///< starred: first, never drops out of the list
    bool    current = false;    ///< the bench in use: bold
  };
  struct Service
  {
    QString id;             ///< "scpi", "hislip"
    QString name;           ///< "SCPI", "HiSLIP"
    QString value;          ///< at the right: the port, or "off"
    QString address;        ///< copied by the menu ("localhost:5025", a VISA address)
    QString tooltip;
    bool    running = false;
    bool    active = false; ///< a client is connected
    bool    failed = false; ///< switched on but could not start
  };

  explicit DeviceSidebar(DeviceLibrary *library, QWidget *parent = nullptr);

  /// The node "My devices".
  QTreeWidgetItem *devicesNode() const { return m_devices; }
  /// The item of the entry @p id, nullptr when there is none.
  QTreeWidgetItem *deviceItem(const QString &id) const;
  /// The ids of the entries, in the order shown.
  QStringList deviceIds() const;

  /// The connected devices. Rebuilds only when the list changed, else
  /// updates the readings; the dots of My devices follow.
  void        setOpenDevices(const QList<OpenDevice> &devices);
  /// The node "Open devices".
  QTreeWidgetItem *openNode() const { return m_open; }
  /// The item of the open device @p id, nullptr when there is none.
  QTreeWidgetItem *openItem(const QString &id) const;
  /// The entry of My devices chosen (selected) here, on the bench or in My
  /// devices, a value row for its device; empty: none.
  QString     chosenDevice() const;

  /// The rows of the meter's values below @p parent, after its first
  /// @p first children, also for a single one.
  /// Their context menu is valueMenuRequested().
  void        fillValues(QTreeWidgetItem *parent, int first, const QList<Value> &values);
  /// The row of value @p id of the open device @p device (OpenDevice::id),
  /// nullptr when there is none.
  QTreeWidgetItem *valueItem(int id, const QString &device) const;
  /// The value a value row stands for, by "device:<id>". Invalid source "-"
  /// for any other row.
  ValueRef    valueOf(const QTreeWidgetItem *item) const;
  /// What a drag out of the sidebar carries for the window: a value of an
  /// open device (ValueRef::toString()) or an entry of My devices (its id).
  static constexpr const char *kValueMime = "application/x-qtdmm-value";
  static constexpr const char *kDeviceMime = "application/x-qtdmm-device";

  /// The services of this window, in this order.
  void        setServices(const QList<Service> &services);
  /// The node "Services".
  QTreeWidgetItem *servicesNode() const { return m_services; }

  /// The workspaces used last, newest first; @p offerNewBench: "+ New
  /// bench..." after them. The node is hidden without either. A file that
  /// is gone is grey and loads no more.
  void        setWorkspaces(const QList<Workspace> &workspaces, bool offerNewBench = false);
  /// The name of the workspace in use, after "Bench"; empty: none.
  /// @p isNew: a new empty bench not saved yet, "Bench (new)".
  void        setCurrentWorkspace(const QString &name, const QString &tooltip = QString(), bool isNew = false);
  /// The bench in use differs from its file: a star after its name.
  void        setBenchChanged(bool changed);
  /// The node "Workspaces".
  QTreeWidgetItem *workspacesNode() const { return m_workspaces; }
  /// The open project: the node "Project: @p name" at the top with its
  /// benches (@p benches: file and name, @p current the one in use in
  /// bold) and "+ New bench..."; @p name empty: no project, no node.
  void        setProject(const QString &name, const QList<Workspace> &benches, const QString &current);
  /// The node of the project.
  QTreeWidgetItem *projectNode() const { return m_project; }
  /// The context menu of the node: load and save a bench, as in Arrange.
  void        setWorkspaceActions(const QList<QAction *> &actions) { m_workspaceActions = actions; }
  /// The context menu of the node "Bench": save, load, a new one.
  void        setBenchActions(const QList<QAction *> &actions) { m_benchActions = actions; }

  /// Shown at the start: as the user left it (@p stored, invalid when never
  /// set), else with two devices or more.
  static bool shownAtStart(const QVariant &stored, int devices);
  /// The entry @p id is connected.
  bool        isConnected(const QString &id) const;
  /// The assistant added an entry: the sidebar opens with the second device.
  static bool opensAfterAdd(int devicesBefore, int devicesAfter);

Q_SIGNALS:
  /// Info and settings of the entry @p id: its double click, its menu.
  void        settingsRequested(const QString &id);
  /// Connect the entry @p id beside the devices connected (its menu,
  /// DeviceSession::open()).
  void        openBesideRequested(const QString &id);
  /// Close the open device @p id (OpenDevice::id).
  void        closeRequested(const QString &id);
  /// Show the front panel of the open device @p id (OpenDevice::id).
  void        frontPanelRequested(const QString &id);
  /// Connect (@p on) or disconnect the open device @p id.
  void        connectRequested(const QString &id, bool on);
  /// The alarms of the open device @p id.
  void        alarmsRequested(const QString &id);
  /// The PASS/FAIL test's limits of the open device @p id.
  void        limitsRequested(const QString &id);
  /// The capture window of device @p id (CaptureDlg); one of My devices not
  /// connected yet is connected first.
  void        captureRequested(const QString &id);
  /// The SCPI terminal for the open device @p id (one with a SCPI decoder).
  void        scpiTerminalRequested(const QString &id);
  /// "Set integral to 0" of an open integral (a logic node's state).
  void        nodeResetRequested(const QString &id);
  /// The row "+ Add device..." at the end of My devices.
  void        addDeviceRequested();
  /// The settings of the service @p id ("scpi", "webview" ...).
  void        serviceSettingsRequested(const QString &id);
  /// The web view's link in the browser.
  void        serviceOpenRequested(const QString &id);
  /// The web view's link as a QR code.
  void        serviceCodeRequested(const QString &id);
  /// A click on the views of a value's row (Value::onPanel, meters ...):
  /// show where it is.
  void        viewsHighlightRequested(const ValueRef &value);
  /// The context menu of the row of value @p id (MainWindow fills it).
  void        valueMenuRequested(const ValueRef &value, const QPoint &globalPos);
  /// Load the workspace file @p path.
  void        workspaceRequested(const QString &path);
  /// "+ New bench..." at Recent benches: a new empty bench.
  void        newBenchRequested();
  /// Take @p path off the list of workspaces used last.
  void        removeWorkspaceRequested(const QString &path);
  /// Make @p path a favourite (@p on) or no more: its star, its menu.
  void        favoriteRequested(const QString &path, bool on);

public Q_SLOTS:
  /// The entries anew from the library.
  void        fill();

  QSize       sizeHint() const override;

protected:
  QMimeData  *mimeData(const QList<QTreeWidgetItem *> &items) const override;
  void        dragMoveEvent(QDragMoveEvent *event) override;
  void        dropEvent(QDropEvent *event) override;
  void        contextMenuEvent(QContextMenuEvent *event) override;
  void        keyPressEvent(QKeyEvent *event) override;
  void        changeEvent(QEvent *event) override;

private:
  void        updateMarks();
  /// The node (My devices, Open devices, ...) @p item is in, or is.
  static QTreeWidgetItem *nodeOf(QTreeWidgetItem *item);
  QString     idOf(const QTreeWidgetItem *item) const;
  /// The last row of My devices, which adds one.
  QTreeWidgetItem *m_addItem = nullptr;
  /// The id of an open device's row, else empty.
  QString     openOf(const QTreeWidgetItem *item) const;
  /// The device row above @p item: the row itself, or the one of its value
  /// or function (also a value below a function).
  static const QTreeWidgetItem *deviceRowOf(const QTreeWidgetItem *item);
  void        openMenu(QTreeWidgetItem *item, const QPoint &pos);
  /// "Capture..." in @p menu for device @p id, bold for a meter QtDMM does
  /// not know (FrameFormat::RawCapture).
  /// Null for a calculated value: it has no frames.
  QAction    *addCaptureAction(QMenu &menu, const QString &id) const;
  void        serviceMenu(QTreeWidgetItem *item, const QPoint &pos);
  void        workspaceMenu(QTreeWidgetItem *item, const QPoint &pos);
  /// The file of a workspace row that is still there, else empty.
  QString     workspaceOf(const QTreeWidgetItem *item) const;

  DeviceLibrary   *m_library = nullptr;
  QTreeWidgetItem *m_project = nullptr;
  QTreeWidgetItem *m_newBenchItem = nullptr;     ///< "+ New bench..." at Recent benches
  QTreeWidgetItem *m_newProjectItem = nullptr;   ///< "+ New bench..." in the project's node
  bool        m_offerNewBench = false;           ///< setWorkspaces()
  QTreeWidgetItem *m_workspaces = nullptr;
  QTreeWidgetItem *m_devices = nullptr;
  QTreeWidgetItem *m_open = nullptr;
  QTreeWidgetItem *m_services = nullptr;
  bool             m_devicesShown = false;    ///< My devices was opened once with devices in it
  bool             m_servicesWereOn = true;   ///< a service was on at the last setServices()
  QList<OpenDevice> m_openList;   ///< as last set: coloured anew with another design
  QList<Service>   m_serviceList;
  QList<Workspace> m_workspaceList;
  QList<QAction *> m_workspaceActions;   ///< setWorkspaceActions()
  QList<QAction *> m_benchActions;       ///< setBenchActions()
  QString     m_benchName;               ///< setCurrentWorkspace()
  bool        m_benchChanged = false;    ///< setBenchChanged()
  bool        m_benchNew = false;        ///< setCurrentWorkspace()
  bool             m_filling = false;
};
