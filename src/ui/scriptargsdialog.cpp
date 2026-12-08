// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scriptargsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QVBoxLayout>

namespace
{
/// "meter_channel" -> "Meter channel"
QString labelOf(const QString &dest)
{
  QString s = QString(dest).replace('_', ' ');
  if (!s.isEmpty())
    s[0] = s[0].toUpper();
  return s;
}
}

ScriptArgsDialog::ScriptArgsDialog(const QString &name, const ScriptArgs &args, const QMap<QString, QString> &values,
                                   const QStringList &devices, bool skipForm, QWidget *parent)
  : QDialog(parent)
  , m_args(args)
{
  setWindowTitle(tr("Run %1").arg(name));
  auto *layout = new QVBoxLayout(this);
  if (!args.description.isEmpty())
  {
    // the script's description: its first paragraph
    auto *about = new QLabel(args.description.section("\n\n", 0, 0).simplified(), this);
    about->setWordWrap(true);
    layout->addWidget(about);
  }
  auto *form = new QFormLayout;
  layout->addLayout(form);
  // numbers as Python reads them; a decimal comma is taken too
  static const QRegularExpression number(R"(^[-+]?(\d+([.,]\d*)?|[.,]\d+)([eE][-+]?\d+)?$)");
  static const QRegularExpression integer(R"(^[-+]?\d+$)");
  for (const ScriptArgs::Param &p : args.params)
  {
    const QString value = values.value(p.dest, p.defaultValue);
    QWidget *field = nullptr;
    switch (p.kind)
    {
    case ScriptArgs::Switch:
    {
      auto *box = new QCheckBox(this);
      box->setChecked(value == "1");
      connect(box, &QCheckBox::toggled, this, &ScriptArgsDialog::check);
      field = box;
      break;
    }
    case ScriptArgs::Choice:
    case ScriptArgs::Device:
    {
      auto *combo = new QComboBox(this);
      // a device: the open ones, and any name typed in
      const QStringList items = p.kind == ScriptArgs::Choice ? p.choices : devices;
      combo->setEditable(p.kind == ScriptArgs::Device);
      if (!p.required && p.kind == ScriptArgs::Device)
        combo->addItem(QString());
      combo->addItems(items);
      if (!value.isEmpty() && combo->findText(value) < 0)
        combo->addItem(value);
      // a device it needs, none chosen yet: the first one open
      combo->setCurrentText(value.isEmpty() && p.required && p.kind == ScriptArgs::Device && !devices.isEmpty()
                              ? devices.first() : value);
      if (combo->isEditable())
        connect(combo, &QComboBox::editTextChanged, this, &ScriptArgsDialog::check);
      connect(combo, &QComboBox::currentTextChanged, this, &ScriptArgsDialog::check);
      field = combo;
      break;
    }
    default:
    {
      auto *edit = new QLineEdit(value, this);
      if (p.kind == ScriptArgs::Float)
        edit->setValidator(new QRegularExpressionValidator(number, edit));
      else if (p.kind == ScriptArgs::Int)
        edit->setValidator(new QRegularExpressionValidator(integer, edit));
      if (!p.defaultValue.isEmpty())
        edit->setPlaceholderText(p.defaultValue);
      connect(edit, &QLineEdit::textChanged, this, &ScriptArgsDialog::check);
      field = edit;
      break;
    }
    }
    field->setToolTip(p.help);
    m_fields.insert(p.dest, field);
    QString label = labelOf(p.dest) + (p.required ? " *" : "");
    auto *row = new QWidget(this);
    auto *rowLayout = new QVBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(1);
    rowLayout->addWidget(field);
    if (!p.help.isEmpty())
    {
      auto *help = new QLabel(p.help, row);
      help->setWordWrap(true);
      help->setForegroundRole(QPalette::PlaceholderText);
      QFont f = help->font();
      f.setPointSizeF(f.pointSizeF() * 0.9);
      help->setFont(f);
      rowLayout->addWidget(help);
    }
    form->addRow(label, row);
  }
  m_skip = new QCheckBox(tr("Next time run with these values without asking"), this);
  m_skip->setChecked(skipForm);
  m_skip->setToolTip(tr("The form comes back with Ask before running in the script's menu"));
  layout->addWidget(m_skip);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
  m_run = buttons->addButton(tr("&Run"), QDialogButtonBox::AcceptRole);
  m_run->setDefault(true);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);
  check();
}

QMap<QString, QString> ScriptArgsDialog::values() const
{
  QMap<QString, QString> out;
  for (auto it = m_fields.cbegin(); it != m_fields.cend(); ++it)
  {
    if (const auto *box = qobject_cast<const QCheckBox *>(it.value()))
      out.insert(it.key(), box->isChecked() ? "1" : "0");
    else if (const auto *combo = qobject_cast<const QComboBox *>(it.value()))
      out.insert(it.key(), combo->currentText().trimmed());
    else if (const auto *edit = qobject_cast<const QLineEdit *>(it.value()))
      out.insert(it.key(), edit->text().trimmed());
  }
  return out;
}

bool ScriptArgsDialog::skipForm() const
{
  return m_skip->isChecked();
}

void ScriptArgsDialog::check()
{
  // the required ones filled, the numbers whole
  bool ok = m_args.missing(values()).isEmpty();
  for (const QWidget *w : m_fields)
    if (const auto *edit = qobject_cast<const QLineEdit *>(w); edit && !edit->text().isEmpty() && !edit->hasAcceptableInput())
      ok = false;
  m_run->setEnabled(ok);
}
