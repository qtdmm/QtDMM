// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <optional>

#include "core/sampletypes.h"
#include "service/scpidevice.h"
#include "service/scpiendpoint.h"

class QTcpServer;
class QTcpSocket;

/// A small SCPI instrument on a raw TCP socket (port 5025 by default), the
/// way bench meters and lxi-tools speak it: one program message per line,
/// commands separated by ';', queries answered in the same order. It turns
/// the meter QtDMM reads into a network instrument, so anything that talks
/// SCPI - lxi-tools, sigrok's scpi-dmm, a Python script - can read a
/// consumer multimeter.
///
/// The server only reports; it never writes to the meter. What it knows of
/// a meter - the readings, whether it is connected, whether the recorder
/// runs - is in its ScpiDevice, which also passes on the requests for the
/// recorder / connection. With several devices (addDevice()) INSTrument
/// chooses the one the commands go to. process() is the whole command
/// interpreter and is public so the test can drive it without sockets.
class ResultTable;
class ScriptService;
class ScpiServer : public QObject
{
  Q_OBJECT
public:
  /// The unit as every answer spells it: plain ASCII, one spelling per
  /// unit whatever the meter's protocol writes - "C", "F", "Ohm" for °C,
  /// °F ("dF") and Ω. Scripts compare against it.
  static QString unit(const QString &baseUnit);
  using Reading = ScpiDevice::Reading;
  using Stats = ScpiDevice::Stats;
  using RecordingState = ScpiDevice::RecordingState;
  using Point = ScpiDevice::Point;
  using AlarmState = ScpiDevice::AlarmState;
  using Sources = ScpiDevice::Sources;

  explicit ScpiServer(QObject *parent = nullptr);
  ~ScpiServer() override;

  /// Listens on @p address:@p port; when the port is taken the next
  /// @p tries ports are tried (several QtDMM instances on one machine).
  /// Returns false when none could be bound; errorString() says why.
  bool start(const QHostAddress &address, quint16 port, int tries = 10);
  void stop();
  bool isListening() const;
  quint16 port() const;
  QHostAddress address() const;
  int clientCount() const { return m_clients.size(); }
  QString errorString() const { return m_error; }

  /// The meters the commands can go to (INSTrument): @p device until it is
  /// removed or destroyed. The first one is chosen at first, and again when
  /// the chosen one goes; without any the server answers as for no meter.
  void addDevice(ScpiDevice *device);
  void removeDevice(ScpiDevice *device);
  /// The meter the commands go to now (INSTrument:SELect).
  ScpiDevice *selectedDevice() const;
  /// The SCPI names of the meters, in their order (INSTrument:CATalog?): the
  /// device's name in upper case, other characters than letters, digits and
  /// '_' as '_', "_2" for the second of a name.
  QStringList instrumentNames() const;
  /// The devices in the order of instrumentNames() (entries may be null).
  QList<QPointer<ScpiDevice>> devices() const { return m_devices; }

  /// One of "My devices" for QTDMM:DEVice:CATalog?.
  struct DeviceEntry
  {
    QString id;
    QString name;
    bool    open = false;   ///< a meter of this process uses it
  };
  /// What QTDMM:DEVice opens and closes the meters with (DeviceSession).
  /// open/close return an empty text or the error "<code>,<text>"; without
  /// them the commands are refused.
  struct DeviceControl
  {
    std::function<QList<DeviceEntry>()> catalog;
    std::function<QString(const QString &id)> open;
    std::function<QString(const QString &id)> close;
  };
  void setDeviceControl(DeviceControl control) { m_deviceControl = std::move(control); }

  /// Largest QTDMM:RECord:DATA? answer, in readings.
  static constexpr int kMaxDataPoints = 10000;

