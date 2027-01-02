//======================================================================
// File:		dmm.cpp
// Author:	Matthias Toussaint
// Created:	Tue Apr 10 15:10:29 CEST 2001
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

#include <atomic>
#include <QtGui>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>

#include "device/meterconnection.h"
#include "device/transports/hidserial.h"
#include "device/transports/hidholtek.h"
#include "device/transports/hidrelay.h"
#include "device/relaydecoder.h"
#ifdef QTDMM_WITH_BLE
#include "device/transports/ble.h"
#include "device/transports/blegatt.h"
#endif
#include "device/transports/rfc2217serial.h"
#include "device/transports/sigrok.h"
#include "device/instrument/instrumentdevice.h"
#include "device/instrument/instrumentaddress.h"
#include <QSerialPort>
#include "decoders.h"
#include "device/scpi/decoderscpi.h"
#include "device/scpi/scpidescription.h"
#include "device/decoders/korad.h"
#include "device/decoders/oksupply.h"
#include "device/decoders/owon_spm.h"
#include "device/decoders/devantech.h"
#include "device/decoders/modbusrelay.h"
#include "device/decoders/rdtech.h"

#include <stdio.h>
#include <QTime>
#include <iostream>

#if defined(Q_OS_UNIX) && !defined(Q_OS_MAC)
namespace
{
// Distro-appropriate serial-group fallback, used only when the device file's
// own group can't be determined. Arch/CachyOS use "uucp" instead of Debian's
// "dialout" for serial port access; FreeBSD uses "dialer".
QString distroSuggestedSerialGroup()
{
#ifdef Q_OS_FREEBSD
  return QStringLiteral("dialer");
#endif
  QFile file("/etc/os-release");
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return QStringLiteral("dialout");

  QString id;
  QString idLike;
  while (!file.atEnd())
  {
    const QString line = QString::fromUtf8(file.readLine()).trimmed();
    if (line.startsWith("ID="))
      id = line.mid(3).remove('"');
    else if (line.startsWith("ID_LIKE="))
      idLike = line.mid(8).remove('"');
  }

  if ((id + ' ' + idLike).toLower().contains("arch"))
    return QStringLiteral("uucp");

  return QStringLiteral("dialout");
}

QString serialPermissionHintForDevice(const QString &device)
{
  QFileInfo deviceInfo(device);
  const QString deviceGroup = deviceInfo.group();
  const QString suggestedGroup = !deviceGroup.isEmpty() && deviceGroup != QLatin1String("root")
    ? deviceGroup
    : distroSuggestedSerialGroup();

  QString message = QObject::tr("No permission to access %1.").arg(device);

  if (!suggestedGroup.isEmpty())
  {
    message += QObject::tr("\n\nOn this system the device is typically accessible via group '%1'.")
      .arg(suggestedGroup);
#ifdef Q_OS_FREEBSD
    message += QObject::tr("\nAdd your user with:\n\nsudo pw groupmod %1 -m $USER")
      .arg(suggestedGroup);
#else
    message += QObject::tr("\nAdd your user with:\n\nsudo usermod -aG %1 $USER")
      .arg(suggestedGroup);
#endif
    message += QObject::tr("\n\nThen log out and back in so the new group membership becomes active.");
  }

  return message;
}
}
#endif

MeterConnection::MeterConnection(QObject *parent)
  : QObject(parent),
    m_device(""),
    m_consoleLogging(false),
    m_delayTimer(0),
    m_decoder(nullptr)
{
  m_portHandler  = new Transport(this);
  m_readerThread = new FrameReader(this);

  connect(m_readerThread, &FrameReader::readEvent, this, &MeterConnection::readEventSLOT);

  m_readerThread->start();

}

void MeterConnection::setFormat(FrameFormat::DataFormat format)
{
  initDecoder(format);
  m_readerThread->setFormat(format);
}

bool MeterConnection::isOpen() const
{
  return m_portHandler->isOpen();
}


