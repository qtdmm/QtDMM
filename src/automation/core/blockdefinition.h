// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

/// One element of a block row: a label, an editable field, a value input or
/// a statement input (the mouth of a C-shaped block).
struct BlockElement
{
  enum Kind { Label, Field, Input, Statements };
  /// How a field is edited and written to Python.
  enum FieldKind { Text, Number, Identifier, Variable, Reference, Dropdown, StringList };

  Kind kind = Label;
  QString name;                 ///< field or input name, used in the template
  QString text;                 ///< label text (Label, and the label of Statements)
  QString textContext;          ///< "context": tells a translator which meaning ("to" in set … to)
  FieldKind fieldKind = Text;
  QString defaultValue;         ///< field default
  QVector<QPair<QString, QString>> options;   ///< Dropdown: (shown text, Python value)
  QStringList check;            ///< Input: accepted output types, empty = any
  QString empty = "None";       ///< Input: Python when nothing is plugged in
  QString declares;             ///< Identifier: the name it declares, e.g. "parameter"
  QString refers;               ///< Reference: the kind of name it picks ("parameter")
  QString suggest;              ///< Text: names the host offers while editing ("device", "alarm")
};

/// The description of one block type, read from the JSON block sets.
/// Layout, connection rules and Python code all come from here; nothing in
/// the editor knows a concrete block type.
struct BlockDefinition
{
  enum Shape { Statement, Value, Hat };

  QString type;
  QString category;
  QString colour;
  Shape shape = Statement;
  QString output;               ///< Value: the type it produces, empty = any
  QVector<QVector<BlockElement>> rows;
  QString python;               ///< template, {NAME} is a field, input or statement input
  int order = 0;                ///< 0 atomic (call, literal), 1 operator: wrapped in () when nested
  QStringList imports;

  bool isValid() const
  {
    return !type.isEmpty();
  }
  const BlockElement *element(const QString &name) const;
  bool hasStatementInputs() const;

  static BlockDefinition fromJson(const QJsonObject &o);
};
