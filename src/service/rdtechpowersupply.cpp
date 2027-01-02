// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/rdtechpowersupply.h"

#include "device/decoders/rdtech.h"
#include "device/meterconnection.h"
#include "service/devicelink.h"

RdtechPowerSupply::RdtechPowerSupply(MeterConnection *connection, const QString &model, QObject *parent)
  : PowerSupply(parent), m_connection(connection)
{
  DecoderRDTech::ranges(model, m_voltageMax, m_currentMax);
  DecoderRDTech::decimals(model, m_voltageDecimals, m_currentDecimals);
  channelsChanged();
  connect(connection, &MeterConnection::supplySetpoints, this, &RdtechPowerSupply::gotSetpoints);
  connect(connection, &MeterConnection::powerStatus, this, &RdtechPowerSupply::gotStatus);
  connect(connection, &MeterConnection::response, this, &RdtechPowerSupply::gotReading);
  connect(connection, &MeterConnection::supplyWriteRefused, this, [this](int setting, const QString &why)
  {
    switch (DecoderRDTech::Setting(setting))
    {
      case DecoderRDTech::Setting::Voltage: failValue(0, Value::Voltage, why); break;
      case DecoderRDTech::Setting::Current: failValue(0, Value::Current, why); break;
      case DecoderRDTech::Setting::Output: break;   // the read-back keeps the LED true
    }
  });
  m_link = new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, DeviceLink::kSupplySettleMs, this);
}

PowerSupply::ChannelInfo RdtechPowerSupply::channel(int ch) const
{
  Q_UNUSED(ch);
  ChannelInfo info;
  info.name = QStringLiteral("CH1");
  info.uMin = 0;
  info.uMax = m_voltageMax;
  info.iMax = m_currentMax;
  info.uDecimals = m_voltageDecimals;
  info.iDecimals = m_currentDecimals;
  info.caps = SetVoltage | SetCurrent | MeasureCurrent | Regulation;
  return info;
}

void RdtechPowerSupply::sendValue(int ch, Value v, double value)
{
  m_link->sent();
  const auto setting = v == Value::Current ? DecoderRDTech::Setting::Current : DecoderRDTech::Setting::Voltage;
  if (ch != 0 || (v != Value::Voltage && v != Value::Current)
      || !m_connection->queueSupplyWrite(int(setting), value))
    failValue(ch, v, tr("Not connected"));
}

void RdtechPowerSupply::sendOutput(int ch, bool on)
{
  m_link->sent();
  if (ch == 0)
    m_connection->queueSupplyWrite(int(DecoderRDTech::Setting::Output), on ? 1 : 0);
}

void RdtechPowerSupply::sendOff(int ch, bool dropOthers)
{
  if (ch == 0)
    m_connection->queueSupplyOff(dropOthers);
}

void RdtechPowerSupply::gotSetpoints(double voltage, double current)
{
  confirmValue(0, Value::Voltage, voltage);
  confirmValue(0, Value::Current, current);
}

void RdtechPowerSupply::gotStatus(bool output, int mode)
{
  confirmOutput(0, output);
  setMode(0, !output ? Mode::None : mode == 2 ? Mode::CC : Mode::CV);
}

void RdtechPowerSupply::gotReading(const DmmDecoder::DmmResponse &r)
{
  double u = kNone, i = kNone, p = kNone;
  for (const auto &c : r.channels)
  {
    if (c.id == DecoderRDTech::Voltage)
      u = c.dval;
    else if (c.id == DecoderRDTech::Current)
      i = c.dval;
    else if (c.id == DecoderRDTech::Power)
      p = c.dval;
  }
  setMeasured(0, u, i, p);
  setFault(0, r.error);   // OVP, OCP: until it clears
}