void MeterConnection::setDevice(const QString &device)
{
  QStringList deviceList = device.split( " " );
  m_portType = Transport::str2portType(deviceList.first());
  // "calc <unit> <formula>": the formula may contain spaces, so keep
  // everything after the type token; the other types take the last token
  // "ble <address> <key>" likewise
  // "hid 0xvvvv:0xpppp <path>": the USB ids find the cable again when the
  // path has changed (HidPath)
  if (m_portType == Transport::PortType::Ble
      || m_portType == Transport::PortType::Hid || m_portType == Transport::PortType::HidHoltek
      || m_portType == Transport::PortType::HidRelay)
    m_device = device.section(' ', 1).trimmed();
  else if (m_portType == Transport::PortType::Instrument)
    m_device = device.trimmed();   // the whole entry: "TCPIP host:port" needs its word (InstrumentAddress)
  else
    m_device = deviceList.last();
}

void MeterConnection::initDecoder( FrameFormat::DataFormat df)
{
  if (m_decoder == nullptr || m_decoder->getType() != df)
  {
    m_decoder = DmmDecoder::getInstance(df);
    if (auto *scpi = qobject_cast<DecoderScpi *>(m_decoder.get()))
    {
      connect(scpi, &DecoderScpi::answerReceived, this, &MeterConnection::scpiAnswer);
      connect(scpi, &DecoderScpi::terminalAnswer, this, &MeterConnection::terminalAnswer);
      connect(scpi, &DecoderScpi::terminalNoAnswer, this, &MeterConnection::terminalNoAnswer);
      connect(scpi, &DecoderScpi::keysChanged, this, &MeterConnection::keysChanged);
      connect(scpi, &DecoderScpi::commandRefused, this, [this](const QByteArray &query, const QString &message)
      {
        Q_EMIT error(tr("The device did not take a command: %1").arg(message));
        Q_EMIT scpiRefused(query, message);
      });
    }
    if (auto *owon = qobject_cast<DecoderOwonSPM *>(m_decoder.get()))
      connect(owon, &DecoderOwonSPM::powerStatus, this, &MeterConnection::powerStatus);
    if (auto *rdtech = qobject_cast<DecoderRDTech *>(m_decoder.get()))
    {
      connect(rdtech, &DecoderRDTech::supplyState, this, [this](double u, double i, bool output, int mode)
      {
        Q_EMIT supplySetpoints(u, i);
        Q_EMIT powerStatus(output, mode);
      });
      connect(rdtech, &DecoderRDTech::writeRefused, this, [this](DecoderRDTech::Setting setting, const QString &why)
      {
        Q_EMIT error(tr("The device did not take a command: %1").arg(why));
        Q_EMIT supplyWriteRefused(int(setting), why);
      });
    }
    if (auto *relays = qobject_cast<RelayDecoder *>(m_decoder.get()))
    {
      connect(relays, &RelayDecoder::relayStates, this, &MeterConnection::relayStates);
      connect(relays, &RelayDecoder::relayRefused, this, &MeterConnection::relayRefused);
      connect(relays, &RelayDecoder::identified, this, &MeterConnection::relayCardIdentified);
    }
    if (auto *korad = qobject_cast<DecoderKorad *>(m_decoder.get()))
    {
      connect(korad, &DecoderKorad::answerReceived, this, &MeterConnection::scpiAnswer);
      connect(korad, &DecoderKorad::powerStatus, this, &MeterConnection::powerStatus);
    }
  }
  m_decoder->setModel(m_dmmInfo.model);
  m_readerThread->setDecoder(m_decoder);   // after the model: a device description has its own interval
  m_decoder->setUnits(m_dmmInfo.units);
  m_modelChecked = false;
  m_otherModels.clear();
}


bool MeterConnection::sendKey(const QString &key)
{
  // between SCPI questions and their answers, not into them
  if (auto *scpi = qobject_cast<DecoderScpi *>(m_decoder.get()))
    return isOpen() && scpi->pressKey(key);
  return sendOnce(m_decoder ? m_decoder->keyRequest(key) : QByteArray(), "key " + key.toUtf8());
}

