// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <array>
#include <functional>
#include <optional>

#include "core/minmaxmemory.h"
#include "core/valueref.h"
#include "core/alarm.h"
#include "core/limittest.h"
#include "core/readingadapter.h"
#include "core/reading.h"
#include "core/sampletypes.h"
#include "core/stalerule.h"
#include "recording/recordingexport.h"
#include "recording/recordingstore.h"
#include "service/servicehost.h"

#include "device/meterconnection.h"

struct MeterSetup;
class AlarmActions;
class ScpiDevice;
class PowerSupply;
class FunctionGenerator;
class ElectronicLoad;
class OutputDevice;
class RelayCard;

/// The meter session without any user interface: the connection (MeterConnection), the
/// min/max memory, the alarms, its part in the SCPI server (ScpiDevice in a ServiceHost),
/// and the alarms' programs.
///
/// It is a source of readings: a device (its connection makes them) or a
/// logic node (Kind::Node: NodeRunner delivers them, deliver(); no
/// connection, dmm() is null). What a view asks of the source - wanted,
/// its state, its message, its kind - it asks here, not of the connection.
///
/// Views (LCD, analog meter, graph, readings table) and the window hang off
/// its signals; none of them talks to another. Whatever needs a question to
/// the user (a message box, a beep, raising the window) is left to the UI:
/// the controller reports it by a signal.
/// One function of a device that has several in one case (an "x in 1"
/// device: a supply with a multimeter, a scope with a generator). Each has
/// its own front panel and window; the device's connection is one.
struct DeviceFunction
{
  enum class Kind { Measurement, Supply, Generator };
  QString    key;    ///< "psu", "dmm": in the window's name and the workspace's keys
  QString    name;   ///< shown, translated ("Multimeter")
  Kind       kind = Kind::Measurement;
  QList<int> ids;    ///< its values (Reading ids)
};

class MeterController : public QObject
{
  Q_OBJECT
public:
  /// The meter takes part in the network services of @p host (MainWindow's);
  /// without one it keeps services of its own.
  /// What makes its readings: a device's connection or a logic node.
  enum class Kind { Device, Node };
  explicit MeterController(QObject *parent = nullptr, ServiceHost *host = nullptr, Kind kind = Kind::Device);
  ~MeterController() override;

  /// The connection; the settings page configures its port and protocol.
  /// Null for a logic node.
  MeterConnection        *dmm() const { return m_dmm; }
  /// A real device's power-supply front, when its protocol provides one.
  PowerSupply            *powerSupply() const { return m_powerSupply; }
  /// A simulated supply (a logic node's) for SOURce and OUTPut of the SCPI
  /// server; the device's own one is set by itself.
  void                    setScpiPowerSupply(PowerSupply *supply);
  /// The same for a simulated function generator.
  void                    setScpiFunctionGenerator(FunctionGenerator *generator);
  /// The same for a simulated electronic load.
  void                    setScpiElectronicLoad(ElectronicLoad *load);
  /// The same for a simulated relay card.
  void                    setScpiRelayCard(RelayCard *relays);
  /// The device's function generator (OWON SDS215S), if it has one.
  FunctionGenerator      *functionGenerator() const { return m_generator; }
  /// The device's electronic load, if it is one (not a node's).
  ElectronicLoad         *electronicLoad() const { return m_load; }
  /// The device's relay card, if it is one (not a node's).
  RelayCard              *relayCard() const { return m_relays; }
  /// Whichever of these it has; nullptr: none.
  OutputDevice           *outputDevice() const;
  /// The settings of the relays (names, exempted ...) as stored with the
  /// device's entry (RelayCard::settingsJson()); given to the card now and
  /// to one made later (another model chosen).
  void                    setRelaySettings(const QJsonObject &settings);
  QJsonObject             relaySettings() const { return m_relaySettings; }
  /// An output of it was asked off and the device has not confirmed it:
  /// closing it now would drop the command.
  bool                    offPending() const;
  /// The channels of those outputs, and switching such channels off again
  /// (the device was connected anew).
  QList<int>              offPendingChannels() const;
  void                    switchOff(const QList<int> &channels);
  /// The device's functions, the main one first; empty: one, as before
  /// (every device but an "x in 1" one, and a logic node).
  QList<DeviceFunction>   functions() const;
  /// The name value @p id goes by in a legend or a table: the device's, of
  /// an "x in 1" device with its function's ("SPM6103 · Multimeter").
  QString                 nameOf(int id) const;

