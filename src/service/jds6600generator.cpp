// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/jds6600generator.h"

#include <cmath>

#include "device/meterconnection.h"
#include "service/devicelink.h"

namespace
{
using Jds = DecoderJDS6600;

// the device's codes for sine, square, triangle, pulse
constexpr int kShapeCodes[] = { 0, 1, 3, 2 };
// its other built-in ones, and from 101 the user's
const char *const kOtherShapes[] = { "Partial sine", "CMOS", "DC", "Half wave", "Full wave", "Pos ladder", "Neg ladder",
                                     "Noise", "Exp rise", "Exp decay", "Multi tone", "Sinc", "Lorenz" };
constexpr int kFirstOther = 4;
constexpr int kArbitrary = 100;

constexpr double kOffsetSent = 9.99;   // V, the highest it takes
}   // namespace

Jds6600Generator::Jds6600Generator(MeterConnection *connection, QObject *parent)
  : FunctionGenerator(parent), m_connection(connection)
{
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &Jds6600Generator::gotAnswer);
  new DeviceLink(connection, [this](bool on, bool up)
  {
    if (!on)   // it may have been switched meanwhile
      for (Output &o : m_outputs)
        o.read.reset();
    setConnected(on, up);
  }, 0, this);
}

FunctionGenerator::ChannelInfo Jds6600Generator::channel(int ch) const
{
  ChannelInfo info;
  info.name = QStringLiteral("CH%1").arg(ch + 1);
  info.fMax.fill(qMin(m_fMax, 15e6));
  info.fMax[size_t(Shape::Sine)] = m_fMax;
  info.fMin = 0.01;
  info.ampMin = 0.001;
  info.ampMax = 20;
  info.offsetMax = 10;
  info.fDigits = 10;
  info.offsetDecimals = 2;
  info.symmetry = false;
  return info;
}

void Jds6600Generator::send(int ch, int reg, const QByteArray &value)
{
  m_doubted << reg;
  const QByteArray command = ":w" + QByteArray::number(reg) + '=' + value + '.';
  if (!m_connection->queueScpiQuery(Jds::question(reg), command, kSettleMs))
    failRequest(ch, tr("Not connected"));
}

void Jds6600Generator::sendShape(int ch, Shape shape, const QString &arbitrary)
{
  Q_UNUSED(arbitrary);   // none offered
  if (shape == Shape::Arbitrary)
    return;
  m_shape[size_t(ch)] = kShapeCodes[int(shape)];
  send(ch, Jds::Waveform + ch, QByteArray::number(m_shape[size_t(ch)]));
}

void Jds6600Generator::sendValue(int ch, Value v, double value)
{
  auto whole = [](double n) { return QByteArray::number(n, 'f', 0); };
  switch (v)
  {
    case Value::Frequency: send(ch, Jds::Frequency + ch, whole(value * 100) + ",0"); break;             // centi-hertz
    case Value::Amplitude: send(ch, Jds::Amplitude + ch, whole(value * 1000)); break;                   // mV
    case Value::Offset:    // 10 mV, 0 is -10 V
      send(ch, Jds::Offset + ch, whole((qBound(-kOffsetSent, value, kOffsetSent) + 10) * 100));
      break;
    case Value::Duty:      send(ch, Jds::Duty + ch, whole(value * 10)); break;                          // 0.1 %
    case Value::Symmetry:  break;   // not offered
  }
}

// ---------------------------------------------------------------- outputs

void Jds6600Generator::wantOutput(int ch, bool on)
{
  m_outputs[size_t(ch)].wanted = on;
  m_outputs[size_t(ch)].since.start();
}

std::optional<bool> Jds6600Generator::output(int ch) const
{
  const Output &o = m_outputs[size_t(ch)];
  return o.wanted && !o.since.hasExpired(kOnItsWayMs) ? o.wanted : o.read;
}

void Jds6600Generator::sendOutput(int ch, bool on)
{
  const std::optional<bool> other = output(1 - ch);
  if (!other && on)
  {
    failRequest(ch, tr("The other output is not read yet"));
    return;
  }
  wantOutput(ch, on);
  const QByteArray mine = on ? "1" : "0", others = other.value_or(false) ? "1" : "0";
  send(ch, Jds::Outputs, ch == 0 ? mine + ',' + others : others + ',' + mine);
}