bool MeterConnection::queueScpiQuery(const QByteArray &query, const QByteArray &before, int settleMs)
{
  if (!m_decoder || !isOpen() || query.isEmpty())
    return false;
  if (auto *scpi = qobject_cast<DecoderScpi *>(m_decoder.get()))
    scpi->queueQuery(query, before, settleMs);
  else if (auto *korad = qobject_cast<DecoderKorad *>(m_decoder.get()))
    korad->queueQuery(query, before);
  else
    return false;
  return true;
}

bool MeterConnection::queueScpiTerminal(const QByteArray &line, quint64 tag)
{
  auto *scpi = qobject_cast<DecoderScpi *>(m_decoder.get());
  if (!scpi || !isOpen())
    return false;
  scpi->queueTerminal(line, tag);
  return true;
}

quint64 MeterConnection::nextScpiTag()
{
  static std::atomic<quint64> tag { 0 };
  return ++tag;
}

bool MeterConnection::hasScpiTerminal() const
{
  return qobject_cast<DecoderScpi *>(m_decoder.get()) != nullptr;
}

bool MeterConnection::queueScpiOff(const QByteArray &query, const QByteArray &command, bool dropCommands)
{
  if (!m_decoder || !isOpen())
    return false;
  if (auto *scpi = qobject_cast<DecoderScpi *>(m_decoder.get()))
    scpi->queueUrgent(query, command, dropCommands);
  else if (auto *korad = qobject_cast<DecoderKorad *>(m_decoder.get()))
    korad->queueUrgent(query, command, dropCommands);
  else
    return false;
  return true;
}

bool MeterConnection::queueSupplyWrite(int setting, double value)
{
  auto *rdtech = qobject_cast<DecoderRDTech *>(m_decoder.get());
  if (!rdtech || !isOpen())
    return false;
  rdtech->queueWrite(DecoderRDTech::Setting(setting), value);
  return true;
}

bool MeterConnection::queueSupplyOff(bool dropWrites)
{
  auto *rdtech = qobject_cast<DecoderRDTech *>(m_decoder.get());
  if (!rdtech || !isOpen())
    return false;
  rdtech->queueOff(dropWrites);
  return true;
}

void MeterConnection::setPassword(const QString &password)
{
  if (auto *relays = qobject_cast<DecoderDevantech *>(m_decoder.get()))
    relays->setPassword(password);
}

void MeterConnection::setModbusAddress(int address)
{
  if (auto *relays = qobject_cast<DecoderModbusRelay *>(m_decoder.get()))
    relays->setAddress(address);
}

QList<int> MeterConnection::relayOutputs() const
{
  const auto *relays = qobject_cast<const RelayDecoder *>(m_decoder.get());
  return relays ? relays->outputBits() : QList<int>();
}

bool MeterConnection::relaysReadBack() const
{
  const auto *relays = qobject_cast<const RelayDecoder *>(m_decoder.get());
  return !relays || relays->readsBack();
}

bool MeterConnection::relaysNeedStart() const
{
  const auto *relays = qobject_cast<const RelayDecoder *>(m_decoder.get());
  return relays && relays->needsStart();
}

void MeterConnection::startRelays(bool poweredOn)
{
  if (auto *relays = qobject_cast<RelayDecoder *>(m_decoder.get()); relays && isOpen())
    relays->start(poweredOn);
}

bool MeterConnection::queueRelay(int bit, bool on)
{
  auto *relays = qobject_cast<RelayDecoder *>(m_decoder.get());
  if (!relays || !isOpen())
    return false;
  relays->queueRelay(bit, on);
  return true;
}

bool MeterConnection::queueRelayOff(int bit, bool dropWrites)
{
  auto *relays = qobject_cast<RelayDecoder *>(m_decoder.get());
  if (!relays || !isOpen())
    return false;
  relays->queueOff(bit, dropWrites);
  return true;
}