  /// @name The source, device or logic node
  /// @{
  bool        isNode() const { return m_dmm == nullptr; }
  /// Connected or connecting (a device), running (a node): connectMeter(true).
  bool        isWanted() const;
  /// Where it stands: a device's link; a node is Connected while it runs and
  /// its inputs are there, Timeout while one is missing or too old (why: errorString()).
  MeterConnection::LinkState linkState() const;
  /// Its last message: the connection's, or why a node waits.
  QString     errorString() const;
  /// A short word for the state (MeterConnection::shortState()); empty when fine.
  QString     shortState() const;
  /// The model: the connection's; a node's from setNodeInfo().
  const DmmDecoder::DMMInfo &sourceInfo() const;
  /// A node's model: vendor "QtDMM", model its kind, channels its outputs.
  void        setNodeInfo(const DmmDecoder::DMMInfo &info);
  /// A node's state and why (NodeRunner): linkStateChanged() on a change.
  /// @p brief: @p detail in a few words, for the display (empty: @p detail).
  void        setNodeState(MeterConnection::LinkState state, const QString &detail = QString(), const QString &brief = QString());
  /// errorString() in a few words, as a display shows it.
  QString     errorBrief() const { return m_nodeBrief.isEmpty() ? errorString() : m_nodeBrief; }
  /// A node's readings, as a decoder's frame would bring them (the leading
  /// input's time in received/receivedWall).
  void        deliver(const DmmDecoder::DmmResponse &response) { responseSLOT(response); }
  /// @}
  /// The recorder: the readings feed it from here on, views (the graph)
  /// show it. SCPI learns when it starts or stops.
  RecordingStore *recorder() const { return m_recorder; }
  /// Whether a start nobody clicked (an alarm, SCPI) may begin a recording: not while one runs - it goes on
  /// instead of starting afresh - and not over one viewed and not saved
  /// yet, which nobody could be asked about. False says why in @p why.
  bool        mayStartRecording(QString *why = nullptr) const;
  /// The connection as @p setup says (model, port, protocol, frames per
  /// reading) and the display count; takes effect at the next connect.
  void        configure(const MeterSetup &setup);
  /// A meter of DeviceSession without a window: its recording follows the
  /// window's, which DeviceSession starts and stops it with; a start of its
  /// own (SCPI INITiate) goes there through recordingRequested(). One not
  /// saved yet does not stop a start - nobody to ask - and is overwritten.
  void        setFollowsWindow(bool follows) { m_followsWindow = follows; }
  bool        followsWindow() const { return m_followsWindow; }
  /// A start or stop from elsewhere (DeviceSession: a meter without a
  /// window was started): recordingRequested(), as an alarm's.
  void        requestRecording(bool start) { Q_EMIT recordingRequested(start); }
  /// The folder QTDMM:RECord:SAVE writes into (Documents/QtDMM at first).
  void        setSaveDir(const QString &dir) { m_saveDir = dir; }
  /// Writes the recording to @p name in that folder (SCPI QTDMM:RECord:SAVE):
  /// a file name only, a new one; CSV without a suffix. Empty, or the SCPI
  /// error ("<code>,<text>", English) why not, goes to @p done, at once or
  /// when the file is written: in the background (RecordingExport), several at
  /// a time. Closed meanwhile, the file is finished, @p done is not called.
  void        saveRecording(const QString &name, bool raw, const std::function<void(const QString &error)> &done);
  /// One of saveRecording() under way, or none.
  RecordingExport *savingRecording() const;
  /// The recording with all values of this meter and of those that recorded
  /// with it, for RecordingExport to write it to @p path (CSV, .xlsx, .ods);
  /// they count as saved then. @p only: the values to write (a graph's,
  /// ValueRef by source and id), empty: all of them. The main value is the
  /// file's time base and is always written.
  RecordingExport::Job exportJob(const QString &path, bool raw, const QList<ValueRef> &only = {},
                                 const RecordingFile::Columns &columns = {}) const;
  /// The same recording as exportJob() has it, on the grid, without
  /// writing it (LabPlotLive follows it); not saved by that.
  Recording   recording() const;
  /// What a QtDMM recording keeps of this meter (meta.json "devices"): its
  /// name, model, protocol (not of a virtual meter), the values recorded
  /// (id, unit, quantity as PortKey text, the meter's own name), the alarms
  /// and the limit test - without sounds and commands, which are paths of
  /// this computer.
  QJsonObject recordingInfo() const;
  /// The meters whose recordings saveRecording() writes along (DeviceSession:
  /// those that recorded with this one), their names before the columns.
  void        setRecordedWith(std::function<QList<MeterController *>()> meters) { m_recordedWith = std::move(meters); }
  /// The meter's display count (DMMInfo::display), for the range and the
  /// bar graph of the readings.
  void        setDisplayCounts(int counts) { m_adapter.setCounts(counts); }
  /// How many values the meter has (MeterSetup::valueCount: those of the
  /// model, the Simulated meter's chosen ones): the SCPI channels.
  void        setValueCount(int count);
  /// This instance's id (--config-id), part of the mDNS name.
  void        setInstanceId(const QString &id);
  /// Which of "My devices" the meter is (DMM/my-device) and its name, both
  /// empty when none; the name is what INSTrument:CATalog? calls it.
  void        setDevice(const QString &id, const QString &name);
  /// Where its readings come from (Reading::source): the "My devices" entry,
  /// else this instance, "device:<id>" or "instance:<id>".
  QString     source() const;
  /// The last reading of the main value (a calculated value's input), an
  /// empty Reading before the first.
  const Reading &lastReading() const { return m_lastMain; }
  /// The last reading of value @p id (Reading::id), empty before the first.
  Reading     lastReading(int id) const { return m_lastReadings.value(id); }
  /// The name of value @p id from its last reading ("Voltage DC (V)", the
  /// meter's own name of it); empty before the first.
  QString     valueName(int id) const;
  /// The values seen since the meter was connected: the highest id + 1, at
  /// least those the meter has (setValueCount(), else DMMInfo::valueCount()).
  int         valueCount() const;
  /// The entry of My devices setDevice() gave, empty for none.
  QString     deviceId() const { return m_deviceId; }
  /// The name setDevice() gave, empty for none.
  QString     deviceName() const { return m_deviceName; }
  /// The configured meter's name, for SCPI *IDN? and mDNS.
  void        setModel(const QString &model);
  QString     model() const { return m_model; }
  /// The meter's alarms; a list other than before is announced (alarmsChanged()).
  void        setAlarms(const QList<Alarm> &alarms);
  const AlarmManager *alarms() const { return m_alarms; }
  /// The colour of alertColorChanged(), invalid when none.
  QColor      alertColor() const { return m_alertColor; }
  /// The limit test (PASS/FAIL); a new one starts without a verdict.
  void        setLimitTest(const LimitTest &test);
  const LimitTest &limitTest() const { return m_limitTest; }
  LimitTest::Verdict verdict() const { return m_verdict; }
  /// The verdicts counted since the limit test was set or the count reset
  /// (resetLimitCount(), resetMinMax()).
  const LimitTest::Count &limitCount() const { return m_limitCount; }
  void        resetLimitCount();

