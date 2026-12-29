// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/rigoldggenerator.h"

#include <cmath>

#include "device/scpi/scpi.h"
#include "device/decoders/rigol_dg.h"
#include "device/meterconnection.h"

namespace
{
// The generator's short names of the basic shapes ("SIN"; DG800 "PULSE",
// DG1000Z "PULS": the answer starts with it)
const char *const kShapeNames[] = { "SIN", "SQU", "RAMP", "PULS" };

// Sine, square, ramp, pulse, arbitrary maximum in Hz (libsigrok rigol-dg)
struct Model
{
  const char *prefix;
  std::array<double, 5> fMax;
};
const Model kModels[] = {
  { "DG81", { 10e6, 5e6, 0.2e6, 5e6, 5e6 } },
  { "DG82", { 25e6, 10e6, 0.5e6, 10e6, 10e6 } },
  { "DG83", { 35e6, 10e6, 1e6, 10e6, 10e6 } },
  { "DG952", { 50e6, 15e6, 1.5e6, 15e6, 15e6 } },
  { "DG972", { 70e6, 20e6, 1.5e6, 20e6, 20e6 } },
  { "DG992", { 100e6, 25e6, 2e6, 25e6, 25e6 } },
  { "DG1022Z", { 25e6, 25e6, 0.5e6, 15e6, 10e6 } },
  { "DG1032Z", { 30e6, 25e6, 0.5e6, 15e6, 10e6 } },
  { "DG1062Z", { 60e6, 25e6, 1e6, 25e6, 10e6 } },
};
}   // namespace

RigolDgGenerator::RigolDgGenerator(MeterConnection *connection, const QString &model, QObject *parent)
  : FunctionGenerator(parent), m_connection(connection), m_channels(DecoderRigolDG::channelsOf(model))
{
  // 1 µHz up; 1 mVpp to 10 Vpp into 50 Ω (20 Vpp high-Z), offset within ±5 V (50 Ω)
  m_info.fMin = 1e-6;
  m_info.ampMin = 0.001;
  m_info.ampMax = 10;
  m_info.offsetMax = 5;
  m_info.fDigits = 8;
  const QString upper = model.toUpper();
  for (const Model &m : kModels)
    if (upper.startsWith(QLatin1String(m.prefix)))
      m_info.fMax = m.fMax;
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &RigolDgGenerator::gotAnswer);
  auto follow = [this](MeterConnection::LinkState state)
  { setConnected(state == MeterConnection::LinkState::Connected); };
  connect(connection, &MeterConnection::linkStateChanged, this,
          [follow](MeterConnection::LinkState state, const QString &) { follow(state); });
  follow(connection->linkState());
}

FunctionGenerator::ChannelInfo RigolDgGenerator::channel(int ch) const
{
  ChannelInfo info = m_info;
  info.name = QStringLiteral("CH%1").arg(ch + 1);
  return info;
}

void RigolDgGenerator::send(int ch, const QByteArray &command, const QByteArray &query)
{
  if (!m_connection->queueScpiQuery(query, command))
    failRequest(ch, tr("Not connected"));
}

QByteArray RigolDgGenerator::valueCommand(int ch, Value v) const
{
  const QByteArray source = "SOUR" + QByteArray::number(ch + 1);
  switch (v)
  {
    case Value::Frequency: return source + ":FREQ";
    case Value::Amplitude: return source + ":VOLT";
    case Value::Offset: return source + ":VOLT:OFFS";
    case Value::Duty:
      return source + (state(ch).shape == Shape::Pulse ? ":FUNC:PULS:DCYC" : ":FUNC:SQU:DCYC");
    case Value::Symmetry: return source + ":FUNC:RAMP:SYMM";
  }
  return {};
}

void RigolDgGenerator::sendShape(int ch, Shape shape, const QString &arbitrary)
{
  const QByteArray source = "SOUR" + QByteArray::number(ch + 1);
  const QByteArray name = shape == Shape::Arbitrary ? arbitrary.toLatin1() : QByteArray(kShapeNames[int(shape)]);
  send(ch, source + ":FUNC " + name, source + ":FUNC?");
}

void RigolDgGenerator::sendValue(int ch, Value v, double value)
{
  const int decimals = v == Value::Frequency ? 6 : v == Value::Duty || v == Value::Symmetry ? 1 : 3;
  const QByteArray command = valueCommand(ch, v);
  // with VRMS or DBM set on the generator a bare number would be taken in that
  // unit: 5 Vrms are about 14 Vpp for a sine
  if (v == Value::Amplitude)
    send(ch, command + ":UNIT VPP", command + ":UNIT?");
  send(ch, command + ' ' + QByteArray::number(value, 'f', decimals), command + '?');
}

void RigolDgGenerator::sendOutput(int ch, bool on)
{
  const QByteArray output = "OUTP" + QByteArray::number(ch + 1);
  send(ch, output + (on ? " ON" : " OFF"), output + '?');
}

void RigolDgGenerator::sendOff(int ch, bool dropOthers)
{
  const QByteArray output = "OUTP" + QByteArray::number(ch + 1);
  m_connection->queueScpiOff(output + '?', output + " OFF", dropOthers);
}

void RigolDgGenerator::gotAnswer(const QByteArray &query, const QString &answer)
{
  const QString text = answer.trimmed().remove('"');
  for (int ch = 0; ch < m_channels; ++ch)
  {
    const QByteArray source = "SOUR" + QByteArray::number(ch + 1);
    if (Scpi::sameCommand(query, "OUTP" + QByteArray::number(ch + 1) + '?'))
    {
      if (text.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0 || text == QLatin1String("1"))
        confirmOutput(ch, true);
      else if (text.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0 || text == QLatin1String("0"))
        confirmOutput(ch, false);
      return;
    }
    if (Scpi::sameCommand(query, source + ":FUNC?"))
    {
      if (text.isEmpty() || !text[0].isLetter())
        return;
      for (int s = 0; s < kBasicShapes; ++s)
        if (text.startsWith(QLatin1String(kShapeNames[s]), Qt::CaseInsensitive))
        {
          confirmShape(ch, Shape(s));
          return;
        }
      confirmShape(ch, Shape::Arbitrary, text);
      return;
    }
    if (Scpi::sameCommand(query, source + ":VOLT:UNIT?"))
    {
      m_vpp[size_t(ch)] = text.compare(QLatin1String("VPP"), Qt::CaseInsensitive) == 0;
      return;
    }
    for (int v = 0; v < kValues; ++v)
    {
      const QByteArray command = valueCommand(ch, Value(v));
      // the duty of either shape
      const bool duty = Value(v) == Value::Duty
                        && (Scpi::sameCommand(query, source + ":FUNC:SQU:DCYC?") || Scpi::sameCommand(query, source + ":FUNC:PULS:DCYC?"));
      if (Scpi::sameCommand(query, command + '?') || duty)
      {
        bool ok = false;
        const double value = text.toDouble(&ok);
        if (!ok || !std::isfinite(value))
          return;
        if (Value(v) != Value::Amplitude || m_vpp[size_t(ch)])
          confirmValue(ch, Value(v), value);
        else if (state(ch).setState != SetState::Pending)
          confirmValue(ch, Value(v), kNone);   // Vrms, dBm: unknown as Vpp
        return;
      }
    }
  }
}
