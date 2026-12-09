// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

/// What a script asks on its command line (argparse), for the form QtDMM
/// shows before it runs: the package qtdmm describes its parser when
/// started with QTDMM_DESCRIBE=1 (a line "QTDMM-ARGS:{json}") and ends.
struct ScriptArgs
{
  enum Kind { Text, Int, Float, Choice, Switch, Device };
  struct Param
  {
    QString     dest;       ///< the name in the script (argparse dest)
    QString     flag;       ///< "--psu"; empty for a positional one
    Kind        kind = Text;
    QString     defaultValue;
    QString     help;
    QStringList choices;
    bool        required = false;
    QString     label;       ///< the script's label for the form; empty: from dest
    QString     deviceKind;  ///< a Device: "supply", "generator", "meter"; empty: any

    /// The label the form shows: the script's, else "meter_channel" ->
    /// "Meter channel" and "psu" -> "PSU"; translated as shown().
    QString shownLabel() const;
  };

  /// A device the form offers for a Device parameter.
  struct Instrument
  {
    QString id;               ///< its SCPI name, what the script gets
    QString name;             ///< its name in QtDMM, what the form shows
    bool    connected = false;
    bool    supply = false;
    bool    generator = false;
    bool    voltage = false;   ///< a value of it is in V (a generator's RMS too)
    /// Whether it is what @p kind asks for: a meter is anything but a
    /// generator (a supply with a meter in it reads too); "voltage" anything
    /// with a value in V, a generator too.
    bool    is(const QString &kind) const
    {
      return kind.isEmpty() || (kind == "supply" && supply) || (kind == "generator" && generator)
             || (kind == "meter" && !generator) || (kind == "voltage" && voltage);
    }
  };

  QString      description;
  QList<Param> params;

  bool isEmpty() const { return params.isEmpty(); }
  /// From the script's output; nothing when it has no such line.
  static ScriptArgs fromOutput(const QByteArray &output);
  /// The command line for @p values (dest -> text; a switch "1" or "0"):
  /// positional ones in order, the others with their flag; empty ones left out.
  QStringList  arguments(const QMap<QString, QString> &values) const;
  /// The dests of required ones without a value.
  QStringList  missing(const QMap<QString, QString> &values) const;
  /// The first paragraph of the description, on one line, translated as shown().
  QString      shownDescription() const;

  /// @p text in the user's language when it is one of the examples'
  /// (exampleTexts(), context "ScriptExamples"); white space as one blank.
  /// The scripts stay English, QtDMM translates what it shows of them.
  static QString     shown(const QString &text);
  /// What the examples show in the menu and the form: their titles,
  /// descriptions, labels and help; a test checks the examples against it.
  static QStringList exampleTexts();
};