  /// Connects (true) or disconnects the meter. False when the port could
  /// not be opened; with @p waitForDevice it tries again until the device
  /// comes (MeterConnection::open()).
  bool        connectMeter(bool on, bool waitForDevice = false);
  /// Presses the meter's key @p key (ControlBar); false when it could not be
  /// sent (no such key, not connected).
  bool        pressKey(const QString &key);
  /// The recorder started or stopped (SCPI reports it).
  void        setRecording(bool on);

  /// The network services this meter takes part in.
  ServiceHost *serviceHost() const { return m_host; }
  /// ServiceHost::apply() with this instance and model.
  void        applyScpi(const ScpiConfig &config);
  /// The SCPI server, HiSLIP and VXI-11, running or not (ServiceHost::services()).
  QList<ServiceState> services() const;
  /// Source of the SCPI screen dump (ServiceHost::setScreenshotSource()).
  void        setScreenshotSource(std::function<QByteArray(const QByteArray &)> source);

  /// Min/max memory in SI base units; +-1e20 when empty.
  /// Which value of the meter the min/max memory follows (Reading::id; the
  /// main value, 0, at first): the LCD's primary value. Another one clears it.
  void        setMinMaxValue(int id);
  int         minMaxValue() const { return m_minMaxId; }
  double      minimum() const { return m_minMax.minimum(); }
  double      maximum() const { return m_minMax.maximum(); }
  /// The min/max memory of value @p id of its own (SCPI CALCulate:AVERage
  /// (@n)), whatever the display follows; resetMinMax() clears it too.
  const MinMaxMemory &valueMinMax(int id) const { return m_valueMinMax.at(size_t(qBound(0, id, kMaxValues - 1))); }
  /// The unit of the current reading's value ("mV": prefix and base unit,
  /// as the display shows it but for Victron's time to go in h), and its
  /// base unit ("V").
  QString     unit() const { return m_lastUnit; }
  QString     baseUnit() const { return m_baseUnit; }
  /// The base unit of value @p id (Reading::id) from its last reading; the
  /// main value's is baseUnit().
  QString     valueUnit(int id) const;
  bool        overload() const { return m_overload; }

public Q_SLOTS:
  /// Clears the min/max memory, the display's and those of every value.
  void        resetMinMax();
  /// Another meter was taken over: the unit of the last reading is
  /// forgotten (empty until the next one), so that the next reading
  /// announces its unit even when it is the same.
  void        forgetUnit();
  /// The user acknowledged the alarm banner.
  void        acknowledgeAlarms();

Q_SIGNALS:
  /// The relays' settings changed on the card (the front, SCPI): for the entry.
  void                    relaySettingsChanged(const QJsonObject &settings);
  /// A reading, after min/max; overload and prefix already worked out.
  void        reading(const Reading &reading);
  /// A new minimum (@p value in SI base units, @p text and @p unit as the
  /// meter showed them).
  void        minimumChanged(double value, const QString &text, const QString &unit);
  /// A new maximum, like minimumChanged().
  void        maximumChanged(double value, const QString &text, const QString &unit);
  /// The min/max memory was cleared: the Reset key, another value to follow,
  /// or its value moved to another port (MinMaxMemory) - not a range change
  /// (mV -> V).
  void        minMaxReset();
  /// The min/max memory of value @p id changed (valueMinMax()): a new
  /// extreme, afresh on another port, or cleared (NaN, NaN). SI base units.
  void        valueMinMaxChanged(int id, double minimum, double maximum);
  /// The unit of the main value changed ("mV" -> "V"), unit(); empty after
  /// forgetUnit().
  void        unitChanged(const QString &unit);
  /// The main value's base unit changed ("V" -> "A"); empty after forgetUnit().
  void        baseUnitChanged(const QString &baseUnit);
  /// The main value went stale (StaleRule) or is current again; the views
  /// fade it. Only on a change.
  void        staleChanged(bool stale);
  /// For the status bar's connection field (MeterConnection messages, alarms, SCPI errors).
  void        error(const QString &);
  /// The source's state changed (linkState()), with the text why: the
  /// connection's, or a node's.
  void        linkStateChanged(MeterConnection::LinkState state, const QString &detail);
  /// For the status bar's info field.
  void        info(const QString &);

