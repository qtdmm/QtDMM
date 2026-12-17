// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QSet>
#include <QString>

class BlockModel;
struct Block;

/// Python 3 from a BlockModel. Each block's template comes from its
/// definition: {NAME} is replaced by a field, the code of a value input or,
/// on a line of its own, the indented code of a statement input.
class PythonGenerator
{
public:
  QString generate(const BlockModel &model);

  /// A Python string literal for text.
  static QString quote(const QString &text);
  /// Whether name is a usable Python identifier (no keyword).
  static bool isIdentifier(const QString &name);

private:
  QString statements(const Block *first, int level);
  QString statement(const Block *b, int level);
  QString value(const Block *b);
  QString substitute(const Block *b, const QString &line);
  QString fieldCode(const Block *b, const QString &name) const;

  QSet<QString> m_imports;
};
