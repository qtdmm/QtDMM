// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/blockdefinition.h"
#include "automation/core/blocktexts.h"

#include <QCoreApplication>

#include <QJsonArray>

namespace
{

  BlockElement::FieldKind fieldKind(const QString &s)
  {
    if (s == "number") return BlockElement::Number;
    if (s == "identifier") return BlockElement::Identifier;
    if (s == "variable") return BlockElement::Variable;
    if (s == "reference") return BlockElement::Reference;
    if (s == "dropdown") return BlockElement::Dropdown;
    if (s == "stringlist") return BlockElement::StringList;
    return BlockElement::Text;
  }

  BlockElement parseElement(const QJsonObject &o)
  {
    BlockElement e;
    if (o.contains("statements"))
    {
      e.kind = BlockElement::Statements;
      e.name = o.value("statements").toString();
      e.text = o.value("label").toString();
    }
    else if (o.contains("input"))
    {
      e.kind = BlockElement::Input;
      e.name = o.value("input").toString();
      for (const auto &c : o.value("check").toArray())
        e.check << c.toString();
      e.empty = o.value("empty").toString("None");
    }
    else if (o.contains("field"))
    {
      e.kind = BlockElement::Field;
      e.name = o.value("field").toString();
      e.fieldKind = fieldKind(o.value("kind").toString());
      for (const auto &opt : o.value("options").toArray())
      {
        const QJsonArray pair = opt.toArray();
        e.options.append({pair.at(0).toString(), pair.at(1).toString()});
      }
      e.defaultValue = o.value("default").toVariant().toString();
      e.declares = o.value("declares").toString();
      e.refers = o.value("refers").toString();
      e.suggest = o.value("suggest").toString();
      if (e.defaultValue.isEmpty() && !e.options.isEmpty())
        e.defaultValue = e.options.first().second;
    }
    else
    {
      e.kind = BlockElement::Label;
      e.text = o.value("label").toString();
    }
    e.textContext = o.value("context").toString();
  return e;
  }

}

const BlockElement *BlockDefinition::element(const QString &name) const
{
  for (const auto &row : rows)
    for (const auto &e : row)
      if (e.kind != BlockElement::Label && e.name == name)
        return &e;
  return nullptr;
}

bool BlockDefinition::hasStatementInputs() const
{
  for (const auto &row : rows)
    for (const auto &e : row)
      if (e.kind == BlockElement::Statements)
        return true;
  return false;
}

BlockDefinition BlockDefinition::fromJson(const QJsonObject &o)
{
  BlockDefinition d;
  d.type = o.value("type").toString();
  d.category = o.value("category").toString();
  d.colour = o.value("colour").toString("#5b67a5");
  const QString shape = o.value("shape").toString("statement");
  d.shape = shape == "value" ? Value : shape == "hat" ? Hat : Statement;
  d.output = o.value("output").toString();
  d.python = o.value("python").toString();
  d.order = o.value("order").toInt(0);
  for (const auto &i : o.value("imports").toArray())
    d.imports << i.toString();
  for (const auto &rowValue : o.value("rows").toArray())
  {
    QVector<BlockElement> row;
    for (const auto &e : rowValue.toArray())
      row << parseElement(e.toObject());
    d.rows << row;
  }
  return d;
}

QString BlockTexts::tr(const QString &text, const QString &context)
{
  const QByteArray c = context.toUtf8();
  return QCoreApplication::translate("AutomationBlocks", text.toUtf8().constData(), c.isEmpty() ? nullptr : c.constData());
}
