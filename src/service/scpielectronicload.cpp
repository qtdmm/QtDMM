// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpielectronicload.h"

#include <cmath>

#include "device/decoders/scpi_psu.h"
#include "device/meterconnection.h"
#include "service/devicelink.h"

ScpiElectronicLoad::ScpiElectronicLoad(MeterConnection *connection, const ScpiLoad &load, QObject *parent)
  : ElectronicLoad(parent)
  , m_connection(connection)
  , m_load(load)
{
  if (m_load.channelCount() > kMaxChannels)
    m_load.channels.resize(kMaxChannels);
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &ScpiElectronicLoad::gotAnswer);
  connect(connection, &MeterConnection::scpiRefused, this, &ScpiElectronicLoad::gotRefusal);
  connect(connection, &MeterConnection::response, this, &ScpiElectronicLoad::gotReading);
  m_link = new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, DeviceLink::kSupplySettleMs, this);
}

ElectronicLoad::ChannelInfo ScpiElectronicLoad::channel(int ch) const
{
  const ScpiLoad::Channel r = m_load.channels.value(ch);
  ChannelInfo info;
  info.name = r.name;
  // a rating not known keeps the usual one for the display's digits; its
  // mode is not set
  if (r.iMax > 0)
    info.iMax = r.iMax;
  if (r.uMax > 0)
    info.uMax = r.uMax;
  if (r.pMax > 0)
    info.pMax = r.pMax;
  if (r.rMax > 0)
  {
    info.rMin = r.rMin;
    info.rMax = r.rMax;
  }
  info.modes = 0;
  for (Mode m : kAllModes)
    if (m_load.sets(ch, m))
      info.modes |= 1 << int(m);
  return info;
}

const QByteArray &ScpiElectronicLoad::command(Value v) const
{
  if (v == Value::Mode)
    return m_load.mode;
  for (Mode m : kAllModes)
    if (valueOf(m) == v)
      return m_load.setpoints[size_t(m)];
  return m_load.mode;
}

void ScpiElectronicLoad::sendValue(int ch, Value v, double value)
{
  const ChannelInfo info = channel(ch);
  QByteArray argument;
  switch (v)
  {
    case Value::Mode:       argument = m_load.words[size_t(value)]; break;
    case Value::Current:    argument = QByteArray::number(value, 'f', info.iDecimals); break;
    case Value::Voltage:    argument = QByteArray::number(value, 'f', info.uDecimals); break;
    case Value::Resistance: argument = QByteArray::number(value, 'f', info.rDecimals); break;
    case Value::Power:      argument = QByteArray::number(value, 'f', info.pDecimals); break;
  }
  m_link->sent();
  // the command on its channel (1-based), then its question
  const QByteArray &set = command(v);
  const QByteArray line = m_load.onChannel(ch + 1, set + ' ' + argument);
  if (v == Value::Mode && !m_status[size_t(ch)].regulation.isEmpty())
  {
    // back from a list or battery test: both at once, so that it does not run
    // by the mode before in between
    const QByteArray fixed = m_load.onChannel(ch + 1, m_load.regulation + ' ' + m_load.regulationFixed);
    if (!m_connection->queueScpiQuery(m_load.onChannel(ch + 1, ScpiLoad::readBack(m_load.regulation)), fixed + '\n' + line)
        || !m_connection->queueScpiQuery(m_load.onChannel(ch + 1, ScpiLoad::readBack(set)), {}))
      failValue(ch, v, tr("Not connected"));
    return;
  }
  if (!m_connection->queueScpiQuery(m_load.onChannel(ch + 1, ScpiLoad::readBack(set)), line))
    failValue(ch, v, tr("Not connected"));
}

void ScpiElectronicLoad::sendOutput(int ch, bool on)
{
  if (on)
  {
    // on again: what tripped is read anew
    m_status[size_t(ch)].bits = 0;
    showTrip(ch);
  }
  m_link->sent();
  m_connection->queueScpiQuery(m_load.onChannel(ch + 1, m_load.inputQuery),
                               m_load.onChannel(ch + 1, on ? m_load.inputOn : m_load.inputOff));
}

void ScpiElectronicLoad::sendOff(int ch, bool dropOthers)
{
  m_connection->queueScpiOff(m_load.onChannel(ch + 1, m_load.inputQuery), m_load.onChannel(ch + 1, m_load.inputOff), dropOthers);
}