bool MeterConnection::sendOnce(const QByteArray &frame, const QByteArray &what)
{
  QIODevice *port = m_portHandler->port();
  if (frame.isEmpty() || !port || !port->isOpen())
    return false;
  if (m_consoleLogging)
    consoleLine(what + ": " + frame.toHex(' '));
#ifdef QTDMM_WITH_BLE
  // a GATT link repeats what is written as its poll: a key goes once
  if (auto *gatt = dynamic_cast<BleGattDevice *>(port))
    return gatt->sendCommand(frame);
#endif
  return port->write(frame) == frame.size();
}

QStringList MeterConnection::keys() const
{
  return m_decoder ? m_decoder->keysOf(m_dmmInfo.model) : QStringList();
}

QList<DmmDecoder::OwnKey> MeterConnection::ownKeys() const
{
  return m_decoder ? m_decoder->ownKeys(m_dmmInfo.model) : QList<DmmDecoder::OwnKey>();
}

bool MeterConnection::open(bool waitForDevice)
{
  m_wanted = true;
  // asked anew: its problem said again
  m_openError.clear();
  if (openPort())
    return true;
  if (!waitForDevice || m_reconnectSeconds <= 0)
  {
    m_wanted = false;
    return false;
  }
  // not there yet: waited for as one that went away
  closePort();
  m_secondsInError = 0;
  setState(LinkState::Error, m_error + "\n" + tr("Retrying every %1 s.").arg(m_reconnectSeconds));
  if (m_delayTimer == 0)
    m_delayTimer = startTimer(1000);
  return false;
}

void MeterConnection::openFailed()
{
  // a retry that fails as the one before says nothing new: the state still
  // says it, the log has it once
  if (m_error == m_openError)
    return;
  m_openError = m_error;
  Q_EMIT error(m_error);
}

bool MeterConnection::startCompanion(QString *error)
{
  return Companion::start(Companion::command(companion(), m_companionCommand), error);
}

void MeterConnection::startCompanionIfAbsent()
{
  if (!m_companionAutostart || m_portType != Transport::PortType::Instrument || !companion().isValid())
    return;
  // only a program on this computer, and only when nothing answers there yet
  const InstrumentAddress address = InstrumentAddress::parse(m_device);
  if (address.kind != InstrumentAddress::Kind::Socket || !Companion::isLocalHost(address.host))
    return;
  if (m_companionStarted.isValid() && m_companionStarted.elapsed() < kCompanionRetryMs)
    return;   // started a moment ago: it takes its time to come up
  if (Companion::listening(address.host, address.port))
    return;
  QString why;
  m_companionStarted.start();
  if (!startCompanion(&why))
  {
    m_companionStarted.invalidate();
    Q_EMIT error(why);
  }
}

