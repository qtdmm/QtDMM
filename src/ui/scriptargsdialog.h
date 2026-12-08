// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "service/scriptargs.h"

#include <QDialog>
#include <QMap>

class QCheckBox;
class QFormLayout;
class QPushButton;

/// The form before a script runs, made from what it asks on its command
/// line (ScriptArgs): a field per argument - numbers, text, a list for
/// choices, a box for a switch, the open devices for a device - with its
/// help, the last values filled in. Run waits for the required ones.
class ScriptArgsDialog : public QDialog
{
  Q_OBJECT
public:
  ScriptArgsDialog(const QString &name, const ScriptArgs &args, const QMap<QString, QString> &values,
                   const QStringList &devices, bool skipForm, QWidget *parent = nullptr);

  QMap<QString, QString> values() const;
  /// "Run with these values without asking" was ticked.
  bool        skipForm() const;
  /// The field of @p dest (tests).
  QWidget    *field(const QString &dest) const { return m_fields.value(dest); }

private:
  void        check();

  ScriptArgs  m_args;
  QMap<QString, QWidget *> m_fields;
  QCheckBox  *m_skip;
  QPushButton *m_run;
};
