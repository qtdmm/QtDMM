// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QSet>

#include <array>
#include <optional>

#include "core/functiongenerator.h"
#include "device/decoders/jds6600.h"

class MeterConnection;

/// A Juntek JDS6600 (DecoderJDS6600) on the front panel. A setting is
/// written (":w23=100000,0."), and its register read back once the device
/// had time for its ":ok". The triangle is the ramp, without a symmetry.
/// Commands and scaling from libsigrok juntek-jds6600; no device tried.
///
/// - **One command for both outputs** (":w20=1,0."): the other channel's
///   part is what was asked of it last, as long as that may still be on its
///   way, else what was read. Not read yet: nothing is switched on, and off
///   is off for both.
/// - **An answer older than the setting:** the plan's question and the
///   read-back are the same line. The first answer after a setting that
///   says something else is asked again before it counts.
/// - **Limits:** the highest frequency is the model's, which the device
///   tells (15 MHz until then, and for all but the sine). How far it lowers
///   the amplitude at high frequencies is not documented: the read-back
///   shows it.
class Jds6600Generator final : public FunctionGenerator
{
  Q_OBJECT
public:
  explicit Jds6600Generator(MeterConnection *connection, QObject *parent = nullptr);

  int channelCount() const override { return kChannels; }
  ChannelInfo channel(int ch) const override;

  /// The answer @p line, if it is one of the generator's.
  void gotAnswer(const QByteArray &query, const QString &line);

protected:
  void askFor(int ch, quint32 what) override;
  void sendShape(int ch, Shape shape, const QString &arbitrary) override;
  void sendValue(int ch, Value v, double value) override;
  void sendOutput(int ch, bool on) override;
  void sendOff(int ch, bool dropOthers) override;

private:
  static constexpr int kChannels = 2;
  static constexpr int kSettleMs = 50;        ///< for the ":ok"
  static constexpr int kOnItsWayMs = 3000;    ///< a switch not read back after that did not happen

  void send(int ch, int reg, const QByteArray &value);
  /// Whether an answer that @p agrees with what was set counts now; else
  /// register @p reg is asked again.
  bool counts(int reg, bool agrees);
  void gotOutputs(const DecoderJDS6600::Answer &a);
  void gotShape(int ch, int code);
  void gotValue(int ch, int reg, Value v, double value);
  void wantOutput(int ch, bool on);
  /// What channel @p ch's output is to be in the next command; none: unknown.
  std::optional<bool> output(int ch) const;

  MeterConnection *m_connection;
  double m_fMax = 15e6;
  QSet<int> m_doubted;                        ///< registers set, no answer yet
  struct Output
  {
    std::optional<bool> read, wanted;
    QElapsedTimer       since;                ///< wanted
  };
  std::array<Output, kChannels> m_outputs;
  std::array<int, kChannels> m_shape { -1, -1 };   ///< the code set last
};