bool MeterConnection::openPort()
{
  if (m_decoder && m_decoder->getType() == FrameFormat::ScpiCustom && !ScpiDescription::of(m_dmmInfo.model))
  {
    m_error = tr("No device description for \"%1\" in the folder scpi-devices.").arg(m_dmmInfo.model);
    openFailed();
    return false;
  }

  startCompanionIfAbsent();

  if (!m_portHandler->create(m_dmmInfo, m_portType, m_device))
  {
    const bool bluetooth = m_portType == Transport::PortType::Ble || m_portType == Transport::PortType::BleGatt;
    m_error = bluetooth ? tr("This QtDMM was built without Bluetooth support.")
                        : tr("Error creating port %1.").arg(deviceName());
    openFailed();
    return false;
  }

  const int wait = m_decoder ? m_decoder->portWaitMs() : 0;
  if (auto *instrument = dynamic_cast<InstrumentDevice *>(m_portHandler->port()); instrument && wait > 0)
    instrument->setTimeout(wait);

  if (m_portHandler->port() && !m_portHandler->port()->open(QIODevice::ReadWrite))
  {
    if (m_portType == Transport::PortType::RFC2217 || m_portType == Transport::PortType::ModbusTcp || m_portType == Transport::PortType::RawTcp
        || m_portType == Transport::PortType::HidHoltek || m_portType == Transport::PortType::HidRelay || m_portType == Transport::PortType::Ble || m_portType == Transport::PortType::BleGatt
        || m_portType == Transport::PortType::Hid || m_portType == Transport::PortType::Instrument)
    {
      // the address or key is malformed, the server refused; the device says why
      m_error = m_portHandler->port()->errorString();
      openFailed();
      m_portHandler->close();
      return false;
    }
    switch (m_portHandler->error())
    {
      case QSerialPort::PermissionError:
        m_error = permissionHint();
        // once, not again at each retry
        if (m_error != m_openError)
        {
          // not waited for: the device may be closed while it is open, and a
          // SCPI client that opens it gets its answer
          auto *box = new QMessageBox(QMessageBox::Critical, tr("Missing Permission"), m_error, QMessageBox::Ok);
          box->setAttribute(Qt::WA_DeleteOnClose);
          box->open();
        }
        break;
      case QSerialPort::DeviceNotFoundError:
        m_error = tr("No such device %1.").arg(deviceName());
        break;
      default:
        m_error = tr("Error opening %1.\nDMM connected and switched on?").arg(deviceName());
        break;
    }
    openFailed();
    m_portHandler->close();
    return false;
  }

  if (!m_dmmInfo.externalSetup)
  {
    if (!m_portHandler->init())
    {
      m_error = tr("Error configuring serial port %1.").arg(deviceName());
      openFailed();
      m_portHandler->close();
      return false;
    }
  }
  QIODevice *port = m_portHandler->port();
  // the port devices tell when they are gone: socket closed or refused,
  // USB cable unplugged, sigrok-cli exited, serial device vanished
  if (auto *rfc = dynamic_cast<RFC2217SerialDevice *>(port))
  {
    connect(rfc, &RFC2217SerialDevice::finished, this, [this, rfc] { portLost(rfc, rfc->errorString()); });
    // refused at once (loopback on FreeBSD): finished() came before this
    // connect, and the link would end in Timeout instead of Error
    if (rfc->hasFinished())
      QTimer::singleShot(0, this, [this, rfc = QPointer<RFC2217SerialDevice>(rfc)]
      {
        if (rfc)
          portLost(rfc, rfc->errorString());
      });
  }
  else if (auto *hid = dynamic_cast<HIDSerialDevice *>(port))
    connect(hid, &HIDSerialDevice::finished, this, [this, hid] { portLost(hid, QString()); });
  else if (auto *htk = dynamic_cast<HidHoltekDevice *>(port))
    connect(htk, &HidHoltekDevice::finished, this, [this, htk] { portLost(htk, QString()); });
  else if (auto *relay = dynamic_cast<HidRelayDevice *>(port))
    connect(relay, &HidRelayDevice::finished, this, [this, relay] { portLost(relay, relay->errorString()); });
  else if (auto *tmc = dynamic_cast<InstrumentDevice *>(port))
  {
    tmc->setPolled(true);
    connect(tmc, &InstrumentDevice::finished, this, [this, tmc] { portLost(tmc, tmc->errorString()); });
  }
  else if (auto *sig = dynamic_cast<SigrokDevice *>(port))
    connect(sig, &SigrokDevice::finished, this, [this, sig] { portLost(sig, sig->errorString()); });
#ifdef QTDMM_WITH_BLE
  else if (auto *ble = dynamic_cast<BleAdvertisementDevice *>(port))
    connect(ble, &BleAdvertisementDevice::finished, this, [this, ble](const QString &reason) { portLost(ble, reason); });
  else if (auto *gatt = dynamic_cast<BleGattDevice *>(port))
    connect(gatt, &BleGattDevice::finished, this, [this, gatt](const QString &reason) { portLost(gatt, reason); });
#endif
  else if (auto *serial = dynamic_cast<QSerialPort *>(port))
    connect(serial, &QSerialPort::errorOccurred, this, [this, serial](QSerialPort::SerialPortError e)
    {
      if (e == QSerialPort::ResourceError || e == QSerialPort::DeviceNotFoundError
          || e == QSerialPort::PermissionError || e == QSerialPort::ReadError)
        portLost(serial, serial->errorString());
    });

  m_openError.clear();
  m_readerThread->setHandle(port);
  m_lastFrame.start();
  m_held = false;
  m_hadReading = false;
  m_secondsInError = 0;
  setState(LinkState::Connecting, tr("Connecting ..."));
  timerEvent(0);

  if (m_delayTimer == 0)
    m_delayTimer = startTimer(1000);
  return true;
}

