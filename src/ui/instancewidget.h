//======================================================================
// File:		mainwid.h
// Author:	Matthias Toussaint
// Created:	Tue Apr 10 17:25:07 CEST 2001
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

#include <QtGui>
#include <QtPrintSupport>

#include <optional>

#include "core/limittest.h"
#include "core/reading.h"
#include "core/valueref.h"
#include "recording/recordingexport.h"
#include "recording/recordingfile.h"
#include "ui/meterview.h"
#include "ui/dialogs/printdlg.h"
#include "ui/settings/recorderprefs.h"

class MeterController;
class RecordingStore;
class DeviceSession;
class ValueFeed;
class SettingsDialog;
class Settings;
class AnalogMeter;
class PoincarePlot;
class PoincareView;
class ReadingsModel;
struct Alarm;
class DeviceLibrary;

/// The session's settings, recording control and dialogs, without a window
/// of its own (MainWindow keeps it hidden; the graphs are MainWindow's).
///
/// The window has no meter of its own: every meter connected is one of the
/// DeviceSession (MeterController: connection, min/max memory, alarms, SCPI,
/// the alarms' programs), each with its FrontPanel, which MainWindow keeps.
/// The views (analog meter, readings table, graph, Poincaré plot) show the
/// values they are given (ValueRef with the meter's source) and know nothing
/// of each other. MainWindow provides the frame (menus, toolbars, docks,
/// status bar) and hooks its actions up to the *SLOT members here.
class InstanceWidget : public QFrame
{
  Q_OBJECT
public:
  /// @param instanceId  name of this instance for multi-instance setups (--config-id)
  /// @param configPath  directory of the settings file (--config-dir), or empty
  /// @param session     the meters of the process; its network services are
  ///                    set up from this window's settings
  /// @param parent      the MainWindow
  InstanceWidget(QString instanceId, QString configPath, DeviceSession *session, QWidget *parent = nullptr);
  /// Saves the settings and asks about unsaved data (@p ask false: the
  /// caller asked already). Returns false when the user cancels;
  /// MainWindow then ignores the close event.
  bool        closeWin(bool ask = true);
  /// Export with a file dialog: the session's recording with every meter
  /// that recorded; false when cancelled or failed. Back when the file is
  /// written, for who goes on to drop the readings.
  bool        exportRecording();
  /// Whether the settings ask before unsaved readings are lost.
  bool        alertsUnsavedData() const;
  /// Asks about unsaved readings before they are lost (@p text says how,
  /// @p discard is the button that drops them): export first, drop or
  /// cancel. True when the caller may go on - nothing unsaved, exported or
  /// dropped; false for Cancel or a failed export.
  bool        keepUnsavedData(const QString &reason, const QString &discard);
  /// The settings dialog: its pages hold what MainWindow reads (the window
  /// at exit, the analog meter's style, the shown display, the keys).
  SettingsDialog *settingsDialog() const { return m_configDlg; }
  /// The active device (MainWindow), the one the settings' Alarms page
  /// shows first: its source.
  void        setActiveSource(const QString &source) { m_activeSource = source; }
  /// The settings' Alarms page with the alarms of the meter @p source
  /// (MeterController::source()).
  void        openAlarms(const QString &source);
  /// An analog meter to feed (created and docked by MainWindow), with the
  /// settings' look; removeMeter() before its window goes.
  MeterView  *addMeter(AnalogMeter *meter);
  void        removeMeter(MeterView *view);
  const QList<MeterView *> &meters() const { return m_meters; }
  /// A Poincaré plot to feed (created and docked by MainWindow);
  /// removePoincare() before its window goes.
  PoincareView *addPoincare(PoincarePlot *plot);
  void        removePoincare(PoincareView *view);
  const QList<PoincareView *> &poincares() const { return m_poincares; }
  /// Table model that gets every reading (MainWindow owns it).
  void        setReadingLog(ReadingsModel *);
  /// --debug: pass on to MeterConnection::setConsoleLogging() of every meter,
  /// or only of the My devices entries @p only (--debug-device).
  void        setConsoleLogging(bool on, const QStringList &only = {});
  Settings   *settings() const { return m_settings; }
  /// "My devices", shared by all instances.
  DeviceLibrary *devices() const { return m_devices; }
  /// The entry of My devices a window from before 26.4 had as its own meter
  /// (DMM/my-device), once: its rules from the window go into the entry and
  /// the key goes. A meter set up in the window without an entry (Manual)
  /// gets one, or takes the entry at its place with its model. Empty when
  /// the window had none.
  QString     takeOldDevice();
  /// The file a graph shows, for Record, Live, Clear and the
  /// export without a leading meter (MainWindow's graph used last).
  struct FileView
  {
    std::function<bool()> shown;    ///< that graph shows a file
    std::function<void()> leave;    ///< back to its meter
    /// what writes the file's readings; nothing when there are none
    std::function<std::optional<RecordingExport::Job>(const QString &path, bool everyReading,
                                                      const RecordingFile::Columns &columns)> job;
  };
  void        setFileView(const FileView &view) { m_fileView = view; }
  /// The session's recording state (RecordingStore::State): the leading
  /// meter's, else View for a file shown, else Live.
  int         recordingState() const;
  /// Before a new recording: unsaved readings viewed are exported or
  /// dropped, or the user cancels (false). True at once in Live.
  bool        confirmRecording();
  /// Before a recording started by hand: asks for its length, the last
  /// one ready (RecordLengthDlg); false when the user cancels.
  bool        askRecordingLength();
  /// The Recording page's settings to the session (DeviceSession::setRecordingSetup()).
  void        applyRecordingSetup();
  /// The values the recording's threshold can watch: of every meter connected.
  QList<RecorderPrefs::TriggerChoice> triggerChoices() const;
  /// --config-dir as given (empty: the default), for the instances started from here.
  QString     configPath() const { return m_configPath; }

Q_SIGNALS:
  /// The emergency off of the dialog that waits for an export.
  void        emergencyOff();
  /// The recorder is in View, Live or Recording now (RecordingStore::State).
  void        recorderState(int state);
  /// Message for the status bar's info field.
  void        info(const QString &);
  /// Message for the status bar's connection field (from MeterConnection::error()).
  void        error(const QString &);
  /// The same about a file: @p text names it, all of @p path is for the tooltip.
  void        fileMessage(const QString &text, const QString &path);
  /// The "icons with text" preference changed.
  void        useTextLabel(bool);
  /// The symbols chosen: "colored", "plain" or "system" (Designs::IconSet).
  void        iconSet(const QString &set);
  /// Whether the front panels are shown, read from the settings, for MainWindow.
  void        showDisplay(bool show);
  /// The settings were applied (the LCDs' look, the services).
  void        configChanged();
  /// The SCPI server or HiSLIP started, stopped or got a client
  /// (ServiceHost::services()).
  void        servicesChanged();

public Q_SLOTS:
  void        quitSLOT();
  void        helpSLOT();
  /// Clears the recording; a recording viewed: Live again.
  void        clearSLOT();
  /// Starts recording (also triggered remotely via the shared state).
  void        startSLOT();
  void        stopSLOT();
  /// Back to Live from View: unsaved readings are offered for export first.
  void        liveSLOT();
  /// Opens the settings dialog on General (already open: where it is).
  void        configSLOT();
  /// Opens the settings dialog on the recording page.
  void        configRecorderSLOT();
  /// Opens the settings dialog on the Graph page.
  void        configGraphSLOT();
  /// Opens the settings dialog on the SCPI server page.
  void        configScpiSLOT();
  void        configWebViewSLOT();
  void        configScriptsSLOT();
  /// The script editor's View menu changed settings: the page takes them.
  void        updateScriptPage();
  /// The print dialog, then @p print with the printer, the title and the
  /// comment. @p pdfName: the PDF's name this time (a side plot's); empty:
  /// the file of the settings, the main graph's.
  void        printWith(const std::function<void(QPrinter *, const QString &, const QString &)> &print,
                        const QString &pdfName = QString());
  /// Writes what Export writes into @p file, without the dialog and in the
  /// background (exportJob()); the format
  /// by its suffix (csv, xlsx, ods), @p everyReading instead of the grid.
  /// @p values: only these (a graph's), empty all devices'. A file a graph
  /// shows without a leading meter (setFileView()) is that file. @p columns
  /// of a CSV or spreadsheet. @p done is called at the end, also when it
  /// failed; why was said then.
  void        writeRecordingTo(const QString &file, bool everyReading, const QList<ValueRef> &values,
                               const RecordingFile::Columns &columns, const std::function<void(bool ok)> &done);
  /// Writes @p job in the background, one at a time; without one there is
  /// nothing recorded. @p done as with writeRecordingTo().
  void        exportJob(const std::optional<RecordingExport::Job> &job, const std::function<void(bool ok)> &done);
  /// Waits for the export under way, also a client's: the window takes no input, the readings
  /// go on, a dialog can cancel it and has the emergency off (ExportWaitDialog).
  void        finishExport();
  /// Whether an export is under way, said in the status line then.
  bool        exportBusy();
  RecordingExport *exporter() const { return m_export; }
  /// The session's (DeviceSession::unsavedRecordings()); an export under
  /// way may be saving them and is finished first.
  QStringList unsavedRecordings(const QString &id = QString());
  /// The file dialog of the export: CSV, Excel, OpenDocument, every reading
  /// or a QtDMM recording; empty when cancelled, @p raw for every reading.
  QString     askExportFile(bool *raw);
  /// Settings dialog OK/Apply: re-reads the configuration (readConfig()).
  void        applySLOT();

protected:
  /// Shows the settings dialog, on @p page (a SettingsDialog::PageType) unless -1.
  void        openConfig(int page = -1);
  /// The analog meters' settings: style, needle inertia, red zone, scale, blinking.
  MeterView::Look meterLook() const;
  DeviceSession   *m_session;
  SettingsDialog  *m_configDlg;
  qtdmm::PrintDlg *m_printDlg;
  QPrinter    m_printer;
  QString     m_activeSource;   ///< setActiveSource()
  bool        m_consoleLogging = false;   ///< setConsoleLogging()
  QStringList m_consoleOnly;
  void        applyConsoleLogging(MeterController *ctl) const;
  QList<MeterView *> m_meters;
  int         m_meterStyle = -1;   ///< the settings' style last applied, -1 before the first
  QList<PoincareView *> m_poincares;
  QPointer<ReadingsModel> m_readingLog;
  FileView    m_fileView;   ///< setFileView()
  void        waitForExport(RecordingExport *exporter);   ///< finishExport(), one of them
  RecordingExport *m_export;
  bool        fileShown() const { return m_fileView.shown && m_fileView.shown(); }
  void        leaveFile() const;
  /// The meters' values by name: the recording's choice of trigger value.
  void        updateValueNames();
  Settings    *m_settings;
  DeviceLibrary *m_devices;
  QString     m_instanceId;
  QString     m_configPath;   ///< --config-dir, passed on to new instances

  /// Applies the settings to the recording and the analog meters.
  void        readConfig();
  /// The SCPI page's settings to the session's services (ServiceHost::apply()).
  void        applyScpi();
  void        applyWebView();
  QRect       parentRect() const;
};