  /// An alarm went off. @p shown is the value as text ("12.3V" or "OL"),
  /// @p text its message, @p index its place in the list. The controller
  /// already ran its program; the sound, popup and raising the window are
  /// up to the UI.
  void        alarmRaised(int index, const Alarm &alarm, const QString &shown, const QString &text);
  /// The alarm's condition no longer holds.
  void        alarmCleared(int index, const Alarm &alarm);
  /// setAlarms() with another list: kept with the device, the sounds of
  /// the list before stop (the places may have moved).
  void        alarmsChanged(const QList<Alarm> &alarms);
  /// The alarm banner: one line per raised, unacknowledged alarm, in the
  /// colour of the first; empty when nothing is raised.
  void        alarmBannerChanged(const QString &lines, const QColor &color);
  /// The colour the display and the analog meter take: that of the alarm
  /// raised last among those raised (acknowledged or not) with
  /// Alarm::tintDisplay; invalid when there is none.
  void        alertColorChanged(const QColor &color);
  /// The limit test judged a reading of its value @p id (Reading::id;
  /// every reading, for the deviation in percent, NaN without a nominal),
  /// or has no verdict (off, disconnected, no number). The views take it
  /// for the value they show.
  void        limitJudged(int id, LimitTest::Verdict verdict, double deviation);
  /// limitCount() has changed: a verdict more, or reset.
  void        limitCountChanged(const LimitTest::Count &count);
  /// setLimitTest() - from the window or a SCPI client (CALCulate:LIMit).
  void        limitTestChanged(const LimitTest &test);
  /// An alarm wants the recorder started (true) or stopped.
  void        recordingRequested(bool start);
  /// A mark in the graph and/or the readings table: an alarm ("Alarm
  /// Overvoltage"), a change of function, a SCPI client's note (QTDMM:MARK,
  /// table only: the graph takes noteRequested());
  /// @p name is the text shown.
  void        markRequested(const QColor &color, const QString &name, bool graph, bool table);
  /// An alarm switches an output, maybe another device's (DeviceSession does it).
  void        outputRequested(const QString &source, int channel, bool on, const QString &alarmTitle);
  /// A SCPI client set a note (QTDMM:MARK "title","text") for the graph.
  void        noteRequested(const QString &title, const QString &note);

