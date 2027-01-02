// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/siglentsdggenerator.h"

#include <cmath>

#include "device/decoders/siglent_sdg.h"
#include "device/meterconnection.h"
#include "service/devicelink.h"

namespace
{
const char *const kShapeNames[] = { "SINE", "SQUARE", "RAMP", "PULSE" };
constexpr double kOutputOhms = 50;

/// The read-back of a setting; the plan asks "C1:BSWV?".
const QByteArray kWaveReadBack = QByteArrayLiteral("BASIC_WAVE?");

QByteArray onChannel(int ch, const QByteArray &command)
{
  return 'C' + QByteArray::number(ch + 1) + ':' + command;
}
}   // namespace

SiglentSdgGenerator::SiglentSdgGenerator(MeterConnection *connection, const QString &model, QObject *parent)
  : FunctionGenerator(parent), m_connection(connection), m_model(model), m_info(DecoderSiglentSDG::channelInfo(model))
{
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &SiglentSdgGenerator::gotAnswer);
  new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, 0, this);
}

int SiglentSdgGenerator::channelCount() const
{
  return DecoderSiglentSDG::kChannels;
}

FunctionGenerator::ChannelInfo SiglentSdgGenerator::channel(int ch) const
{
  ChannelInfo info = m_info;
  info.name = QStringLiteral("CH%1").arg(ch + 1);
  // what reaches the load behind the 50 Ohm output; not known yet: as into 50 Ohm
  const double load = ch >= 0 && ch < kMaxChannels && m_load[size_t(ch)] > 0 ? m_load[size_t(ch)] : kOutputOhms;
  const double part = std::isinf(load) ? 1 : load / (load + kOutputOhms);
  const ChannelState now = state(ch);
  info.ampMax = part * DecoderSiglentSDG::maxAmplitude(m_model, now.shape, now.get(Value::Frequency));
  info.offsetMax *= part;
  return info;
}

void SiglentSdgGenerator::send(int ch, const QByteArray &command, const QByteArray &query)
{
  if (!m_connection->queueScpiQuery(onChannel(ch, query), onChannel(ch, command)))
    failRequest(ch, tr("Not connected"));
}

void SiglentSdgGenerator::sendShape(int ch, Shape shape, const QString &arbitrary)
{
  Q_UNUSED(arbitrary);   // none offered
  if (shape != Shape::Arbitrary)
    send(ch, QByteArrayLiteral("BSWV WVTP,") + kShapeNames[int(shape)], kWaveReadBack);
}

void SiglentSdgGenerator::sendValue(int ch, Value v, double value)
{
  QByteArray key = "FRQ";
  int decimals = 6;
  switch (v)
  {
    case Value::Frequency: break;
    case Value::Amplitude: key = "AMP"; decimals = m_info.ampDecimals; break;
    case Value::Offset: key = "OFST"; decimals = m_info.offsetDecimals; break;
    case Value::Duty: key = "DUTY"; decimals = m_info.percentDecimals; break;
    case Value::Symmetry: key = "SYM"; decimals = m_info.percentDecimals; break;
  }
  send(ch, "BSWV " + key + ',' + QByteArray::number(value, 'f', decimals), kWaveReadBack);
}

void SiglentSdgGenerator::sendOutput(int ch, bool on)
{
  send(ch, on ? "OUTP ON" : "OUTP OFF", "OUTP?");
}

void SiglentSdgGenerator::sendOff(int ch, bool dropOthers)
{
  m_connection->queueScpiOff(onChannel(ch, "OUTP?"), onChannel(ch, "OUTP OFF"), dropOthers);
}

void SiglentSdgGenerator::askFor(int ch, quint32 what)
{
  if (what & kReadOutput)
    m_connection->queueScpiQuery(onChannel(ch, "OUTP?"));
  if (what & ~kReadOutput)   // one answer has them all
    m_connection->queueScpiQuery(onChannel(ch, kWaveReadBack));
}

void SiglentSdgGenerator::gotAnswer(const QByteArray &query, const QString &answer)
{
  if (const auto output = DecoderSiglentSDG::output(answer))
  {
    const int ch = output->channel - 1;
    m_load[size_t(ch)] = output->load;
    confirmOutput(ch, output->on);
    return;
  }
  const auto wave = DecoderSiglentSDG::wave(answer);
  if (!wave)
    return;
  const int ch = wave->channel - 1;
  // the plan's answer may be older than what was just sent
  if (!query.toUpper().contains(kWaveReadBack) && state(ch).setState == SetState::Pending)
    return;
  Shape shape = Shape::Arbitrary;
  for (int s = 0; s < kBasicShapes; ++s)
    if (wave->type == QLatin1String(kShapeNames[s]))
      shape = Shape(s);
  confirmAll(ch, shape, wave->type, { wave->frequency, wave->amplitude, wave->offset, wave->duty, wave->symmetry });
}
