// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/powersupply.h"
#include "device/dmmdecoder.h"

class DeviceLink;
class MeterConnection;

/// An RDTech DPS/DPH or RD60xx supply (DecoderRDTech) on the front panel:
/// one channel; voltage, current limit and output are Modbus register
/// writes through the decoder's queue. Every setting is confirmed by the
/// registers read back in the next poll, never by the write itself; an
/// error answer fails it. CV/CC and the output come with each read, a
/// tripped OVP/OCP as the reading's error.
class RdtechPowerSupply final : public PowerSupply
{
  Q_OBJECT
public:
  RdtechPowerSupply(MeterConnection *connection, const QString &model, QObject *parent = nullptr);

  int channelCount() const override { return 1; }
  ChannelInfo channel(int ch) const override;
  bool confirmOutputOn() const override { return true; }

  /// The setpoints read back: confirms what waits for them.
  void gotSetpoints(double voltage, double current);
  /// The output and the regulation read back (1 CV, 2 CC).
  void gotStatus(bool output, int mode);
  /// The measured values of a reading (ids U, I, P).
  void gotReading(const DmmDecoder::DmmResponse &r);

protected:
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  MeterConnection *m_connection;
  DeviceLink *m_link = nullptr;
  double m_voltageMax = 30;
  double m_currentMax = 5;
  int m_voltageDecimals = 2;
  int m_currentDecimals = 3;
};
