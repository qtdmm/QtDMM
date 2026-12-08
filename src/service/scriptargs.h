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
};
