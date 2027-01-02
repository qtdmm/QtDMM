//======================================================================
// File:		dmm.h
// Author:	Matthias Toussaint
// Created:	Tue Apr 10 15:10:49 CEST 2001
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

#include <QtCore>
#include <QtSerialPort>

#include "device/framereader.h"
#include "device/frameformat.h"
#include "device/dmmdecoder.h"
#include "device/transport.h"

/// The connection to one multimeter: port, frame reader and decoder.
///
/// InstanceWidget configures it from the settings (setDmmInfo(), setDevice(),
/// setFormat(), ...) and calls open(). From then on every decoded
/// reading arrives through value() and every change of the connection state
/// through linkStateChanged() - and, as a human-readable message, through
/// error(), which the main window shows in its status bar: "Connecting",
/// "Connected", "Timeout", the HID hint, ...
///
/// The state is owned here: a one-second watchdog turns silence into
/// Timeout, a vanished port (USB unplugged, bridge gone, socket refused)
/// into Error, and while the user still wants the connection the port is
/// reopened every few seconds. Internally a Transport owns the QIODevice,
/// a FrameReader cuts the byte stream into frames and the DmmDecoder chosen
/// by the format decodes them.
class MeterConnection : public QObject
{
  Q_OBJECT

public:
  /// Where the connection stands; error() carries the matching text.
  enum class LinkState
  {
    Closed,       ///< no port, the user did not ask for one (or close()d it)
    Connecting,   ///< port open, waiting for the first frame
    Connected,    ///< frames arrive
    Timeout,      ///< port open but silent for longer than timeout()
    Error         ///< the port went away; reopened automatically while wanted
  };
  Q_ENUM(LinkState)

