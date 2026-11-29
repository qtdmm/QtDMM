// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/valueref.h"

#include <QList>
#include <QString>
#include <QStringList>

/// The values a new graph starts with (ticked in its sources dialog): the
/// values no graph shows yet, in the order given, with at most two units
/// (one per Y axis) and at most kMaxSeries; the rest is left for the next
/// graph. With nothing left, the @p fallback (the active meter's main value),
/// so a new graph is never empty. Only once, when the graph is added.
namespace GraphAutofill
{
constexpr int kMaxSeries = 6;
constexpr int kMaxUnits = 2;

struct Candidate
{
  ValueRef value;
  QString  unit;   ///< base unit; empty counts as a unit of its own
};

inline bool contains(const QList<ValueRef> &list, const ValueRef &v)
{
  for (const ValueRef &r : list)
    if (r.id == v.id && r.source == v.source)
      return true;
  return false;
}

inline QList<ValueRef> pick(const QList<Candidate> &candidates, const QList<ValueRef> &taken, const ValueRef &fallback)
{
  QList<ValueRef> chosen;
  QStringList units;
  for (const Candidate &c : candidates)
  {
    if (chosen.size() >= kMaxSeries)
      break;
    if (contains(taken, c.value))
      continue;
    if (!units.contains(c.unit))
    {
      if (units.size() >= kMaxUnits)
        continue;
      units << c.unit;
    }
    chosen << c.value;
  }
  if (chosen.isEmpty() && !fallback.source.isEmpty())
    chosen << fallback;
  return chosen;
}
}
