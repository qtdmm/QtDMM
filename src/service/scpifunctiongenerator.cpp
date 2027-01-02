// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpifunctiongenerator.h"

#include <cmath>

#include "device/meterconnection.h"
#include "service/devicelink.h"

ScpiFunctionGenerator::ScpiFunctionGenerator(MeterConnection *connection, const ScpiGenerator &generator, QObject *parent)
  : FunctionGenerator(parent), m_connection(connection), m_generator(generator)
{
  if (m_generator.channelCount() > kMaxChannels)
    m_generator.channels.resize(kMaxChannels);
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &ScpiFunctionGenerator::gotAnswer);
  connect(connection, &MeterConnection::scpiRefused, this, &ScpiFunctionGenerator::gotRefusal);
  new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, 0, this);
}

void ScpiFunctionGenerator::send(int ch, const QByteArray &command, const QByteArray &query)
{
  if (!m_connection->queueScpiQuery(ScpiGenerator::onChannel(ch + 1, query), ScpiGenerator::onChannel(ch + 1, command)))
    failRequest(ch, tr("Not connected"));
}

void ScpiFunctionGenerator::sendShape(int ch, Shape shape, const QString &arbitrary)
{
  const QByteArray name = shape == Shape::Arbitrary ? arbitrary.toLatin1() : m_generator.shapeNames[size_t(shape)];
  send(ch, m_generator.shape + ' ' + name, ScpiGenerator::readBack(m_generator.shape));
}

void ScpiFunctionGenerator::sendValue(int ch, Value v, double value)
{
  const ChannelInfo info = channel(ch);
  int decimals = 6;   // the frequency: µHz
  if (v == Value::Amplitude)
    decimals = info.ampDecimals;
  else if (v == Value::Offset)
    decimals = info.offsetDecimals;
  else if (v == Value::Duty || v == Value::Symmetry)
    decimals = info.percentDecimals;
  if (v == Value::Amplitude && !m_generator.amplitudeUnit.isEmpty())
    send(ch, m_generator.amplitudeUnit + " VPP", ScpiGenerator::readBack(m_generator.amplitudeUnit));
  const QByteArray &command = m_generator.command(v);
  send(ch, command + ' ' + QByteArray::number(value, 'f', decimals), ScpiGenerator::readBack(command));
}

void ScpiFunctionGenerator::sendOutput(int ch, bool on)
{
  send(ch, on ? m_generator.outputOn : m_generator.outputOff, m_generator.outputQuery);
}

void ScpiFunctionGenerator::sendOff(int ch, bool dropOthers)
{
  m_connection->queueScpiOff(ScpiGenerator::onChannel(ch + 1, m_generator.outputQuery),
                             ScpiGenerator::onChannel(ch + 1, m_generator.outputOff), dropOthers);
}

void ScpiFunctionGenerator::askFor(int ch, quint32 what)
{
  auto read = [this, ch](const QByteArray &query) { m_connection->queueScpiQuery(ScpiGenerator::onChannel(ch + 1, query)); };
  if (what & kReadOutput)
    read(m_generator.outputQuery);
  if (what & kReadShape)
    read(ScpiGenerator::readBack(m_generator.shape));
  if ((what & readBit(int(Value::Amplitude))) && !m_generator.amplitudeUnit.isEmpty())
    read(ScpiGenerator::readBack(m_generator.amplitudeUnit));
  for (const Value v : { Value::Frequency, Value::Amplitude, Value::Offset })
    if (what & readBit(int(v)))
      read(ScpiGenerator::readBack(m_generator.command(v)));
}

void ScpiFunctionGenerator::gotRefusal(const QByteArray &query, const QString &message)
{
  QByteArrayList settings { m_generator.shape, m_generator.amplitudeUnit };
  for (const QByteArray &command : m_generator.values)
    settings << command;
  for (const QByteArray &command : std::as_const(settings))
    if (const int ch = m_generator.channelAsked(query, ScpiGenerator::readBack(command)); ch > 0)
    {
      failRequest(ch - 1, message);
      return;
    }
}

void ScpiFunctionGenerator::gotShape(int ch, const QString &name)
{
  if (name.isEmpty() || !name[0].isLetter())
    return;
  for (size_t s = 0; s < m_generator.shapeNames.size(); ++s)
    if (name.startsWith(QLatin1String(m_generator.shapeNames[s]), Qt::CaseInsensitive))
    {
      confirmShape(ch, Shape(s));
      return;
    }
  confirmShape(ch, Shape::Arbitrary, name);
}

void ScpiFunctionGenerator::gotAnswer(const QByteArray &query, const QString &answer)
{
  const QString text = answer.trimmed().remove('"');
  if (const int ch = m_generator.channelAsked(query, m_generator.outputQuery); ch > 0)
  {
    if (text.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0 || text == QLatin1String("1"))
      confirmOutput(ch - 1, true);
    else if (text.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0 || text == QLatin1String("0"))
      confirmOutput(ch - 1, false);
    return;
  }
  if (const int ch = m_generator.channelAsked(query, ScpiGenerator::readBack(m_generator.shape)); ch > 0)
  {
    gotShape(ch - 1, text);
    return;
  }
  if (const int ch = m_generator.channelAsked(query, ScpiGenerator::readBack(m_generator.amplitudeUnit)); ch > 0)
  {
    m_vpp[size_t(ch - 1)] = ScpiGenerator::isVpp(text);
    return;
  }
  bool ok = false;
  const double value = text.toDouble(&ok);
  if (!ok || !std::isfinite(value))
    return;
  for (int v = 0; v < kValues; ++v)
    if (const int ch = m_generator.channelAsked(query, ScpiGenerator::readBack(m_generator.command(Value(v)))); ch > 0)
    {
      if (Value(v) != Value::Amplitude || m_vpp[size_t(ch - 1)])
        confirmValue(ch - 1, Value(v), value);
      else if (state(ch - 1).setState != SetState::Pending)
        confirmValue(ch - 1, Value(v), kNone);   // Vrms, dBm: unknown as Vpp
      return;
    }
}