  /// A SCPI client asked to connect/disconnect the meter.
  void        connectRequested(bool on);
  /// An alarm's program with "Disconnect first" takes the port (true) or
  /// has ended and gives it back (false). A recording goes on; the time
  /// without readings is a gap in it.
  void        portReleased(bool released);
  /// SCPI server state as a sentence for the settings page; services()
  /// changed with it.
  void        scpiStatusChanged(const QString &detail);
  /// setDevice() gave another name (renamed in My devices).
  void        deviceNameChanged(const QString &name);

private:
  /// The values exportJob() takes: this meter's other values, those of
  /// the meters that recorded with it, and meta.json's "devices".
  void        recordingSources(QList<int> &extras, QList<RecordingStore::Foreign> &foreign, QJsonArray &devices,
                               const QList<ValueRef> &only = {}) const;
  /// valueMinMaxChanged() with the memory of value @p id as it is.
  void        emitValueMinMax(int id);
  void        responseSLOT(const DmmDecoder::DmmResponse &response);
  /// One value as the views get it: min/max, alarms, SCPI.
  void        publish(const Reading &in);
  void        onAlarmRaised(int index, const Alarm &alarm, double value);
  /// AlarmActions::Hooks::runScript: an approved script, or why not.
  QString     runAlarmScript(const QString &name, const QProcessEnvironment &env);
  void        updateBanner();
  /// The name INSTrument:CATalog? shows: the device's, else the instance id.
  void        updateScpiName();
  void        setupPowerSupply();
  /// What the QTDMM: and CALCulate queries read (ScpiServer::Sources).
  void        installScpiSources();
  void        timerEvent(QTimerEvent *) override;

  MeterConnection                *m_dmm;   ///< null for a node
  PowerSupply                     *m_powerSupply = nullptr; ///< child device output front, if supported
  FunctionGenerator               *m_generator = nullptr;   ///< child, the device's generator, if it has one
  ElectronicLoad                  *m_load = nullptr;        ///< child, the device's electronic load, if it is one
  RelayCard                       *m_relays = nullptr;      ///< child, the device's relay card, if it is one
  QJsonObject                      m_relaySettings;         ///< setRelaySettings()
  DmmDecoder::DMMInfo             m_nodeInfo;
  MeterConnection::LinkState      m_nodeState = MeterConnection::LinkState::Closed;
  QString                         m_nodeError;
  QString                         m_nodeBrief;
  bool                            m_nodeWanted = false;
  AlarmManager       *m_alarms;
  RecordingStore     *m_recorder;
  ReadingAdapter      m_adapter;
  ScpiDevice         *m_scpiDevice;   ///< this meter in the SCPI server
  ServiceHost        *m_host;
  // a SCPI start or (dis)connect checked but not run yet (it runs after the
  // command): the next command's check counts it, so "INIT;INIT" starts once
  bool                m_startPending = false;
  bool                m_followsWindow = false;
  QString             m_saveDir;
  std::function<QList<MeterController *>()> m_recordedWith;
  std::optional<bool> m_connectPending;
  AlarmActions       *m_actions = nullptr;
  QString             m_instanceId = "default";
  QString             m_deviceId;
  QString             m_deviceName;
  QString             m_model;

  MinMaxMemory m_minMax;   ///< min/max of value m_minMaxId, SI, per port
  int         m_minMaxId = 0;
  int         m_valueCount = 0;  ///< setValueCount(), 0 before
  std::array<MinMaxMemory, kMaxValues> m_valueMinMax;   ///< per value id, valueMinMax()
  QString     m_lastUnit;
  Reading     m_lastMain;   ///< lastReading()
  QMap<int, Reading> m_lastReadings;   ///< lastReading(int), by id
  QString     m_baseUnit;
  QMap<int, QString> m_valueUnits;   ///< base unit by value id, valueUnit()
  QMap<int, bool> m_valueOverload;   ///< the last reading of each value was OL
  QMap<int, QString> m_valueFault;   ///< the fault word each value shows now, empty for none
  bool        m_overload = false;
  QColor      m_alertColor;   ///< the colour last sent with alertColorChanged()
  LimitTest   m_limitTest;
  LimitTest::Verdict m_verdict = LimitTest::NoVerdict;
  LimitTest::Count m_limitCount;
  QElapsedTimer m_clock;   ///< the stale check's time base, monotonic
  StaleRule   m_stale;     ///< when the main value is too old to stand for the present
  bool        m_staleShown = false;   ///< what staleChanged() said last
};
