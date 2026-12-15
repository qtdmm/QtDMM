// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include "device/scpi/decoderscpi.h"

/// A bench supply that speaks SCPI, as data: its output channels with what
/// they can set, and its commands. DecoderScpiPsu asks by it (plan()),
/// ScpiPowerSupply sets by it; neither knows a model.
///
/// With more than one channel a command goes out in one line with the
/// channel's choice before it (onChannel()), so the question that is the
/// read-back names its channel: ":INST:NSEL 2;:SOUR:VOLT?" (channelOf()).
struct ScpiSupply
{
  /// What an output channel can set.
  struct Channel
  {
    QString name;                ///< "CH1"
    double  uMin = 0, uMax = 0;  ///< V; a negative channel goes below 0
    double  iMax = 0;            ///< A
  };

  QList<Channel> channels;                    ///< at least one
  QByteArray select;                          ///< chooses a channel, "INST:NSEL {ch}"; unused with one
  QByteArray measureVoltage, measureCurrent;  ///< questions
  QByteArray voltage, current;                ///< setpoints, without the value; "?" reads back
  QByteArray ovp, ocp;                        ///< thresholds, the same; empty: none
  QByteArray outputQuery, outputOn, outputOff;
  QByteArray mode;                            ///< CV/CC question; empty: none
  bool       errors = false;                  ///< it knows SYST:ERR?

  int channelCount() const { return int(channels.size()); }
  /// @p command for channel @p ch (from 1): as it is with one channel, else
  /// ":INST:NSEL 2;:VOLT 5.000".
  QByteArray onChannel(int ch, const QByteArray &command) const;
  /// The other way: the channel (from 1) that @p query is for and the
  /// question itself in @p asked; 1 and the whole without a channel's choice.
  int channelOf(const QByteArray &query, QByteArray *asked) const;

  /// The first steps of plan(): the measurements.
  enum Step { MeasureVoltage = 0, MeasureCurrent = 1 };
  /// The questions: voltage and current of every channel each round; output
  /// and mode every 4th, the setpoints every 8th.
  QList<DecoderScpi::Step> plan() const;
};
