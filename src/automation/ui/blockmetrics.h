// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>

/// Every size of the block drawing in one place. Layout and paint both use
/// these and the same font, so the text always fits its block.
namespace BlockMetrics
{

  constexpr qreal PadX = 10;           ///< left and right padding inside a row
  constexpr qreal Gap = 6;             ///< between two elements of a row
  constexpr qreal RowMinH = 36;        ///< statement row
  constexpr qreal ValueRowMinH = 28;   ///< value block row
  constexpr qreal RowPadY = 4;
  constexpr qreal FieldH = 22;
  constexpr qreal FieldPadX = 7;
  constexpr qreal FieldMinW = 26;
  constexpr qreal EmptyInputW = 28;
  constexpr qreal EmptyInputH = 22;
  constexpr qreal ArmMinW = 18;        ///< left arm of a C-shaped block
  constexpr qreal MouthMinH = 24;      ///< empty statement input
  constexpr qreal BottomBarH = 18;     ///< bar below the last statement input
  constexpr qreal MouthGap = 14;       ///< bar between two statement inputs
  constexpr qreal Corner = 4;
  constexpr qreal HatH = 14;

// the statement connection: a notch in the top edge, a tab below the bottom edge
  constexpr qreal NotchX0 = 15, NotchX1 = 22, NotchX2 = 48, NotchX3 = 55, NotchDepth = 8;
// the value connection: a tab on the left edge of a value block, a nub in an input slot
  constexpr qreal TabW = 8, TabTop = 5, TabBottom = 19;

  constexpr qreal SnapRadius = 28;
  constexpr qreal GridStep = 24;

  inline QFont font()
  {
    QFont f("DejaVu Sans", 9, QFont::DemiBold);
    f.setHintingPreference(QFont::PreferNoHinting);   // same widths at every zoom level
    return f;
  }

  inline QColor workspaceColour()
  {
    return QColor("#ffffff");
  }
  inline QColor gridColour()
  {
    return QColor("#c5cbd3");
  }
  inline QColor flyoutColour()
  {
    return QColor("#e4e7eb");
  }
  inline QColor fieldTextColour()
  {
    return QColor("#263449");
  }
  inline QColor highlightColour()
  {
    return QColor("#ffd94a");
  }

}
