// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>

#include "core/powersupply.h"
#include "device/decoders/scpi_psu.h"

class MeterConnection;

/// A SCPI bench supply (DecoderScpiPsu: Rigol DP700/DP800, Keysight
/// E36300, R&S HMC804x/NGE100/HMP) with all its channels on the front
/// panel. Every setting goes through the decoder's queue with its
/// read-back and is confirmed by the answer only:
/// `:INST:NSEL 2;:SOUR:VOLT 5.000` then `:INST:NSEL 2;:SOUR:VOLT?` - one
/// line each, so the answer names its channel. The decoder's plan reads
/// output, mode and setpoints back now and then (a key pressed on the
/// device). Commands and ratings from libsigrok scpi-pps; no device tried.
class ScpiPowerSupply final : public PowerSupply
{
  Q_OBJECT
public:
  ScpiPowerSupply(MeterConnection *connection, const QString &model, QObject *parent = nullptr);

  int channelCount() const override { return m_channels; }
  ChannelInfo channel(int ch) const override;
  bool confirmOutputOn() const override { return true; }

  /// The answer @p answer to @p query, if it is one of the supply's: the
  /// channel from its INST:NSEL, the setting from the rest.
  void gotAnswer(const QByteArray &query, const QString &answer);
  /// The measured values of a reading (ids U, I, P per channel).
  void gotReading(const DmmDecoder::DmmResponse &r);

protected:
  void sendVoltage(int ch, double u) override;
  void sendCurrent(int ch, double i) override;
  void sendProtection(int ch, Limit which, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  /// @p command with value @p value on channel @p ch (0-based), then its
  /// question; false when not sent
  bool send(int ch, const QByteArray &command, double value, int decimals);
  void followLink(int state);

  static constexpr int kSettleMs = 5000;   ///< no answer this long after a request: no link lost yet
  MeterConnection *m_connection;
  DecoderScpiPsu::Family m_family = DecoderScpiPsu::Family::Rigol;
  DecoderScpiPsu::Commands m_commands;
  DecoderScpiPsu::Rating m_ratings[kMaxChannels] {};
  int m_channels = 1;
  double m_u[kMaxChannels] {}, m_i[kMaxChannels] {};
  QElapsedTimer m_sent;   ///< since the last request
};
