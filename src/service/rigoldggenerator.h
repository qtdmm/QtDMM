// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/functiongenerator.h"

#include <array>

class MeterConnection;

/// A Rigol DG800/DG900/DG1000Z function generator (DecoderRigolDG's SCPI
/// queue), one or two channels. Every setting is sent with its question
/// ("SOUR1:FREQ 1000.000" then "SOUR1:FREQ?") and confirmed by the answer
/// only; the decoder's plan reads the settings back now and then.
/// The amplitude is peak to peak: its unit is set before it, and what is read
/// in another unit (set on the device) is no amplitude here.
/// Commands and ranges from libsigrok rigol-dg; no device tried here.
class RigolDgGenerator final : public FunctionGenerator
{
  Q_OBJECT
public:
  RigolDgGenerator(MeterConnection *connection, const QString &model, QObject *parent = nullptr);

  int channelCount() const override { return m_channels; }
  ChannelInfo channel(int ch) const override;

  /// The answer @p answer to @p query, if it is one of the generator's.
  void gotAnswer(const QByteArray &query, const QString &answer);

protected:
  void sendShape(int ch, Shape shape, const QString &arbitrary) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  void send(int ch, const QByteArray &command, const QByteArray &query);
  /// "SOUR1:FREQ" for @p v on channel @p ch, by the shape for duty
  QByteArray valueCommand(int ch, Value v) const;

  MeterConnection *m_connection;
  int m_channels = 2;
  std::array<bool, 2> m_vpp { true, true };   ///< the amplitude is read in Vpp
  ChannelInfo m_info;
};