void Jds6600Generator::sendOff(int ch, bool dropOthers)
{
  // all off: one line for both, not two right behind each other
  const bool other = !dropOthers && output(1 - ch).value_or(false);
  wantOutput(ch, false);
  if (dropOthers)
    wantOutput(1 - ch, false);
  m_doubted << Jds::Outputs;
  const QByteArray value = !other ? "0,0" : ch == 0 ? "0,1" : "1,0";
  m_connection->queueScpiOff(Jds::question(Jds::Outputs), ":w20=" + value + '.', dropOthers);
}

// ---------------------------------------------------------------- answers

void Jds6600Generator::askFor(int ch, quint32 what)
{
  if (what & kReadOutput)
    m_connection->queueScpiQuery(Jds::question(Jds::Outputs));
  if (what & kReadShape)
    m_connection->queueScpiQuery(Jds::question(Jds::Waveform + ch));
  if (what & readBit(int(Value::Frequency)))
    m_connection->queueScpiQuery(Jds::question(Jds::Frequency + ch));
  if (what & readBit(int(Value::Amplitude)))
    m_connection->queueScpiQuery(Jds::question(Jds::Amplitude + ch));
  if (what & readBit(int(Value::Offset)))
    m_connection->queueScpiQuery(Jds::question(Jds::Offset + ch));
}

bool Jds6600Generator::counts(int reg, bool agrees)
{
  if (!m_doubted.remove(reg) || agrees)
    return true;
  return !m_connection->queueScpiQuery(Jds::question(reg));
}

void Jds6600Generator::gotOutputs(const Jds::Answer &a)
{
  if (a.values.size() < kChannels)
    return;
  bool agrees = true;
  for (int ch = 0; ch < kChannels; ++ch)
    agrees &= output(ch).value_or(a.values[ch] != 0) == (a.values[ch] != 0);
  if (!counts(Jds::Outputs, agrees))
    return;
  for (int ch = 0; ch < kChannels; ++ch)
  {
    Output &o = m_outputs[size_t(ch)];
    o.read = a.values[ch] != 0;
    if (o.wanted == o.read)
      o.wanted.reset();
    confirmOutput(ch, *o.read);
  }
}

void Jds6600Generator::gotShape(int ch, int code)
{
  if (!counts(Jds::Waveform + ch, code == m_shape[size_t(ch)]))
    return;
  for (int s = 0; s < kBasicShapes; ++s)
    if (code == kShapeCodes[s])
    {
      confirmShape(ch, Shape(s));
      return;
    }
  const int other = code - kFirstOther;
  if (other >= 0 && other < int(std::size(kOtherShapes)))
    confirmShape(ch, Shape::Arbitrary, QString::fromLatin1(kOtherShapes[other]));
  else if (code > kArbitrary)
    confirmShape(ch, Shape::Arbitrary, QStringLiteral("Arb %1").arg(code - kArbitrary));
}

void Jds6600Generator::gotValue(int ch, int reg, Value v, double value)
{
  const double step = v == Value::Frequency ? 0.01 : v == Value::Amplitude ? 0.001 : v == Value::Offset ? 0.01 : 0.1;
  const double set = state(ch).requested[size_t(v)];
  if (std::isfinite(value) && counts(reg, std::abs(value - set) <= 1.01 * step))
    confirmValue(ch, v, value);
}

void Jds6600Generator::gotAnswer(const QByteArray &query, const QString &line)
{
  Q_UNUSED(query);   // the answer names its register
  const std::optional<Jds::Answer> a = Jds::answer(line);
  if (!a)
    return;
  const double value = a->values[0];
  const int second = a->reg % 2 == 0 ? 1 : 0;   // the registers of channel 1 are odd
  switch (a->reg)
  {
    case Jds::Model:
      // "60": its highest frequency in MHz (15 to 60 known)
      if (value >= 1 && value <= 100)
        m_fMax = value * 1e6;
      break;
    case Jds::Outputs:       gotOutputs(*a); break;
    case Jds::Waveform:
    case Jds::Waveform + 1:  gotShape(second, int(value)); break;
    case Jds::Frequency:
    case Jds::Frequency + 1: gotValue(second, a->reg, Value::Frequency, Jds::hertz(*a)); break;
    case Jds::Amplitude:
    case Jds::Amplitude + 1: gotValue(second, a->reg, Value::Amplitude, value / 1000); break;
    case Jds::Offset:
    case Jds::Offset + 1:    gotValue(second, a->reg, Value::Offset, std::round(value - 1000) / 100); break;
    case Jds::Duty:
    case Jds::Duty + 1:      gotValue(second, a->reg, Value::Duty, value / 10); break;
    default: break;
  }
}
