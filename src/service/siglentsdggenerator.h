// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "core/functiongenerator.h"

class MeterConnection;

/// A Siglent SDG function generator (DecoderSiglentSDG's SCPI queue) on the
/// front panel. Every setting is sent with its question and confirmed by
/// the answer, which has all settings of the channel: "C1:BSWV FRQ,1000"
/// then "C1:BASIC_WAVE?". The long name tells this answer from the plan's
/// "C1:BSWV?", which may have been asked before the command and still shows
/// the old value.
///
/// The amplitude's limit follows the shape, the frequency and the load the
/// generator is told (OUTP LOAD): the data sheets' values are for high-Z.
class SiglentSdgGenerator final : public FunctionGenerator
{
  Q_OBJECT
public:
  SiglentSdgGenerator(MeterConnection *connection, const QString &model, QObject *parent = nullptr);

  int channelCount() const override;
  ChannelInfo channel(int ch) const override;

  /// The answer @p answer to @p query, if it is one of the generator's.
  void gotAnswer(const QByteArray &query, const QString &answer);

protected:
  void askFor(int ch, quint32 what) override;
  void sendShape(int ch, Shape shape, const QString &arbitrary) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  /// "C1:" + @p command, then "C1:" + @p query.
  void send(int ch, const QByteArray &command, const QByteArray &query);

  MeterConnection *m_connection;
  QString m_model;
  ChannelInfo m_info;
  std::array<double, kMaxChannels> m_load {};   ///< Ohm, as DecoderSiglentSDG::Output::load
};
