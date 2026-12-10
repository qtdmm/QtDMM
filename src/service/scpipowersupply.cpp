// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scpipowersupply.h"

#include <QRegularExpression>
#include <QTimer>

#include <cmath>

#include "device/scpi/scpi.h"
#include "device/meterconnection.h"

ScpiPowerSupply::ScpiPowerSupply(MeterConnection *connection, const QString &model, QObject *parent)
  : PowerSupply(parent), m_connection(connection)
{
  if (const DecoderScpiPsu::Profile *p = DecoderScpiPsu::profileOf(model))
  {
    m_family = p->family;
    m_channels = qBound(1, p->channels, int(kMaxChannels));
    for (int ch = 0; ch < m_channels; ++ch)
      m_ratings[ch] = p->ratings[ch];
  }
  m_commands = DecoderScpiPsu::commands(m_family);
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &ScpiPowerSupply::gotAnswer);
  connect(connection, &MeterConnection::response, this, &ScpiPowerSupply::gotReading);
  connect(connection, &MeterConnection::linkStateChanged, this,
          [this](MeterConnection::LinkState state, const QString &) { followLink(int(state)); });
  followLink(int(connection->linkState()));
}

PowerSupply::ChannelInfo ScpiPowerSupply::channel(int ch) const
{
  const DecoderScpiPsu::Rating &r = m_ratings[qBound(0, ch, kMaxChannels - 1)];
  ChannelInfo info;
  info.name = QStringLiteral("CH%1").arg(ch + 1);
  info.uMin = r.uMin;
  info.uMax = r.uMax;
  info.iMax = r.iMax;
  info.uDecimals = 3;
  info.iDecimals = 3;
  info.caps = SetVoltage | SetCurrent | MeasureCurrent;
  if (!m_commands.mode.isEmpty())
    info.caps |= Regulation;
  if (!m_commands.ovp.isEmpty())
    info.caps |= Protection;
  return info;
}

bool ScpiPowerSupply::send(int ch, const QByteArray &command, double value, int decimals)
{
  m_sent.start();
  if (ch < 0 || ch >= m_channels || command.isEmpty())
    return false;
  const int n = ch + 1;
  return m_connection->queueScpiQuery(DecoderScpiPsu::onChannel(m_family, m_channels, n, command + '?'),
                                      DecoderScpiPsu::onChannel(m_family, m_channels, n,
                                                                command + ' ' + QByteArray::number(value, 'f', decimals)));
}

void ScpiPowerSupply::sendVoltage(int ch, double u)
{
  if (!send(ch, m_commands.voltage, u, 3))
    failVoltage(ch, tr("Not connected"));
}

void ScpiPowerSupply::sendCurrent(int ch, double i)
{
  if (!send(ch, m_commands.current, i, 3))
    failCurrent(ch, tr("Not connected"));
}

void ScpiPowerSupply::sendProtection(int ch, Limit which, double value)
{
  const QByteArray &command = which == Limit::Ovp ? m_commands.ovp : m_commands.ocp;
  if (command.isEmpty())
    failProtection(ch, tr("Not supported by this supply"));
  else if (!send(ch, command, value, 3))
    failProtection(ch, tr("Not connected"));
}

void ScpiPowerSupply::sendOutput(int ch, bool on)
{
  m_sent.start();
  if (ch < 0 || ch >= m_channels)
    return;
  const int n = ch + 1;
  m_connection->queueScpiQuery(DecoderScpiPsu::onChannel(m_family, m_channels, n, m_commands.outputQuery),
                               DecoderScpiPsu::onChannel(m_family, m_channels, n, on ? m_commands.outputOn : m_commands.outputOff));
}

void ScpiPowerSupply::sendOff(int ch, bool dropOthers)
{
  if (ch < 0 || ch >= m_channels)
    return;
  const int n = ch + 1;
  m_connection->queueScpiOff(DecoderScpiPsu::onChannel(m_family, m_channels, n, m_commands.outputQuery),
                             DecoderScpiPsu::onChannel(m_family, m_channels, n, m_commands.outputOff), dropOthers);
}

void ScpiPowerSupply::gotAnswer(const QByteArray &query, const QString &answer)
{
  // ":INST:NSEL 2;:SOUR:VOLT?" -> channel 1 (0-based), "SOUR:VOLT?"
  static const QRegularExpression selected(QStringLiteral("^:?INST:NSEL (\\d);:(.+)$"), QRegularExpression::CaseInsensitiveOption);
  QString rest = QString::fromLatin1(query).trimmed();
  int ch = 0;
  if (const QRegularExpressionMatch m = selected.match(rest); m.hasMatch())
  {
    ch = m.captured(1).toInt() - 1;
    rest = m.captured(2);
  }
  if (ch < 0 || ch >= m_channels)
    return;
  // one channel: the command as it went, ":SOUR:VOLT?" (Rigol DP711)
  const QByteArray asked = rest.toLatin1();
  auto is = [&asked](const QByteArray &command) { return Scpi::sameCommand(asked, command); };
  const QString reply = answer.trimmed();
  if (is(m_commands.outputQuery))
  {
    // ON/OFF (Rigol) or 1/0
    if (reply.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0 || reply == QLatin1String("1"))
      confirmOutput(ch, true);
    else if (reply.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0 || reply == QLatin1String("0"))
      confirmOutput(ch, false);
    return;
  }
  if (is(m_commands.mode))
  {
    // Rigol: CV, CC, UR (unregulated)
    const QString mode = reply.toUpper();
    setMode(ch, mode == QLatin1String("CV") ? Mode::CV : mode == QLatin1String("CC") ? Mode::CC : Mode::None);
    return;
  }
  bool ok = false;
  const double value = reply.toDouble(&ok);
  if (!ok || !std::isfinite(value))
    return;
  if (is(m_commands.voltage + '?'))
    confirmVoltage(ch, value);
  else if (is(m_commands.current + '?'))
    confirmCurrent(ch, value);
  else if (is(m_commands.ovp + '?'))
    confirmProtection(ch, Limit::Ovp, value);
  else if (is(m_commands.ocp + '?'))
    confirmProtection(ch, Limit::Ocp, value);
}

void ScpiPowerSupply::gotReading(const DmmDecoder::DmmResponse &r)
{
  // the decoder's ids: U, I, P of channel 1, then of channel 2 ...
  for (const DmmDecoder::DmmChannel &c : r.channels)
  {
    const int ch = c.id / DecoderScpiPsu::kValuesPerChannel;
    if (ch < 0 || ch >= m_channels || c.val.isEmpty())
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

void ScpiPowerSupply::followLink(int state)
{
  // while a supply settles on a new setpoint it may not answer: a timeout
  // then is no lost link, the front stays live (as PolledPowerSupply)
  const auto link = MeterConnection::LinkState(state);
  const bool settling = link == MeterConnection::LinkState::Timeout && m_sent.isValid() && m_sent.elapsed() < kSettleMs;
  // the link says only when it changes: looked again once the time is over (R26-14)
  if (settling)
    QTimer::singleShot(int(kSettleMs - m_sent.elapsed()) + 50, this, [this] { followLink(int(m_connection->linkState())); });
  setConnected(link == MeterConnection::LinkState::Connected || settling);
}