  /// Supplies the screen dump for HCOPy:SDUMp:DATA?: the main window
  /// encoded in @p format ("PNG", "BMP", "JPG"); empty when not possible.
  using ScreenshotSource = std::function<QByteArray(const QByteArray &format)>;
  void setScreenshotSource(ScreenshotSource source) { m_screenshot = std::move(source); }
  /// The web view's link for QTDMM:WEB:URL? (empty while it does not run).
  void setWebViewUrlSource(std::function<QString()> source) { m_webViewUrl = std::move(source); }
  /// Wraps @p data as an IEEE 488.2 definite-length block ("#6123456...").
  static QByteArray block(const QByteArray &data);

  /// Runs one program message (without the terminator) and returns the
  /// response: the query answers joined by ';', with a trailing newline,
  /// or nothing when no command was a query. Errors go to the error
  /// queue (SYST:ERR?).
  QByteArray process(const QByteArray &message);
  /// The interpreter for the other transports (HiSLIP): process() and the
  /// status byte; valid as long as this object lives.
  ScpiEndpoint endpoint();
  /// IEEE 488.2 status byte of @p client: bit 2 (4) while its error queue holds errors.
  quint8 statusByte(quintptr client) const { return m_errors.value(client).isEmpty() ? 0 : 4; }

  /// Whether SOURce and OUTPut may change outputs (the setting "Remote
  /// control may switch outputs", off by default). Off, they are refused
  /// with -203; switching off and QTDMM:OUTPut:ALL:OFF always work.
  void setOutputControl(bool allowed) { m_outputControl = allowed; }
  /// The user's emergency off: until unlockRemote() the clients set and
  /// switch on nothing and start no scripts, whatever the settings say,
  /// alarms switch off only (DeviceSession) and the scripts they start may
  /// switch no outputs (ScriptService::runApproved()). A script the user
  /// starts is not meant.
  void lockRemote();
  void unlockRemote();
  bool remoteLocked() const { return m_remoteLocked; }

  /// @name The scripts' own way in
  /// A second listener on 127.0.0.1, on a free port, for the scripts QtDMM
  /// runs (ScriptService): independent of the server above, which may be off.
  /// Its connections stay when the server above stops.
  bool    startLocal();
  void    stopLocal();
  quint16 localPort() const;
  /// A token for one script (QTDMM_TOKEN): a connection that sends
  /// QTDMM:REMote:TOKen "<token>" may switch outputs when @p outputs, also
  /// with setOutputControl() off. Valid until removeToken().
  /// The emergency off: the scripts that run may switch nothing on any more,
  /// but for the one with the token @p except.
  void revokeOutputs(const QString &except = {});
  /// QtDMM quits: what the clients and scripts switched on goes off (unless
  /// held, QTDMM:REMote:HOLD), and they may switch nothing on any more.
  void releaseOutputs();
  QString addToken(bool outputs);
  void    removeToken(const QString &token);
  /// @}
  /// The emergency off for QTDMM:OUTPut:ALL:OFF (OutputRegistry::allOff());
  /// without it only the selected device's outputs go off.
  void setAllOff(std::function<void()> allOff) { m_allOff = std::move(allOff); }
  /// Whether QTDMM:SCRipt:RUN may start scripts (Scpi/scripts, off by
  /// default); STOP, STATe?, OUTPut? and CATalog? always work.
  void setScriptControl(bool allowed) { m_scriptControl = allowed; }
  /// The scripts for QTDMM:SCRipt (ServiceHost's); null: refused.
  void setScriptService(ScriptService *scripts) { m_scripts = scripts; }
  /// The table for QTDMM:RESult (ServiceHost's); without it those are refused.
  void setResultTable(ResultTable *results) { m_results = results; }

  /// @name Remote control: who switched what on
  /// Commands come from @p client (a transport's id, 0: none) until the
  /// next call; the raw socket, HiSLIP and VXI-11 tell it (ScpiEndpoint).
  void setClient(quintptr client) { m_client = client; }
  /// The client of the command running now; an error found later (a queued
  /// check) goes to its queue with setClient().
  quintptr client() const { return m_client; }
  /// @p client went: the outputs it switched on go off again, unless it
  /// asked to keep them (QTDMM:REMote:HOLD ON).
  void clientGone(quintptr client);
  /// Clients connected now that set or switched an output.
  int  remoteClients() const { return int(m_remote.size()); }
  /// @}

