// Copyright (c) 2025 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include "device/transport.h"

#include <utility>
#include "device/transports/serial.h"
#include "device/transports/hidserial.h"
#include "device/transports/hidholtek.h"
#include "device/transports/hidrelay.h"
#include "device/transports/modbustcp.h"
#include "device/transports/rawtcp.h"
#include "device/transports/rfc2217serial.h"
#include "device/transports/sigrok.h"
#include "device/instrument/instrumentdevice.h"
#include "device/transports/usbtmc.h"
#ifdef QTDMM_WITH_BLE
#include "device/transports/ble.h"
#include "device/transports/blegatt.h"
#endif

#include <QSerialPortInfo>

bool Transport::create(const DmmDecoder::DMMInfo &spec, PortType t, QString device)
{
  close();

  switch (t)
  {
    case PortType::Serial: m_port = new SerialDevice(spec, device);      break;
    case PortType::Hid:    m_port = new HIDSerialDevice(spec, device);   break;
    case PortType::HidHoltek: m_port = new HidHoltekDevice(spec, device); break;
    case PortType::HidRelay: m_port = new HidRelayDevice(spec, device); break;
    case PortType::Sigrok: m_port = new SigrokDevice(spec,device);       break;
    case PortType::RFC2217:m_port = new RFC2217SerialDevice(spec,device);break;
    case PortType::ModbusTcp: m_port = new ModbusTcpDevice(spec, device); break;
    case PortType::RawTcp: m_port = new RawTcpDevice(spec, device); break;
    case PortType::Instrument: m_port = new InstrumentDevice(device);     break;
#ifdef QTDMM_WITH_BLE
    case PortType::Ble:    m_port = new BleAdvertisementDevice(spec, device); break;
    case PortType::BleGatt: m_port = new BleGattDevice(spec, device); break;
#endif
    default: return false;
  }

  m_type   = t;
  m_device = device;
  return true;
}

Transport::~Transport()
{
  if (QIODevice *port = std::exchange(m_port, nullptr))
  {
    port->close();
    delete port;
  }
}

void Transport::close()
{
  if (!m_port) return;
  // forget the port before closing it: close() may emit signals whose
  // handlers ask port() and must not see the dying device
  QIODevice *port = m_port;
  m_port   = nullptr;
  m_type   = PortType::None;
  m_device = "";
  port->close();
  port->deleteLater();
}

int Transport::error()
{
  switch (m_type)
  {
    case PortType::Serial: return static_cast<SerialDevice *>(m_port)->error();
    case PortType::Hid:    return 0;
    case PortType::Sigrok: return 0;
    case PortType::RFC2217:return 0;
    default:               return 0;
  }
}

Transport::PortType Transport::str2portType(const QString str)
{
  if (str.toLower() == "serial")  return PortType::Serial;
  if (str.toLower() == "hid")     return PortType::Hid;
  if (str.toLower() == "hidholtek") return PortType::HidHoltek;
  if (str.toLower() == "hidrelay") return PortType::HidRelay;
  if (str.toLower() == "sigrok")  return PortType::Sigrok;
  if (str.toLower() == "rfc2217") return PortType::RFC2217;
  if (str.toLower() == "modbustcp") return PortType::ModbusTcp;
  if (str.toLower() == "tcp")     return PortType::RawTcp;
  if (str.toLower() == "ble")     return PortType::Ble;
  if (str.toLower() == "blegatt") return PortType::BleGatt;
  if (InstrumentAddress::isInstrument(str)) return PortType::Instrument;   // "usbtmc", "tcpip", a VISA name

  return PortType::None;
}

bool Transport::init()
{
  switch (m_type)
  {
    case PortType::Serial: return static_cast<SerialDevice *>(m_port)->init();
    case PortType::Hid:    return true;
    case PortType::Sigrok: return  static_cast<SigrokDevice *>(m_port)->init();
    default:               return true;
  }
}

QStringList Transport::availablePorts()
{
  QStringList portlist;
  SerialDevice::availablePorts(portlist);
  HIDSerialDevice::availablePorts(portlist);
  HidHoltekDevice::availablePorts(portlist);
  HidRelayDevice::availablePorts(portlist);
  UsbTmc::availablePorts(portlist);

  return portlist;
}
