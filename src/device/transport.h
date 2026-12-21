// Copyright (c) 2025 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <QtCore>
#include <QIODevice>

#include "device/dmmdecoder.h"
#include "device/dmmdecoder.h"

/// Owns the QIODevice a meter is talked to through and hides which kind it is.
///
/// The concrete devices live in src/device/transports/: a real serial port
/// (SerialDevice), a USB HID cable (HIDSerialDevice), a Holtek HID sensor
/// (HidHoltekDevice), a USB relay card (HidRelayDevice), a serial port shared
/// over the network (RFC2217SerialDevice), sigrok-cli as a data source
/// (SigrokDevice), Bluetooth LE and an instrument on USB-TMC or the network (InstrumentDevice). MeterConnection only ever sees the QIODevice
/// returned by port().
class Transport : public QObject
{
    Q_OBJECT
public:
    /// The kinds of port; the settings file stores them by name (str2portType()).
    enum class PortType { None, Serial, Hid, HidHoltek, HidRelay, Sigrok, RFC2217, Ble, BleGatt, Instrument, ModbusTcp, RawTcp };

    explicit Transport(QObject *parent = nullptr) : QObject(parent) {}
    /// Closes and deletes the open port at once: at the end of the program
    /// no event loop is left for close()'s deleteLater(), and a port that
    /// lets go of something outside the process when it closes (libusb gives
    /// the instrument back to the usbtmc kernel driver) must do so.
    ~Transport() override;
    /// Creates the device object for @p type (closing any previous one). The
    /// port is not opened yet; call port()->open() and then init().
    bool create(const DmmDecoder::DMMInfo &spec, PortType type, QString device);
    /// Closes and deletes the current device, if any.
    void close();

    /// The current device, or null before create()/after close().
    QIODevice*  port()     const { return m_port;  }
    PortType    portType() const { return m_type; }
    /// Everything that can be connected to, across all port types, in the
    /// form the DMM settings page offers ("/dev/ttyUSB0", "hid:...", ...).
    static QStringList   availablePorts();
    /// Last error of the device as a QSerialPort::SerialPortError; only the
    /// serial device reports errors this way, the others return 0.
    int         error();
    /// Applies the DMMInfo line settings (baud, parity, DTR/RTS) after open().
    bool        init();
    bool        isOpen() const { return m_port != nullptr && m_port->isOpen(); };

    /// "serial", "hid", "hidholtek", "hidrelay", "sigrok", "rfc2217", "modbustcp", "ble", "blegatt", "usbtmc" or "tcpip" (case-insensitive), or a VISA resource name, to PortType.
    static PortType str2portType(const QString str);
private:
    QIODevice *m_port   = nullptr;
    PortType   m_type   = PortType::None;
    QString    m_device;
};
