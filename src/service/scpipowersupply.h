// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/powersupply.h"
#include "device/dmmdecoder.h"
#include "device/scpi/scpisupply.h"

class DeviceLink;
class MeterConnection;

/// A SCPI bench supply (DecoderScpiPsu) with all its channels on the front
/// panel; a ScpiSupply says what it has and how it is told. Every setting goes through the decoder's queue with its
/// read-back and is confirmed by the answer only:
/// `:INST:NSEL 2;:SOUR:VOLT 5.000` then `:INST:NSEL 2;:SOUR:VOLT?` - one
/// line each, so the answer names its channel. The decoder's plan reads
/// output, mode and setpoints back now and then (a key pressed on the
/// device). Commands and ratings from libsigrok scpi-pps; no device tried.
class ScpiPowerSupply final : public PowerSupply
{
  Q_OBJECT
public:
  ScpiPowerSupply(MeterConnection *connection, const ScpiSupply &supply, QObject *parent = nullptr);

  int channelCount() const override { return m_supply.channelCount(); }
  ChannelInfo channel(int ch) const override;
  bool confirmOutputOn() const override { return true; }

  /// The answer @p answer to @p query, if it is one of the supply's: the
  /// channel from its INST:NSEL, the setting from the rest.
  void gotAnswer(const QByteArray &query, const QString &answer);
  /// The supply did not take a command: the value it set failed (ERR).
  void gotRefusal(const QByteArray &query, const QString &message);
  /// The measured values of a reading (ids U, I, P per channel).
  void gotReading(const DmmDecoder::DmmResponse &r);

protected:
  void askFor(int ch, quint32 what) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  /// The command that sets @p v, empty when the supply has none.
  const QByteArray &command(Value v) const;

  MeterConnection *m_connection;
  DeviceLink *m_link = nullptr;
  ScpiSupply m_supply;
  double m_u[kMaxChannels] {}, m_i[kMaxChannels] {};
};
