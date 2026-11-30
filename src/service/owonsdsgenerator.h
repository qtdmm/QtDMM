// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/functiongenerator.h"

class MeterConnection;

/// The function generator in an OWON SDS215S, through the oscilloscope's
/// connection (DecoderOwonSDS's SCPI queue). One channel; every setting is
/// sent with its question (":FUNC:FREQ 1000" then ":FUNC:FREQ?") and
/// confirmed by the answer only. The decoder's plan reads the settings back
/// now and then, so a change on the scope's keys shows too.
///
/// Tried on the device (firmware V2.2.0): numbers go plain, a unit after
/// one is ignored (":FUNC:FREQ 1kHz" sets 1 Hz); answers are "SINE->",
/// "2.147484e+03->", "ON->".
class OwonSdsGenerator final : public FunctionGenerator
{
  Q_OBJECT
public:
  explicit OwonSdsGenerator(MeterConnection *connection, QObject *parent = nullptr);

  int channelCount() const override { return 1; }
  ChannelInfo channel(int ch) const override;

  /// The answer @p answer to @p query, if it is one of the generator's.
  void gotAnswer(const QByteArray &query, const QString &answer);

protected:
  void sendShape(int ch, Shape shape, const QString &arbitrary) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;

private:
  void send(const QByteArray &command, const QByteArray &query);
  /// Whether @p value can be a read back @p v of this generator.
  bool possible(Value v, double value) const;

  MeterConnection *m_connection;
};
