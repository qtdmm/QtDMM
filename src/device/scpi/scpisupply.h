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
/// A command for one channel goes out in one line with the channel's choice
/// before it, ":INST:NSEL 2;:SOUR:VOLT 5.000", or has the channel's number
/// in itself ("{ch}": "CH2:VOLT 5.000"); so the question that is the
/// read-back names its channel (onChannel(), channelAsked()).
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
  QByteArray select;                          ///< chooses a channel, "INST:NSEL {ch}"; empty: needs no choice
  QByteArray measureVoltage, measureCurrent;  ///< questions
  QByteArray voltage, current;                ///< setpoints, without the value; readBack() asks; empty: not set
  QByteArray ovp, ocp;                        ///< thresholds, the same; empty: none
  QByteArray outputQuery, outputOn, outputOff; ///< empty: nothing is switched
  QByteArray mode;                            ///< CV/CC question; empty: none
  bool       errors = false;                  ///< it knows SYST:ERR?

  int channelCount() const { return int(channels.size()); }
  /// Whether it is set at all; else only measured (a device description
  /// without limits or without a way to switch off).
  bool settable() const { return !voltage.isEmpty() && !outputOff.isEmpty(); }
  /// @p command for channel @p ch (from 1): ":INST:NSEL 2;:VOLT 5.000".
  QByteArray onChannel(int ch, const QByteArray &command) const;
  /// The question for the setpoint @p command sets; empty for none.
  static QByteArray readBack(const QByteArray &command) { return command.isEmpty() ? command : command + '?'; }
  /// The channel (from 1) whose question @p question @p query is; 0: none.
  int channelAsked(const QByteArray &query, const QByteArray &question) const;

  /// The first steps of plan(): the measurements.
  enum Step { MeasureVoltage = 0, MeasureCurrent = 1, MeasurePower = 2 /* ScpiLoad's */ };
  /// The questions: voltage and current of every channel each round; output
  /// and mode every 4th, the setpoints every 8th. What has no command is
  /// left out.
  QList<DecoderScpi::Step> plan() const;
};