void ScpiElectronicLoad::askFor(int ch, quint32 what)
{
  if (what & kReadOutput)
    m_connection->queueScpiQuery(m_load.onChannel(ch + 1, m_load.inputQuery));
  for (const Value v : kAllValues)
  {
    if (!(what & readBit(int(v))))
      continue;
    // what runs it instead of its mode first
    if (v == Value::Mode && !m_load.regulation.isEmpty())
      m_connection->queueScpiQuery(m_load.onChannel(ch + 1, ScpiLoad::readBack(m_load.regulation)));
    m_connection->queueScpiQuery(m_load.onChannel(ch + 1, ScpiLoad::readBack(command(v))));
  }
}

void ScpiElectronicLoad::gotRefusal(const QByteArray &query, const QString &message)
{
  if (const int ch = m_load.channelAsked(query, ScpiLoad::readBack(m_load.regulation)); ch > 0)
  {
    failValue(ch - 1, Value::Mode, message);
    return;
  }
  for (const Value v : kAllValues)
    if (const int ch = m_load.channelAsked(query, ScpiLoad::readBack(command(v))); ch > 0)
    {
      failValue(ch - 1, v, message);
      return;
    }
}

void ScpiElectronicLoad::gotMode(int ch, const QString &answer)
{
  const QString &regulation = m_status[size_t(ch)].regulation;
  if (const std::optional<Mode> mode = m_load.modeIn(answer); mode && regulation.isEmpty())
  {
    setOtherMode(ch, QString());
    confirmValue(ch, Value::Mode, int(*mode));
  }
  else
    modeUnknown(ch, regulation.isEmpty() ? answer : regulation);
}

void ScpiElectronicLoad::modeUnknown(int ch, const QString &answer)
{
  // a mode chosen on the device that QtDMM does not set (LED, a list
  // running): no mode then, but the device's name for it - no error, the
  // load works as asked on it; not while one QtDMM asked for is under way
  if (state(ch).at(Value::Mode).state == SetState::Pending)
    return;
  setOtherMode(ch, answer.trimmed().left(4).toUpper());
  confirmValue(ch, Value::Mode, kNone);
}

void ScpiElectronicLoad::showTrip(int ch)
{
  setFault(ch, state(ch).output ? QString() : m_load.tripped(m_status[size_t(ch)].bits));
}

void ScpiElectronicLoad::gotAnswer(const QByteArray &query, const QString &answer)
{
  const QString reply = answer.trimmed();
  if (const int ch = m_load.channelAsked(query, m_load.inputQuery); ch > 0)
  {
    if (reply.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0 || reply == QLatin1String("1"))
      confirmOutput(ch - 1, true);
    else if (reply.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0 || reply == QLatin1String("0"))
      confirmOutput(ch - 1, false);
    showTrip(ch - 1);
    return;
  }
  if (const int ch = m_load.channelAsked(query, m_load.statusQuery); ch > 0)
  {
    bool ok = false;
    const double bits = reply.toDouble(&ok);
    if (ok && bits >= 0 && bits < 65536)
      m_status[size_t(ch - 1)].bits = int(bits);
    showTrip(ch - 1);
    return;
  }
  if (const int ch = m_load.channelAsked(query, ScpiLoad::readBack(m_load.regulation)); ch > 0)
  {
    const bool fixed = reply.startsWith(QString::fromLatin1(m_load.regulationFixed), Qt::CaseInsensitive);
    m_status[size_t(ch - 1)].regulation = fixed ? QString() : reply;
    if (!fixed)
      modeUnknown(ch - 1, reply);
    return;
  }
  for (const Value v : kAllValues)
  {
    const int ch = m_load.channelAsked(query, ScpiLoad::readBack(command(v)));
    if (ch <= 0)
      continue;
    bool ok = false;
    const double value = reply.toDouble(&ok);
    if (v == Value::Mode)
      gotMode(ch - 1, reply);
    else if (ok && std::isfinite(value))
      confirmValue(ch - 1, v, value);
    return;
  }
}

void ScpiElectronicLoad::gotReading(const DmmDecoder::DmmResponse &r)
{
  // the decoder's ids: U, I, P of channel 1, then of channel 2 ...
  for (const DmmDecoder::DmmChannel &c : r.channels)
  {
    const int ch = c.id / DecoderScpiPsu::kValuesPerChannel;
    if (c.id < 0 || ch >= channelCount() || c.val.isEmpty())
      continue;
    Measured &m = m_measured[size_t(ch)];
    switch (c.id % DecoderScpiPsu::kValuesPerChannel)
    {
      case 0: m.u = c.dval; break;
      case 1: m.i = c.dval; break;
      default: setMeasured(ch, m.u, m.i, c.dval); break;   // the power comes last
    }
  }
}
