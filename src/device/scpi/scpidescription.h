// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

#include "device/devicetype.h"
#include "device/dmmdecoder.h"
#include "device/scpi/scpigenerator.h"
#include "device/scpi/scpiload.h"
#include "device/scpi/scpisupply.h"

/// An SCPI instrument described in a JSON file instead of a decoder: what to
/// ask and what each answer means. The user's files are in the folder
/// scpi-devices of the config directory, one per instrument; loadDir() puts
/// them into the device table before the first window opens, and
/// DecoderScpiCustom reads the instrument by its description.
///
///     { "vendor": "Acme", "model": "DMM100", "type": "bench_dmm",
///       "idn": "ACME,DMM100,", "interval": 500, "serial": { "baud": 9600, "stopBits": 1 },
///       "values": [
///         { "query": "MEAS:VOLT?", "unit": "V", "mode": "DC", "name": "Input" },
///         { "query": "MEAS:TEMP?", "unit": "°C", "every": 5 } ],
///       "errors": true,
///       "keys": [
///         { "key": "dcv", "command": "CONF:VOLT:DC" },
///         { "label": "Zero", "command": "CAL:ZERO", "settle": 500 } ] }
///
/// A value has either a "unit" or a "function", the question whose answer
/// tells what is measured ("CONF?", Scpi::function()). Values with the same
/// question are elements of its one answer ("field").
///
/// A bench supply has "supply" instead of "values": channels with their
/// limits, what measures and what sets (ScpiSupply). Without a limit or
/// without a way to switch off it is only measured (readOnly). A function
/// generator has "generator" the same way (ScpiGenerator), an electronic
/// load "load" (ScpiLoad). The handbook
/// (docs/user/connecting.md) lists every field.
struct ScpiDescription
{
  struct Value
  {
    int        field = 1;        ///< which element of the answer, from 1 (split at "," and ";")
    double     factor = 1;       ///< the number times this is in `unit`
    QString    unit;             ///< as the decoders spell it ("Ohm", "C"); empty: none
    QString    special;          ///< the mode code ("DC", "AC", "OH", ...)
    QString    name;
    QByteArray function;         ///< the question for unit and mode instead; empty: they are fixed
  };
  /// One question of the plan and the values in its answer.
  struct Query
  {
    QByteArray query;
    QByteArray before;           ///< commands sent before it; empty: none
    int        settleMs = 0;     ///< the wait after `before`
    int        every = 1;        ///< asked in every n-th round
    QList<int> values;           ///< indexes into ScpiDescription::values, which are the value ids
  };

  /// A key under the display (ControlBar) and what it sends.
  struct Key
  {
    QString    name;             ///< of DmmDecoder::keyNames() ("dcv"), or DmmDecoder::kOwnKey and the label
    QString    label;            ///< empty for one of keyNames()
    QByteArray command;
    int        settleMs = 0;     ///< the wait before `confirm`
  };

  QString vendor;
  QString model;
  DeviceType::Type type = DeviceType::BenchDmm;
  QStringList idn;               ///< how its *IDN? answer may start ("ACME,DMM100,")
  int interval = 500;            ///< ms between two questions
  int baud = 9600;
  int bits = 8;
  int stopBits = 1;
  int parity = 0;                ///< as DMMInfo::parity
  QByteArrayList init;           ///< sent once after connecting
  int initSettleMs = 0;          ///< the wait behind them
  QList<Value> values;           ///< empty with `supply`, `generator` and `load`
  QList<Query> queries;
  std::optional<ScpiSupply> supply;
  std::optional<ScpiGenerator> generator;
  std::optional<ScpiLoad> load;
  QString readOnly;              ///< why a supply, generator or load is only read: what is missing; empty: it is set, or says nothing about it
  QList<Key> keys;
  QByteArray confirm;            ///< the question behind a key's command: the first value's "function", else "*OPC?"
  bool errors = false;           ///< it knows SYST:ERR?, asked after a key

  /// The key @p name; nullptr: none.
  const Key *key(const QString &name) const;

  /// Reads one file's JSON @p json. Nothing and @p error, naming the field,
  /// when it cannot be used; fields it does not know go to @p unknown and
  /// are left out.
  static std::optional<ScpiDescription> fromJson(const QByteArray &json, QString *error = nullptr, QStringList *unknown = nullptr);
  /// Its row of the device table.
  DmmDecoder::DMMInfo info() const;

  /// The folder of the descriptions in the config directory @p configDir.
  static QString folder(const QString &configDir);
  /// Adds every *.json of the folder @p dir (may be missing) to the device
  /// table. What is wrong with a file goes into the list returned, one line
  /// each; the other files are still used. Once, before any device is
  /// opened: of() is read without a lock afterwards.
  static QStringList loadDir(const QString &dir);
  /// Adds @p description to the device table; false and @p error when the
  /// model is there already.
  static bool add(const ScpiDescription &description, QString *error = nullptr);
  /// The description of the model @p model (DMMInfo::model); nullptr: none.
  static const ScpiDescription *of(const QString &model);
  /// The models (DMMInfo::name) whose `idn` the *IDN? answer @p response
  /// starts with, any case; the longest match first.
  static QStringList modelsForIdn(const QString &response);
  /// Why @p command may not go out by itself after each connecting: it
  /// resets the instrument or recalls its settings, switches an output or a
  /// load, or sets a voltage, current or power. Empty: it may. Only the
  /// usual SCPI names are known, so this is no promise.
  static QString notAtStart(const QByteArray &command);
};
