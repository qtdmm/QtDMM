// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class CodeEdit;
class QFont;
class Settings;

/// How the script editor looks and saves: the keys Scripts/editor-*, set on
/// the settings page "Scripts" (ScriptPrefs), two of them in the editor's
/// View menu too.
struct EditorOptions
{
  QString family;               ///< empty: the system's fixed-width font
  int     size = 0;             ///< in points; 0: the system's
  bool    lineNumbers = true;
  bool    currentLine = true;   ///< the cursor's line marked
  bool    wrap = false;
  bool    whitespace = false;   ///< blanks and tabs shown
  int     margin = 0;           ///< the column of the margin line; 0: none
  bool    trim = false;         ///< saving removes the blanks at line ends

  static EditorOptions load(Settings *settings);
  void        store(Settings *settings) const;

  /// The font chosen, at @p zoom percent of its size.
  QFont       font(int zoom = 100) const;
  void        applyTo(CodeEdit *edit, int zoom = 100) const;
};
