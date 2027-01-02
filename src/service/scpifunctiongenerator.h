// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/functiongenerator.h"
#include "device/scpi/scpigenerator.h"

class MeterConnection;

/// A SCPI function generator (DecoderRigolDG, or one from a device
/// description) on the front panel; a
/// ScpiGenerator says what it has and how it is told. Every setting goes
/// through the decoder's queue with its question ("SOUR1:FREQ 1000.000000"
/// then "SOUR1:FREQ?") and is confirmed by the answer only; the decoder's
/// plan reads the settings back now and then.
///
/// The amplitude is peak to peak: its unit is set before it, and what is
/// read in another unit (set on the device) is no amplitude here.
class ScpiFunctionGenerator final : public FunctionGenerator
{
  Q_OBJECT
public:
  ScpiFunctionGenerator(MeterConnection *connection, const ScpiGenerator &generator, QObject *parent = nullptr);

  int channelCount() const override { return m_generator.channelCount(); }
  ChannelInfo channel(int ch) const override { return m_generator.channels.value(ch); }

  /// The answer @p answer to @p query, if it is one of the generator's.
  void gotAnswer(const QByteArray &query, const QString &answer);
  /// The generator did not take a command: the setting failed (ERR).
  void gotRefusal(const QByteArray &query, const QString &message);

protected:
  void askFor(int ch, quint32 what) override;
  void sendShape(int ch, Shape shape, const QString &arbitrary) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  /// @p command on channel @p ch (from 0), then @p query.
  void send(int ch, const QByteArray &command, const QByteArray &query);
  void gotShape(int ch, const QString &name);

  MeterConnection *m_connection;
  ScpiGenerator m_generator;
  std::array<bool, kMaxChannels> m_vpp { true, true };   ///< the amplitude is read in Vpp
};
