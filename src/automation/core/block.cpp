// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/block.h"

QString Block::field(const QString &name) const
{
  return fields.value(name);
}

Block *Block::root()
{
  Block *b = this;
  while (b->parent)
    b = b->parent;
  return b;
}

bool Block::contains(const Block *other) const
{
  for (const Block *b = other; b; b = b->parent)
    if (b == this)
      return true;
  return false;
}

Block *Block::lastInChain()
{
  Block *b = this;
  while (b->next)
    b = b->next;
  return b;
}