  /// Number of readings considered current: older ones answer as stale.
  static constexpr qint64 kStaleMs = 5000;
  /// How long the outputs of a client that left have to confirm their off.
  static constexpr int kOffConfirmMs = 2500;

  /// Puts an error into the queue (SYST:ERR?); also for what the receiver
  /// of a command refuses (INIT ignored).
  void pushError(int code, const QString &text);

Q_SIGNALS:
  void clientsChanged(int count);
  /// The number of remoteClients() changed.
  void remoteClientsChanged(int count);
  void remoteLockedChanged(bool locked);
  /// The emergency off over SCPI ended @p n scripts.
  void scriptsStopped(int n);
  /// A client went: @p count outputs it had switched on are asked off.
  void remoteOutputsGoing(int count);
  /// They are off, every one of them read back as off. Nobody says so when
  /// one was switched on again, its device was closed or never confirms.
  void remoteOutputsOff(int count);
  /// Not every one of them confirmed it within kOffConfirmMs.
  void remoteOutputsLate();

private:
  struct Command
  {
    QStringList path;     ///< mnemonics, upper case, numeric suffix stripped
    QList<int> suffix;    ///< numeric suffix per mnemonic (1 when absent)
    bool query = false;
    QString args;
  };

  void onNewConnection(QTcpServer *server);
  void onReadyRead(QTcpSocket *socket);
  /// deleteLater(), or after the command when one is running (see m_running)
  void release(QTcpSocket *socket);
  QByteArray handle(const Command &cmd, bool &isQuery);
  QString handleText(const Command &cmd, bool &isQuery);
  QString handleCommon(const Command &cmd, bool &isQuery);
  QString handleReading(const Command &cmd, bool &isQuery);
  QString handleStatus(const Command &cmd, bool &isQuery);
  /// CALCulate:LIMit (34465A), CALCulate:FUNCtion LIMit and CALCulate:STATe
  /// (34410A): the PASS/FAIL limit test.
  QString handleLimit(const Command &cmd, bool &isQuery);
  QString handleSystem(const Command &cmd, bool &isQuery);
  QString handleInstrument(const Command &cmd, bool &isQuery);
  /// SOURce[n]:VOLTage / :CURRent and OUTPut[n]: the selected device's
  /// power supply, channel n.
  QString handleSource(const Command &cmd, bool &isQuery);
  /// QTDMM:ALARm:DEFine[?]: an alarm as JSON, read or set.
  QString defineAlarm(const Command &cmd, bool &isQuery);
  QString handleOutput(const Command &cmd, bool &isQuery);
  /// The current client controls outputs now (counted); @p device's
  /// channel @p ch is on (@p on) or off by its command.
  void remember(QObject *device, int ch, std::optional<bool> on);
  /// @p device's requestOutput() for the current client.
  bool requestOutput(OutputDevice *device, int ch, bool on);
  /// Channel @p ch of the sender was asked on: unless by a client or on
  /// already, it is no client's any more and stays on when one goes.
  void onAsked(int ch);
  /// [SOURce[n]:]FREQuency, FUNCtion, VOLTage[:OFFSet] for a function
  /// generator, and its OUTPut.
  QString handleGenerator(const Command &cmd, bool &isQuery);
  /// [SOURce[n]:]FUNCtion CURRent|VOLTage|RESistance|POWer, the setpoints
  /// CURRent/VOLTage/RESistance/POWer[:LEVel][:IMMediate] and
  /// SOURce[n]:INPut[:STATe] of an electronic load.
  QString handleLoad(const Command &cmd, bool &isQuery);
  /// ROUTe:CLOSe (@1,3), ROUTe:OPEN (@1), ROUTe:OPEN:ALL of a relay card, and
  /// ROUTe:CLOSe? / ROUTe:OPEN? (@1,3).
  QString handleRoute(const Command &cmd, bool &isQuery);
  /// Switches the input or output @p ch of @p device as OUTPut / INPut ask
  /// (@p cmd's ON|OFF, or the state for a query).
  QString switchOutput(const Command &cmd, bool &isQuery, OutputDevice *device, int ch);
  /// -203 for an output an alarm switched off (OutputDevice::heldOffBy()).
  QString refuseHeld(bool &isQuery, const OutputDevice *device, int ch);
  /// -240 for channel @p ch of @p device that takes no command; by whom it is set (EXT).
  QString refuseChannel(bool &isQuery, const OutputDevice *device, int ch);
  /// The channel MEASure:<word>? means: the first of that quantity, else 1.
  int     channelMeasuring(const QString &word) const;
  /// The channel of @p cmd (its largest numeric suffix) within @p count,
  /// 0-based, or -1 with -114 queued.
  int channelOf(const Command &cmd, bool &isQuery, int count);
  /// The supply channel of @p cmd (its last numeric suffix, 1-based), or
  /// -1 with the error queued.
  int supplyChannel(const Command &cmd, bool &isQuery, PowerSupply *&supply);
  /// *OPC?: waits until the channels sent to are read back (or failed, or
  /// the supply's timeout passed); failures go to the error queue.
  void waitForOutputs();
  /// Until the chosen device's setpoints are read (OutputDevice::Reading), at
  /// most kReadingAtMostMs.
  void waitForReading();
  /// The channel (from 0) the first "on" among @p units switches, -1: none.
  static QList<int> onAhead(const QStringList &units);
  /// ScpiEndpoint::messageRuns, also for the raw socket's lines.
  void messageRuns(quintptr client, bool runs);
  /// After a wait: a client that went meanwhile (@p wasLeaving: not before)
  /// and holds nothing switches nothing on any more.
  void leftWhileWaiting(quintptr client, bool wasLeaving);
  /// QTDMM:RECord:SAVE: until the file is written; the error, "<code>,<text>".
  QString saveRecording(const QString &name, bool raw);
  /// *OPC? after QTDMM:OUTPut:ALL:OFF of the same client: until every device
  /// has confirmed it, kAllOffMs at most; error -240 for one that has not.
  void waitForAllOff();
  static constexpr int kAllOffMs = 2500;
  QSet<quintptr> m_askedAllOff;   ///< clients that sent it since their last *OPC?
  /// The meter the commands go to: the chosen one, or an empty stand-in.
  ScpiDevice &dev() const;
  /// ON|OFF|1|0 in @p args; refused (-109 missing, -224 other) as nullopt.
  std::optional<bool> onOff(const QString &args, bool &isQuery);
  /// A refused command: @p code queued, nothing to answer (isQuery false).
  QString refuse(bool &isQuery, int code, const QString &text);
  /// -203 for an output, with the reason: the script's own permission, a local client without token, the setting.
  QString refuseOutputs(bool &isQuery);
  /// False and -100 queued when @p cmd is not a query, resp. is one.
  bool queryOnly(const Command &cmd, bool &isQuery);
  bool commandOnly(const Command &cmd, bool &isQuery);
  static bool matches(const QString &mnemonic, const char *longForm);
  static QString number(double v);
  QString function(const Reading &r) const;
  QString handleResult(const Command &cmd, const QString &leaf, bool &isQuery);
  QString handleScript(const Command &cmd, const QString &leaf, bool &isQuery);
  QString handleQtdmm(const Command &cmd, bool &isQuery);
  QByteArray recordingData(const Command &cmd, bool &isQuery);
  static QString unquote(const QString &arg);
  /// The arguments split at the commas outside quotes, each unquote()d.
  static QStringList quotedArgs(const QString &args);
  /// The channels of a query: its channel list "(@1,3)", "(@1:3)" in the
  /// arguments, else @p suffix (READ2?). Empty with an error queued when the
  /// list is broken (-104) or names a channel the meter has not (-222).
  /// The channels of a list "(@1,3:5)" in @p args, each from 1 to @p count;
  /// empty with the error queued.
  QList<int> channelList(const QString &args, int count);
  QList<int> channels(const Command &cmd, int suffix);

