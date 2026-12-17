// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QPointF>
#include <QString>

struct BlockDefinition;

/// One block in a workspace. Owned by BlockModel; the links are plain
/// pointers into the same model. A block hangs on at most one parent: as
/// its next block, in one of its value inputs or in one of its statement inputs.
struct Block
{
  enum Link { None, Next, Input, Statement };

  int id = 0;
  const BlockDefinition *def = nullptr;
  QHash<QString, QString> fields;
  QHash<QString, Block *> inputs;       ///< value inputs; a missing key is empty
  QHash<QString, Block *> statements;   ///< first block of each statement input
  Block *next = nullptr;

  Block *parent = nullptr;
  Link link = None;
  QString linkName;                     ///< input or statement name for Input/Statement

  QPointF pos;                          ///< position of a root block in the workspace

  QString field(const QString &name) const;
  Block *root();
  /// true when other lies in this block's subtree (inputs, statements, next chain)
  bool contains(const Block *other) const;
  Block *lastInChain();
};