bool MeterConnection::companionStarting() const
{
  return m_companionStarted.isValid() && m_companionStarted.elapsed() < kCompanionRetryMs;
}

void MeterConnection::setState(LinkState state, const QString &inMessage)
{
  // the program open() started is still coming up: that is why nothing answers
  QString message = inMessage;
  if (state == LinkState::Connected)
    m_companionStarted.invalidate();   // up: a later loss is a loss again
  if ((state == LinkState::Error || state == LinkState::Connecting) && companionStarting())
    message = tr("Waiting for %1 to start ...").arg(Companion::displayName(companion()))
              + (inMessage.isEmpty() ? QString() : "\n" + inMessage);
  const bool changed = state != m_state || message != m_error;
  m_state = state;
  m_error = message;
  if (changed)
  {
    Q_EMIT linkStateChanged(state, message);
    Q_EMIT error(message);
  }
}

QString MeterConnection::shortState() const
{
  switch (m_state)
  {
    case LinkState::Closed:     return tr("not connected");
    case LinkState::Connecting: return tr("connecting ...");
    case LinkState::Connected:  return QString();
    case LinkState::Timeout:    return tr("no data");
    case LinkState::Error:      return companionStarting() ? tr("starting program ...") : tr("no connection");
  }
  return QString();
}

QString MeterConnection::timeoutMessage() const
{
  // a HID cable that answers but never carries UART bytes: the meter's
  // serial output is off (UNI-T: the RS232/USB button)
  auto *hid = dynamic_cast<HIDSerialDevice *>(m_portHandler->port());
  if (hid && hid->cableAnswers() && !hid->dataSeen())
    return tr("The USB cable answers, but the meter sends nothing.\n"
              "Switch on the meter's serial output (on UNI-T meters: hold the RS232/USB button).");
  return tr("Timeout on device %1.\nDMM connected and switched on?").arg(deviceName());
}

void MeterConnection::closePort()
{
  m_readerThread->setHandle(nullptr);
  if (m_decoder)
    m_decoder->connectionClosed();
  if (m_portHandler->port() && !m_dmmInfo.externalSetup)
    m_portHandler->close();
}

void MeterConnection::portLost(QIODevice *from, const QString &reason)
{
  // finished() also comes when we close the port ourselves, or late from a
  // port that has already been replaced
  if (!m_wanted || !m_portHandler->port() || from != m_portHandler->port())
    return;
  closePort();
  m_secondsInError = 0;
  QString text = tr("Lost connection to %1.").arg(deviceName());
  if (!reason.isEmpty())
    text += "\n" + reason;
  if (m_reconnectSeconds > 0)
    text += "\n" + tr("Retrying every %1 s.").arg(m_reconnectSeconds);
  setState(LinkState::Error, text);
}

// The device as the status bar may show it: a Bluetooth port string
// carries the encryption key, which stays out of messages.
QString MeterConnection::deviceName() const
{
  if (m_portType == Transport::PortType::Ble)
    return m_device.section(' ', 0, 0);
  if (m_portType == Transport::PortType::Hid || m_portType == Transport::PortType::HidHoltek || m_portType == Transport::PortType::HidRelay)
    return m_device.section(' ', -1);   // the path, without the USB ids
  return m_device;
}

