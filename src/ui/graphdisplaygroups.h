// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>

#include <QString>

class GraphDisplayPanel;
class GraphModel;
class GraphWidget;
struct ValueRef;

/// The groups that fold in a graph's ⚙ tab, working at once on its model:
/// Axes (the axis of each value, each unit's range automatic or fixed),
/// Reference line (the line, further lines, crossings) and Outliers. They
/// replace the context menu's Axis ▸, Reference line ▸ and Outliers ▸.
namespace GraphDisplayGroups
{
/// Adds the three groups to @p panel for the graph @p graph showing @p model;
/// @p valueName names a value as the sidebar does (empty: not open, left out).
void add(GraphDisplayPanel *panel, GraphModel *model, GraphWidget *graph,
         const std::function<QString(const ValueRef &)> &valueName);
}
