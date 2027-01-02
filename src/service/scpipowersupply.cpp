// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpipowersupply.h"

#include <cmath>

#include "device/decoders/scpi_psu.h"
#include "device/meterconnection.h"
#include "service/devicelink.h"

ScpiPowerSupply::ScpiPowerSupply(MeterConnection *connection, const ScpiSupply &supply, QObject *parent)
  : PowerSupply(parent), m_connection(connection), m_supply(supply)
{
  if (m_supply.channelCount() > kMaxChannels)
    m_supply.channels.resize(kMaxChannels);
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &ScpiPowerSupply::gotAnswer);
  connect(connection, &MeterConnection::scpiRefused, this, &ScpiPowerSupply::gotRefusal);
  connect(connection, &MeterConnection::response, this, &ScpiPowerSupply::gotReading);
  m_link = new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, DeviceLink::kSupplySettleMs, this);
}

PowerSupply::ChannelInfo ScpiPowerSupply::channel(int ch) const
{
  const ScpiSupply::Channel r = m_supply.channels.value(ch);
  ChannelInfo info;
  info.name = r.name;
  info.uMin = r.uMin;
  info.uMax = r.uMax;
  info.iMax = r.iMax;
  info.uDecimals = 3;
  info.iDecimals = 3;
  info.caps = SetVoltage | MeasureCurrent;
  if (!m_supply.current.isEmpty())
    info.caps |= SetCurrent;
  if (!m_supply.mode.isEmpty())
    info.caps |= Regulation;
  if (!m_supply.ovp.isEmpty())
    info.caps |= Protection;
  return info;
}

const QByteArray &ScpiPowerSupply::command(Value v) const
{
  switch (v)
  {
    case Value::Current: return m_supply.current;
    case Value::Ovp:     return m_supply.ovp;
    case Value::Ocp:     return m_supply.ocp;
    case Value::Voltage: break;
  }
  return m_supply.voltage;
}

void ScpiPowerSupply::sendValue(int ch, Value v, double value)
{
  const QByteArray &set = command(v);
  if (set.isEmpty())
  {
    failValue(ch, v, tr("Not supported by this supply"));
    return;
  }
  m_link->sent();
  // the command on its channel (1-based), then its question
  const int n = ch + 1;
  if (ch < 0 || ch >= channelCount()
      || !m_connection->queueScpiQuery(m_supply.onChannel(n, ScpiSupply::readBack(set)),
                                       m_supply.onChannel(n, set + ' ' + QByteArray::number(value, 'f', 3))))
    failValue(ch, v, tr("Not connected"));
}

void ScpiPowerSupply::sendOutput(int ch, bool on)
{
  m_link->sent();
  if (ch < 0 || ch >= channelCount())
    return;
  const int n = ch + 1;
  m_connection->queueScpiQuery(m_supply.onChannel(n, m_supply.outputQuery),
                               m_supply.onChannel(n, on ? m_supply.outputOn : m_supply.outputOff));
}

void ScpiPowerSupply::sendOff(int ch, bool dropOthers)
{
  if (ch < 0 || ch >= channelCount())
    return;
  const int n = ch + 1;
  m_connection->queueScpiOff(m_supply.onChannel(n, m_supply.outputQuery),
                             m_supply.onChannel(n, m_supply.outputOff), dropOthers);
}

void ScpiPowerSupply::askFor(int ch, quint32 what)
{
  if (ch >= channelCount())
    return;
  const int n = ch + 1;
  if (what & kReadOutput)
    m_connection->queueScpiQuery(m_supply.onChannel(n, m_supply.outputQuery));
  for (const Value v : { Value::Voltage, Value::Current })
    if (what & readBit(int(v)))
      m_connection->queueScpiQuery(m_supply.onChannel(n, ScpiSupply::readBack(command(v))));
}

void ScpiPowerSupply::gotRefusal(const QByteArray &query, const QString &message)
{
  for (const Value v : kAllValues)
    if (const int ch = m_supply.channelAsked(query, ScpiSupply::readBack(command(v))); ch > 0)
    {
      failValue(ch - 1, v, message);
      return;
    }
}

void ScpiPowerSupply::gotAnswer(const QByteArray &query, const QString &answer)
{
  const QString reply = answer.trimmed();
  if (const int ch = m_supply.channelAsked(query, m_supply.outputQuery); ch > 0)
  {
    // ON/OFF (Rigol) or 1/0
    if (reply.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0 || reply == QLatin1String("1"))
      confirmOutput(ch - 1, true);
    else if (reply.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0 || reply == QLatin1String("0"))
      confirmOutput(ch - 1, false);
    return;
  }
  if (const int ch = m_supply.channelAsked(query, m_supply.mode); ch > 0)
  {
    // Rigol: CV, CC, UR (unregulated)
    const QString mode = reply.toUpper();
    setMode(ch - 1, mode == QLatin1String("CV") ? Mode::CV : mode == QLatin1String("CC") ? Mode::CC : Mode::None);
    return;
  }
  bool ok = false;
  const double value = reply.toDouble(&ok);
  if (!ok || !std::isfinite(value))
    return;
  for (const Value v : kAllValues)
    if (const int ch = m_supply.channelAsked(query, ScpiSupply::readBack(command(v))); ch > 0)
    {
      confirmValue(ch - 1, v, value);
      return;
    }
}

void ScpiPowerSupply::gotReading(const DmmDecoder::DmmResponse &r)
{
  // the decoder's ids: U, I, P of channel 1, then of channel 2 ...
  for (const DmmDecoder::DmmChannel &c : r.channels)
  {
    const int ch = c.id / DecoderScpiPsu::kValuesPerChannel;
    if (ch < 0 || ch >= channelCount() || c.val.isEmpty())
      continue;
    switch (c.id % DecoderScpiPsu::kValuesPerChannel)
    {
      case 0: m_u[ch] = c.dval; break;
      case 1:
        m_i[ch] = c.dval;
        setMeasured(ch, m_u[ch], m_i[ch], m_u[ch] * m_i[ch]);
        break;
      default: break;
    }
  }
}
