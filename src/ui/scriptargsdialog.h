// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "service/scriptargs.h"

#include <QDialog>
#include <QMap>

#include <optional>

class QCheckBox;
class QFormLayout;
class QPushButton;

/// The form before a script runs, made from what it asks on its command
/// line (ScriptArgs): a field per argument - numbers, text, a list for
/// choices, a box for a switch, the connected devices of the kind asked
/// for by name - with its help, the last values filled in, and the tick
/// whether the script may switch outputs. Run waits for the required ones.
/// A script without argparse gets one line for its command line instead.
class ScriptArgsDialog : public QDialog
{
  Q_OBJECT
public:
  /// The key of that line in values()
  static inline const QString kCommandLine = QStringLiteral("_commandline");

  ScriptArgsDialog(const QString &name, const ScriptArgs &args, const QMap<QString, QString> &values,
                   const QList<ScriptArgs::Instrument> &devices, bool skipForm,
                   std::optional<bool> outputs = std::nullopt, QWidget *parent = nullptr);

  QMap<QString, QString> values() const;
  /// The tick "It may set power supplies ..." (false when not shown).
  bool        outputs() const;
  /// "Run with these values without asking" was ticked.
  bool        skipForm() const;
  /// The field of @p dest (tests).
  QWidget    *field(const QString &dest) const { return m_fields.value(dest); }

private:
  void        check();

  ScriptArgs  m_args;
  QMap<QString, QWidget *> m_fields;
  QCheckBox  *m_skip;
  QCheckBox  *m_outputs = nullptr;
  QPushButton *m_run;
};
