// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <array>
#include <optional>

#include "core/electronicload.h"
#include "device/scpi/decoderscpi.h"

/// An electronic load that speaks SCPI, as data: its channels with their
/// ratings, and its commands. DecoderScpiLoad asks by it (plan()),
/// ScpiElectronicLoad sets by it; neither knows a model. Channels are named
/// as a supply's (ScpiSupply, ScpiChannel).
struct ScpiLoad
{
  using Mode = ElectronicLoad::Mode;

  /// The ratings of a channel; 0: not known, the mode that needs it is only read.
  struct Channel
  {
    QString name;                ///< "CH1"
    double  iMax = 0;            ///< A
    double  uMax = 0;            ///< V
    double  pMax = 0;            ///< W
    double  rMin = 0, rMax = 0;  ///< Ohm
    double  limit(Mode m) const;
  };

  QList<Channel> channels;                    ///< at least one
  QByteArray select;                          ///< chooses a channel, "INST:NSEL {ch}"; empty: needs no choice
  QByteArray measureVoltage, measureCurrent;  ///< questions
  QByteArray measurePower;                    ///< empty: U times I
  QByteArray mode;                            ///< sets the mode, without its word; readBack() asks; empty: not set
  std::array<QByteArray, ElectronicLoad::kModes> words;       ///< per mode: its word ("CURR"); empty: it has none
  std::array<QByteArray, ElectronicLoad::kModes> setpoints;   ///< per mode: its setpoint, without the value; empty: none
  QByteArray inputQuery, inputOn, inputOff;   ///< empty: nothing is switched
  bool       errors = false;                  ///< it knows SYST:ERR?
  /// What the load is run by, where that can be something else than its mode
  /// (a list, a battery test): the command, and its word for the mode.
  QByteArray regulation, regulationFixed;
  /// A question for status bits, and those that say why the input went off.
  struct Trip
  {
    int     bit = 0;
    QString name;                             ///< "OCP"
  };
  QByteArray statusQuery;
  QList<Trip> trips;                          ///< the first one set counts

  int channelCount() const { return int(channels.size()); }
  /// Whether @p m is set on channel @p ch (from 0): its word, its setpoint and its rating are known.
  bool sets(int ch, Mode m) const;
  /// Whether it is set at all; else only measured.
  bool settable() const;
  /// @p command for channel @p ch (from 1).
  QByteArray onChannel(int ch, const QByteArray &command) const;
  /// The question for what @p command sets; empty for none.
  static QByteArray readBack(const QByteArray &command) { return command.isEmpty() ? command : command + '?'; }
  /// The channel (from 1) whose question @p question @p query is; 0: none.
  int channelAsked(const QByteArray &query, const QByteArray &question) const;
  /// The mode in the answer to mode's question: its word, or the long form
  /// of it ("CURRENT" for "CURR"), or its name ("CC"); nothing for one it has no word for (LED).
  std::optional<Mode> modeIn(const QString &answer) const;

  /// What tripped by the status @p bits; empty: nothing.
  QString tripped(int bits) const;

  /// The questions: voltage, current and power of every channel each round;
  /// input, mode and status every 4th, the setpoints every 8th.
  QList<DecoderScpi::Step> plan() const;
};
