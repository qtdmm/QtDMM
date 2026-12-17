// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "automation/core/blockdefinition.h"

#include <QHash>
#include <QStringList>

/// All known block types. A block set is one JSON file (standard.json,
/// qtdmm.json); sets are loaded one after the other, categories keep the
/// order in which they first appear.
class BlockRegistry
{
public:
  /// Loads a block set; false and a message in error when it does not parse.
  bool load(const QString &fileName, QString *error = nullptr);
  bool loadJson(const QByteArray &json, QString *error = nullptr);

  const BlockDefinition *find(const QString &type) const;
  QStringList categories() const
  {
    return m_categories;
  }
  QString categoryColour(const QString &category) const
  {
    return m_categoryColours.value(category);
  }
  QStringList types(const QString &category) const;

private:
  QHash<QString, BlockDefinition> m_definitions;
  QStringList m_order;
  QStringList m_categories;
  QHash<QString, QString> m_categoryColours;
};
