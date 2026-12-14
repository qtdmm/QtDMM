// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

/// The SCPI commands the terminal offers for an instrument model, each with
/// a short usage string. They come from the files in :/scpi (shipped with
/// QtDMM) and from the user's own scpi-commands.json in the config
/// directory. A file holds sets of commands; a set names the models it is
/// for by the start of "manufacturer,model" as *IDN? answers it, a set
/// without models is for every instrument:
///
///     { "sets": [ { "models": ["OWON,SPM"],
///                   "commands": [ { "command": "VOLTage", "usage": "<volts> - the voltage set" } ] } ] }
///
/// A command is written in the long form with the short form in capitals
/// (SOURce:VOLTage); a line typed in either form, with or without a channel
/// number (OUTP1), finds it.
class ScpiCommands
{
public:
  struct Command
  {
    QString command;   ///< SOURce:VOLTage, MEASure:CURRent?, *RST
    QString usage;     ///< what follows it and what it does, one line
  };

  /// Reads the shipped files and @p userFile (may be missing). Errors in a
  /// file go to @p errors, one line each, the rest of it is still used.
  void load(const QString &userFile, QStringList *errors = nullptr);
  /// Adds the sets of one file's JSON @p json; false and @p error when it is
  /// not such a file.
  bool add(const QByteArray &json, QString *error = nullptr);

  /// "OWON,SPM6103" from "OWON,SPM6103,2412xxx,FV1.2": manufacturer and
  /// model, the serial number and firmware left out.
  static QString modelKey(const QString &idn);

  /// The commands for the model @p key (modelKey()), the model's own ones
  /// first, then those for every instrument; a command only once.
  QList<Command> commandsFor(const QString &key) const;
  /// The command of @p commands that the line @p line starts with, or null.
  static const Command *find(const QList<Command> &commands, const QString &line);
  /// Whether the typed @p header (MEAS:VOLT?, :meas:volt?, OUTP1) is the command @p command.
  static bool matches(const QString &command, const QString &header);

private:
  struct Set
  {
    QStringList models;
    QList<Command> commands;
  };
  QList<Set> m_sets;
};
