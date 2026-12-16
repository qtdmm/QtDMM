// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>

#include <array>

#include "core/functiongenerator.h"
#include "device/scpi/decoderscpi.h"

/// A function generator that speaks SCPI, as data: its channels with what
/// they can set, and its commands. The decoder asks by it (plan()),
/// ScpiFunctionGenerator sets by it; neither of these knows a model. Built
/// like ScpiSupply.
///
/// A command has the channel's number in itself ("{ch}":
/// "SOUR2:FREQ 1000.000000"), so the question that is the read-back names
/// its channel (onChannel(), channelAsked()).
struct ScpiGenerator
{
  using Shape = FunctionGenerator::Shape;
  using Value = FunctionGenerator::Value;

  QList<FunctionGenerator::ChannelInfo> channels;   ///< at least one
  QByteArray shape;                                 ///< without the name; readBack() asks
  /// The basic shapes' names as sent ("PULS"); an answer begins with it ("PULSE").
  std::array<QByteArray, FunctionGenerator::kBasicShapes> shapeNames { "SIN", "SQU", "RAMP", "PULS" };
  /// Per Value, without the number; readBack() asks; empty: not set.
  std::array<QByteArray, FunctionGenerator::kValues> values;
  /// The command for the amplitude's unit (VPP, VRMS, DBM), without it;
  /// readBack() asks. VPP goes out before every amplitude: QtDMM's is
  /// peak to peak, the same number in Vrms would be nearly three times as
  /// much. Empty: the device knows Vpp only.
  QByteArray amplitudeUnit;
  QByteArray outputQuery, outputOn, outputOff;

  /// Whether it is set at all; else only read (a device description without
  /// limits or without a way to switch off).
  bool settable() const { return !shape.isEmpty() && !outputOff.isEmpty(); }
  int channelCount() const { return int(channels.size()); }
  const QByteArray &command(Value v) const { return values[size_t(v)]; }
  /// @p command for channel @p ch (from 1): "SOUR2:FREQ".
  static QByteArray onChannel(int ch, QByteArray command) { return command.replace("{ch}", QByteArray::number(ch)); }
  /// The question for the setting @p command makes; empty for none.
  static QByteArray readBack(const QByteArray &command) { return command.isEmpty() ? command : command + '?'; }
  /// Whether @p unit, the answer to amplitudeUnit, is peak to peak.
  static bool isVpp(const QString &unit) { return unit.trimmed().compare(QLatin1String("VPP"), Qt::CaseInsensitive) == 0; }
  /// The channel (from 1) whose question @p question @p query is; 0: none.
  int channelAsked(const QByteArray &query, const QByteArray &question) const;

  /// The questions: frequency and amplitude of every channel each round;
  /// unit (first, the amplitude is read in it), shape, offset and output
  /// every 8th (a change on the device's keys). What has no command is left
  /// out.
  QList<DecoderScpi::Step> plan() const;
};