  QTcpServer *m_server;
  QTcpServer *m_local;                   ///< 127.0.0.1 for the scripts QtDMM runs
  QList<QTcpSocket *> m_localClients;
  /// The current command came in on the scripts' way in (m_local).
  bool        fromLocal() const;
  /// The scripts' way in, without the token of a running script: another
  /// program on this computer found the port. @p cmd is not for it.
  bool        strangerOnLocal(const Command &cmd) const;
  QHash<QString, bool> m_tokens;         ///< token -> may switch outputs
  QHash<quintptr, QString> m_tokenOf;    ///< the token a connection sent
  /// SOURce/OUTPut may switch: the settings, or this client's token
  bool outputsAllowed() const;
  QList<QTcpSocket *> m_clients;
  /// A command may spin an event loop (a dialog); a client that goes
  /// meanwhile waits in m_released, deleting its socket there would pull it
  /// from under its own readyRead.
  int m_running = 0;
  QList<QTcpSocket *> m_released;
  /// Clients at a time, each way in on its own; more are dropped.
  static constexpr int kMaxClients = 32;
  QSet<quintptr> m_inMessage;           ///< a message of theirs runs, perhaps waiting (*OPC?)
  QSet<quintptr> m_goneInMessage;       ///< went meanwhile: clientGone() once more at its end
  QSet<quintptr> m_switchesNothingOn;   ///< went while their message waited (R36-06)
  QHash<quintptr, int> m_readingWaitedMs;   ///< waitForReading() in this line so far
  QList<int>  m_onAhead;                ///< onAhead() of the units behind this one
  QSet<quintptr> m_leaving;       ///< disconnected, with lines still to run
  /// @p socket has gone and its lines have run: what it switched on goes off.
  void        clientLeft(QTcpSocket *socket);
  QSet<quintptr> m_saving;      ///< clients whose QTDMM:REC:SAVE is written: their next line waits
  qsizetype m_unitsAfter = 0;   ///< the units of the message after the one that runs
  QSet<QTcpSocket *> m_serving;   ///< onReadyRead() is at their lines now (a command may wait)
  QString m_error;
  QList<QPointer<ScpiDevice>> m_devices;
  int m_selected = 0;                ///< index into m_devices (INSTrument:NSELect - 1); -1: the one chosen was closed
  ScpiDevice *m_none;                ///< answers when there is no meter
  DeviceControl m_deviceControl;
  /// the error queue of each client (m_client), so one does not read another's errors
  QHash<quintptr, QList<QPair<int, QString>>> m_errors;
  ScreenshotSource m_screenshot;
  std::function<QString()> m_webViewUrl;
  QByteArray m_screenshotFormat = "PNG";
  QStringList m_lastPath;
  bool m_outputControl = false;
  bool m_remoteLocked = false;    ///< lockRemote()
  quintptr m_client = 0;
  struct Remote
  {
    bool hold = false;   ///< QTDMM:REMote:HOLD ON: its outputs stay on when it goes
    QList<QPair<QPointer<QObject>, int>> on;   ///< the outputs it switched on (device, channel)
  };
  QHash<quintptr, Remote> m_remote;   ///< by client
  bool m_clientAsks = false;          ///< requestOutput() runs
  void outputsOffOf(quintptr client);
  /// remoteOutputsOff() once @p outputs, asked off, have confirmed it, or
  /// remoteOutputsLate().
  void        tellWhenOff(const QList<std::pair<QPointer<OutputDevice>, int>> &outputs);
  static constexpr int kOffLookMs = 50;
  /// Longer than a device that does not tell them is asked, shorter than the
  /// clients' usual 10 s.
  static constexpr int kReadingAtMostMs = 9000;
  ResultTable *m_results = nullptr;
  ScriptService *m_scripts = nullptr;   ///< ServiceHost's
  bool m_scriptControl = false;   ///< ServiceHost's, outlives this
  std::function<void()> m_allOff;   ///< for the "compound header" rule of ';'
};
