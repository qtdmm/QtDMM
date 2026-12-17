// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/blockregistry.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

bool BlockRegistry::load(const QString &fileName, QString *error)
{
  QFile f(fileName);
  if (!f.open(QIODevice::ReadOnly))
  {
    if (error) *error = f.errorString();
    return false;
  }
  return loadJson(f.readAll(), error);
}

bool BlockRegistry::loadJson(const QByteArray &json, QString *error)
{
  QJsonParseError pe;
  const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
  if (!doc.isObject())
  {
    if (error) *error = pe.errorString();
    return false;
  }
  const QJsonObject root = doc.object();
  const QJsonObject colours = root.value("categories").toObject();
  for (const auto &b : root.value("blocks").toArray())
  {
    BlockDefinition d = BlockDefinition::fromJson(b.toObject());
    if (!d.isValid())
      continue;
    if (!m_categories.contains(d.category))
    {
      m_categories << d.category;
      m_categoryColours.insert(d.category, colours.value(d.category).toString(d.colour));
    }
    if (!m_definitions.contains(d.type))
      m_order << d.type;
    m_definitions.insert(d.type, d);
  }
  return true;
}

const BlockDefinition *BlockRegistry::find(const QString &type) const
{
  auto it = m_definitions.constFind(type);
  return it == m_definitions.constEnd() ? nullptr : &it.value();
}

QStringList BlockRegistry::types(const QString &category) const
{
  QStringList out;
  for (const auto &t : m_order)
    if (m_definitions.value(t).category == category)
      out << t;
  return out;
}