QString MeterConnection::connectedMessage() const
{
  // the way in the status bar, the port in its tooltip (the second line)
  QString way;
  switch (m_portType)
  {
    case Transport::PortType::Ble:
    case Transport::PortType::BleGatt:
      way = tr("Bluetooth");
      break;
    case Transport::PortType::RFC2217:
    case Transport::PortType::ModbusTcp:
    case Transport::PortType::RawTcp:
      way = tr("network");
      break;
    case Transport::PortType::Sigrok:
      way = QStringLiteral("sigrok");
      break;
    case Transport::PortType::Instrument:
    {
      // USB-TMC, or an instrument on the network
      const InstrumentAddress::Kind kind = InstrumentAddress::parse(m_device).kind;
      way = kind == InstrumentAddress::Kind::UsbPath || kind == InstrumentAddress::Kind::UsbIds ? QStringLiteral("USB") : tr("network");
      break;
    }
    case Transport::PortType::Serial:
      if (!m_device.contains(QLatin1String("usb"), Qt::CaseInsensitive) && !m_device.contains(QLatin1String("ACM")))
      {
        way = tr("serial port");
        break;
      }
      [[fallthrough]];
    default:
      way = QStringLiteral("USB");
      break;
  }
  return tr("connected (%1)").arg(way) + '\n' + deviceName();
}

QString MeterConnection::permissionHint() const
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MAC)
  if (m_portType == Transport::PortType::Serial && !m_device.isEmpty())
    return serialPermissionHintForDevice(m_device);
#endif

  return tr("Access denied for %1.").arg(deviceName());
}

void MeterConnection::close()
{
  m_wanted = false;
  if (m_delayTimer > 0)
  {
    killTimer(m_delayTimer);
    m_delayTimer = 0;
  }
  closePort();
  setState(LinkState::Closed, tr("Not connected"));
}

// Once a second: poll request, silence watchdog, reconnect after a loss.
void MeterConnection::timerEvent(QTimerEvent *)
{
  if (!m_wanted)
    return;
  if (!m_portHandler->port())
  {
    // lost: try again every m_reconnectSeconds
    if (m_reconnectSeconds > 0)
      ++m_secondsInError;
    if (m_reconnectSeconds > 0 && m_secondsInError >= m_reconnectSeconds)
    {
      m_secondsInError = 0;
      // openPort() leaves its reason in m_error: the state's message before
      // it, to tell a retry that fails as before (nothing new to say)
      const QString before = m_error;
      if (!openPort())
      {
        const QString text = m_error + "\n" + tr("Retrying every %1 s.").arg(m_reconnectSeconds);
        m_error = before;
        setState(LinkState::Error, text);
      }
    }
    return;
  }
  if (m_decoder && m_decoder->outOfStep())
  {
    portLost(m_portHandler->port(), tr("An answer is missing."));
    m_secondsInError = qMax(0, m_reconnectSeconds - 1);   // the device is there: again at once
    return;
  }
  m_readerThread->startRead();
#ifdef QTDMM_WITH_BLE
  // a Bluetooth GATT link takes seconds to set up after open(); that is not a
  // silent meter yet - the device reports its own failure after 20 s, and the
  // frame timeout counts from the moment it is ready
  auto *gatt = dynamic_cast<BleGattDevice *>(m_portHandler->port());
  if (gatt && !gatt->isReady())
  {
    m_lastFrame.start();
    setState(LinkState::Connecting, tr("Connecting to %1 over Bluetooth ...").arg(deviceName()));
    return;
  }
#endif
  // a meter in HOLD may send nothing until HOLD goes off (OWON CM2100B,
  // dmm-tools fe8fb3a1): the held value stands, the link is fine. The
  // price: a meter that goes away while in HOLD (a BLE one out of range)
  // stays "connected" with its held value until a frame comes again
  // asked less than once a second (a device description): one answer may be missing
  const int interval = m_decoder ? m_decoder->pollInterval() : 0;
  // one that settles first is not silent before its port gives up
  const int settles = m_decoder ? m_decoder->portWaitMs() : 0;
  const int silence = qMax(settles > 0 ? settles + 1000 : 0, interval > 1000 ? qMax(m_timeoutMs, 2 * interval + 1000) : m_timeoutMs);
  if ((m_state == LinkState::Connecting || m_state == LinkState::Connected || m_state == LinkState::Timeout)
      && m_lastFrame.elapsed() > silence && !m_held)
    setState(LinkState::Timeout, timeoutMessage());
}

void MeterConnection::consoleLine(const QByteArray &text) const
{
  std::cout << QTime::currentTime().toString("HH:mm:ss.zzz").toStdString() << ' ' << m_consoleName.toStdString() << ": "
            << text.toStdString() << std::endl;
}

