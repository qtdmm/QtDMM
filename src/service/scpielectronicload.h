// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "core/electronicload.h"
#include "device/dmmdecoder.h"
#include "device/scpi/scpiload.h"

class DeviceLink;
class MeterConnection;

/// An SCPI electronic load (DecoderScpiLoad, or one from a device
/// description) with all its channels on the front panel; a ScpiLoad says
/// what it has and how it is told. As with ScpiPowerSupply every setting
/// goes through the decoder's queue with its question behind it and counts
/// only when the load gives it back; the decoder's plan reads input, mode
/// and setpoints now and then (a key pressed on the device).
class ScpiElectronicLoad final : public ElectronicLoad
{
  Q_OBJECT
public:
  ScpiElectronicLoad(MeterConnection *connection, const ScpiLoad &load, QObject *parent = nullptr);

  int channelCount() const override { return m_load.channelCount(); }
  ChannelInfo channel(int ch) const override;
  bool confirmOutputOn() const override { return true; }

  /// The answer @p answer to @p query, if it is one of the load's.
  void gotAnswer(const QByteArray &query, const QString &answer);
  /// The load did not take a command: what it set failed (ERR).
  void gotRefusal(const QByteArray &query, const QString &message);
  /// The measured values of a reading (ids U, I, P per channel).
  void gotReading(const DmmDecoder::DmmResponse &r);

protected:
  void askFor(int ch, quint32 what) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  /// The command that sets @p v, empty when the load has none.
  const QByteArray &command(Value v) const;
  void gotMode(int ch, const QString &answer);
  /// No mode QtDMM knows: @p answer instead.
  void modeUnknown(int ch, const QString &answer);
  /// Why the input is off, from the status bits; nothing while it is on.
  void showTrip(int ch);

  struct Measured
  {
    double u = kNone, i = kNone;
  };
  /// What else the load says of a channel.
  struct Status
  {
    QString regulation;   ///< what runs it instead of its mode ("LIST"); empty: its mode
    int     bits = 0;     ///< ScpiLoad::statusQuery
  };
  MeterConnection *m_connection;
  ScpiLoad m_load;
  DeviceLink *m_link;
  std::array<Measured, kMaxChannels> m_measured {};
  std::array<Status, kMaxChannels> m_status {};
};