  MeterConnection(QObject *parent);
  /// Port to open: a serial device path, an entry from
  /// Transport::availablePorts() or a host:port for RFC2217.
  void    setDevice(const QString &);
  /// Creates, opens and configures the port and starts reading. On failure
  /// error() carries the reason and false is returned; with
  /// @p waitForDevice it stays wanted and tries again every
  /// setReconnectInterval() seconds, as after a lost connection (a meter
  /// of a workspace, not plugged in yet).
  bool    open(bool waitForDevice = false);
  /// Stops reading and closes the port; emits error("Not connected").
  void    close();
  /// Presses the meter's key @p key once (DmmDecoder::keyRequest()). False
  /// when the meter has no such key, or is not connected (a Bluetooth link
  /// still being set up).
  bool    sendKey(const QString &key);
  /// Queue a SCPI query, optionally preceded by a write, on the normal poll stream.
  bool    queueScpiQuery(const QByteArray &query, const QByteArray &before = {}, int settleMs = 0);
  /// Switches an output off with @p command before all that waits, @p query
  /// reads it back (DecoderScpi::queueUrgent()). False: no port open.
  /// Sends the SCPI terminal's @p line between the decoder's questions
  /// (DecoderScpi::queueTerminal()); false when the decoder speaks no SCPI
  /// or the device is not open. Its answer comes as terminalAnswer().
  bool    queueScpiTerminal(const QByteArray &line, quint64 tag);
  /// Whether the SCPI terminal can talk through this connection.
  bool    hasScpiTerminal() const;
  /// A tag for queueScpiTerminal() no other line has: the terminal and the
  /// capture window may talk through the same device.
  static quint64 nextScpiTag();
  bool    queueScpiOff(const QByteArray &query, const QByteArray &command, bool dropCommands);
  /// A Modbus supply (RDTech): @p setting (DecoderRDTech::Setting) to
  /// @p value before the next poll; false when the decoder is none.
  bool    queueSupplyWrite(int setting, double value);
  /// A Modbus supply's output off at once, as queueScpiOff().
  bool    queueSupplyOff(bool dropWrites);
  /// A relay card's outputs, by bit (RelayDecoder::outputBits()); empty: none.
  QList<int> relayOutputs() const;
  /// A relay card: output @p bit on or off before the next
  /// poll; false when the decoder is none or the port closed.
  bool    queueRelay(int bit, bool on);
  /// RelayDecoder::readsBack(), needsStart() and start().
  bool    relaysReadBack() const;
  bool    relaysNeedStart() const;
  void    startRelays(bool poweredOn);
  /// A relay card's output @p bit off at once, as queueScpiOff().
  bool    queueRelayOff(int bit, bool dropWrites);
  /// The keys the meter has (DmmDecoder::keysOf());
  /// empty for a meter without.
  QStringList keys() const;
  /// The text of those that are this meter's alone (DmmDecoder::ownKeys()).
  QList<DmmDecoder::OwnKey> ownKeys() const;
  void    setName(const QString &name)  {  m_name = name; }
  /// The meter description; passed on to the port device and the reader.
  /// With DMMInfo::externalSetup the port is used as is and left open on
  /// close(), for setups where another tool configures it.
  void    setDmmInfo(const DmmDecoder::DMMInfo &info)  {  m_dmmInfo = info; }
  const DmmDecoder::DMMInfo &dmmInfo() const  {  return m_dmmInfo; }
  /// The last message emitted through error().
  QString errorString() const  { return m_error; }
  LinkState linkState() const { return m_state; }
  /// linkState() in a word or two ("connecting ...", "no data"), for the
  /// sidebar; empty while frames arrive.
  QString shortState() const;
  /// open() called and not close()d: the connection is wanted, even while
  /// it is lost and being reopened.
  bool    isWanted() const { return m_wanted; }
  /// Silence longer than this (ms) is a Timeout; default 3000.
  void    setTimeout(int ms) { m_timeoutMs = ms; }
  int     timeout() const { return m_timeoutMs; }
  /// Seconds between reopen attempts after the port was lost; 0 disables.
  void    setReconnectInterval(int seconds) { m_reconnectSeconds = seconds; }
  /// The companion program of a device that has one (DmmDecoder::companion()):
  /// @p command as typed in the settings (empty: its desktop entry's); with
  /// @p autostart open() starts it when its address on this computer does
  /// not answer, at most every kCompanionRetryMs.
  void    setCompanion(const QString &command, bool autostart)
  {
    m_companionCommand = command;
    m_companionAutostart = autostart;
  }
  /// The password the device asks for (Devantech); after setFormat().
  void    setPassword(const QString &password);
  /// The Modbus address of a relay module, 0: its default; after setFormat().
  void    setModbusAddress(int address);
  /// The decoder's companion program, invalid when the device has none.
  CompanionInfo companion() const { return m_decoder ? m_decoder->companion() : CompanionInfo(); }
  /// Starts the companion program now; false with @p error when it could not.
  bool    startCompanion(QString *error = nullptr);
  static constexpr int kCompanionRetryMs = 30000;
  /// True while the companion program open() started may still be coming up.
  bool    companionStarting() const;
  bool    isOpen() const;
  /// The protocol of the current decoder, Invalid before setFormat().
  FrameFormat::DataFormat format() const { return m_decoder ? m_decoder->getType() : FrameFormat::Invalid; }
  /// Selects the decoder (see DmmDecoder::getInstance()).
  void    setFormat(FrameFormat::DataFormat);
  /// Frames per reading, see FrameReader::setFramesPerReading().
  void    setFramesPerReading(int frames);
  /// --debug: dump every frame as hex to stdout, a line with time and name.
  void    setConsoleLogging(bool on) { m_consoleLogging = on; }
  void    setConsoleName(const QString &name) { m_consoleName = name; }
  /// How the meter is reached (setDevice()).
  Transport::PortType portType() const { return m_portType; }

Q_SIGNALS:
  /// Every frame as it came, before response(): its bytes, when (ms since
  /// the epoch) and what the decoder made of it, none when it did not
  /// understand it. For the capture window (CaptureLog).
  void    frame(const QByteArray &bytes, qint64 wall, const std::optional<DmmDecoder::DmmResponse> &response);
  /// The whole decoded frame, for ReadingAdapter (MeterController); value()
  /// is the same split into its values.
  void    response(const DmmDecoder::DmmResponse &response);
  /// A SCPI query reply (paired to its queued or periodic query).
  void    scpiAnswer(const QByteArray &query, const QString &answer);
  /// The device did not take the command @p query reads back, for the reason
  /// @p message (DecoderScpi::commandRefused()); error() tells it as well.
  void    scpiRefused(const QByteArray &query, const QString &message);
  /// The answer to the SCPI terminal's line @p tag (queueScpiTerminal()).
  void    terminalAnswer(quint64 tag, const QByteArray &answer);
  /// The terminal's line @p tag got no answer, or the connection closed.
  void    terminalNoAnswer(quint64 tag);
  /// keys() changed while connected (another QtDMM's meter).
  void    keysChanged();
  /// OWON power-supply output status and CV/CC/failure mode.
  void    powerStatus(bool output, int mode);
  /// A Modbus supply's setpoints after each read (DecoderRDTech::supplyState()).
  void    supplySetpoints(double voltage, double current);
  /// A Modbus supply refused writing @p setting (DecoderRDTech::Setting).
  void    supplyWriteRefused(int setting, const QString &why);
  /// A relay card's outputs after each read, one bit each (RelayDecoder).
  void    relayStates(quint32 bits, quint32 settled, bool offHeld = false);
  /// A relay card refused to switch output @p bit.
  void    relayRefused(int bit, const QString &why);
  /// A relay card's module info: its id, hardware and firmware version.
  void    relayCardIdentified(const QString &identity);
  /// One value of a decoded reading, once per DmmDecoder::DmmChannel of the
  /// frame; the parameters mirror the channel and the frame's annunciators.
  void    value(double dval, const QString &val, const QString &unit, const QString &special,
                const QString &range, bool hold, bool showBar, int id);
  /// Connection state as a message for the status bar; despite the name
  /// also "Connecting ..." and "Connected".
  void    error(const QString &);
  /// The connection state changed; @p detail is the status bar text.
  void    linkStateChanged(MeterConnection::LinkState state, const QString &detail);

protected:
  void                  initDecoder( FrameFormat::DataFormat df);
  /// Platform-specific advice when the port cannot be opened for lack of
  /// permission (the dialout/dialer group on Unix).
  QString               permissionHint() const;
  /// Status bar text while readings arrive: "connected (USB)", the port on a
  /// second line for the tooltip.
  QString               connectedMessage() const;
  /// Status bar text for a silent port (with the HID hint where it applies).
  QString               timeoutMessage() const;
  /// Sets the state and its message; emits linkStateChanged()/error() on change.
  void                  setState(LinkState state, const QString &message);
  /// Creates and opens the port; the common part of open() and a reconnect.
  bool                  openPort();
  /// m_error of a failed openPort() as error(), unless it is the one of the try before.
  void                  openFailed();
  /// Drops the port without touching m_wanted.
  void                  closePort();
  /// The port device reports that it is gone (socket closed, USB unplugged).
  void                  portLost(QIODevice *from, const QString &reason);
  Transport          *m_portHandler;
  QString               m_device;
  /// m_device without secrets (the Bluetooth key), for messages.
  QString               deviceName() const;
  QString               m_error;
  FrameReader         *m_readerThread;
  LinkState             m_state = LinkState::Closed;
  bool                  m_wanted = false;       ///< open() called and not close()d
  int                   m_timeoutMs = 3000;
  int                   m_reconnectSeconds = 5;
  int                   m_secondsInError = 0;
  QString               m_openError;            ///< the last failed openPort()'s m_error, said once
  QString               m_companionCommand;
  bool                  m_companionAutostart = false;
  QElapsedTimer         m_companionStarted;     ///< since open() last started the companion program
  void                  startCompanionIfAbsent();
  QElapsedTimer         m_lastFrame;            ///< since the last complete frame (or open)
  bool                  m_hadReading = false;   ///< since openPort()
  bool                  m_held = false;         ///< the last reading had HOLD: silence is no timeout
  /// The models whose data the meter sends when its frames name others than
  /// the one it was set up as (DmmDecoder::tellsModel()), checked with the
  /// first frame after initDecoder(); empty: as set up.
  QStringList           m_otherModels;
  bool                  m_modelChecked = false;
  QString               m_name;
  bool                  m_consoleLogging;
  QString               m_consoleName;
  void                  consoleLine(const QByteArray &text) const;
  /// Writes @p frame once (a key, a decoder's command; GATT: not as the poll),
  /// logged as @p what on the console. False when empty or not connected.
  bool                  sendOnce(const QByteArray &frame, const QByteArray &what);
  int                   m_flags;
  int                   m_delayTimer;
  std::shared_ptr<DmmDecoder> m_decoder;
  DmmDecoder::DMMInfo   m_dmmInfo;
  Transport::PortType m_portType = Transport::PortType::None;

  void                  timerEvent(QTimerEvent *) Q_DECL_OVERRIDE;

protected Q_SLOTS:
  void readEventSLOT(const QByteArray &str, int id, qint64 t, qint64 wall);

};