/// Whether the last frame answered a question that gives no reading: a
/// read-back, or a part (VOUT1?, IOUT1? of a Korad or Motech, whose reading
/// comes with the status).
static bool answeredOtherThanReading(DmmDecoder *decoder)
{
  if (auto *korad = qobject_cast<DecoderKorad *>(decoder))
    return korad->lastWasQueuedAnswer();
  if (auto *ok = qobject_cast<DecoderOkSupply *>(decoder))
    return ok->lastWasQueuedAnswer();
  auto *scpi = qobject_cast<DecoderScpi *>(decoder);
  return scpi && scpi->lastWasQueuedAnswer();
}

// A complete frame from the reader: decode it and publish the reading. Frames
// are the heartbeat of the connection; the watchdog in timerEvent() misses them.
void MeterConnection::readEventSLOT(const QByteArray &data, int id, qint64 t, qint64 wall)
{
  if (m_consoleLogging)
    consoleLine(data.toHex(' ').toUpper());
  if (m_decoder == nullptr)
    return;

  m_lastFrame.restart();
  auto r = m_decoder->decode(data, id);
  sendOnce(m_decoder->takeCommand(), "command");
  if (r)
  {
    r->received = t;
    r->receivedWall = wall;
  }
  // a copy of every frame only while a capture window looks
  static const QMetaMethod frameSignal = QMetaMethod::fromSignal(&MeterConnection::frame);
  if (isSignalConnected(frameSignal))
    Q_EMIT frame(data, wall, r);
  // a meter sending another model's frames (a ZOTEK layout): it says once
  // which model to choose (dmm-tools abe0fc8)
  if (r && !m_modelChecked && m_decoder->tellsModel())
  {
    m_modelChecked = true;
    const QStringList models = m_decoder->modelsFromFrame(data);
    if (!models.isEmpty() && !models.contains(m_dmmInfo.name))
      for (const QString &m : models)
        m_otherModels << QString(m).remove(QLatin1String(" *"));
  }
  // the reading before once more (polled faster than the meter measures):
  // nothing new, and no error
  if (!r && m_decoder->repeated())
    return;
  if (r)
  {
    m_held = r->hold;
    m_hadReading = true;
    Q_EMIT response(*r);
    for (const DmmDecoder::DmmChannel &c : r->channels)
      Q_EMIT value(c.dval, c.val, c.unit, c.special, r->range, r->hold, r->showBar, c.id);
    setState(LinkState::Connected, !r->error.isEmpty() ? QString("%1 (%2)").arg(r->error, deviceName())
                                   : !m_otherModels.isEmpty()
                                     ? tr("%1 sends the data of a %2: choose that model in its settings")
                                         .arg(deviceName(), m_otherModels.join(QLatin1String(" / ")))
                                     : connectedMessage());
  }
  else if (m_decoder->getType() == FrameFormat::RawCapture || m_decoder->getType() == FrameFormat::ScpiCapture)
    // no value by design: the bytes are only for the capture window
    setState(LinkState::Connected, tr("Capture only %1").arg(deviceName()));
  else if (answeredOtherThanReading(m_decoder.get()))
  {
    // it is there: a slow device's next reading may be many answers away. The
    // first one after opening is waited for, it tells that this is the device.
    // Of a Korad only its status counts: other bytes do not tell an answer
    // from noise, nor whether the output is on. A Motech: the same, and it has
    // no output to switch
    const auto *korad = qobject_cast<DecoderKorad *>(m_decoder.get());
    const bool back = korad ? korad->toldStatus() : qobject_cast<DecoderScpi *>(m_decoder.get()) != nullptr;
    if (back && m_state == LinkState::Timeout && m_hadReading)
      setState(LinkState::Connected, connectedMessage());
  }
  else
    setState(LinkState::Connected, tr("Error %1").arg(deviceName()));
}

void MeterConnection::setFramesPerReading(int frames)
{
  m_readerThread->setFramesPerReading(frames);
}
