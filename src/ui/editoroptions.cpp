// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/editoroptions.h"

#include "core/settings.h"
#include "automation/ui/codeedit.h"

#include <QFontDatabase>
#include <QFontInfo>

EditorOptions EditorOptions::load(Settings *settings)
{
  EditorOptions o;
  o.family = settings->getString("Scripts/editor-font");
  o.size = settings->getInt("Scripts/editor-font-size", o.size);
  o.lineNumbers = settings->getBool("Scripts/editor-line-numbers", o.lineNumbers);
  o.currentLine = settings->getBool("Scripts/editor-current-line", o.currentLine);
  o.wrap = settings->getBool("Scripts/editor-wrap", o.wrap);
  o.whitespace = settings->getBool("Scripts/editor-whitespace", o.whitespace);
  o.margin = settings->getInt("Scripts/editor-margin", o.margin);
  o.trim = settings->getBool("Scripts/editor-trim", o.trim);
  return o;
}

void EditorOptions::store(Settings *settings) const
{
  settings->setString("Scripts/editor-font", family);
  settings->setInt("Scripts/editor-font-size", size);
  settings->setBool("Scripts/editor-line-numbers", lineNumbers);
  settings->setBool("Scripts/editor-current-line", currentLine);
  settings->setBool("Scripts/editor-wrap", wrap);
  settings->setBool("Scripts/editor-whitespace", whitespace);
  settings->setInt("Scripts/editor-margin", margin);
  settings->setBool("Scripts/editor-trim", trim);
}

QFont EditorOptions::font(int zoom) const
{
  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  // a system font set in pixels has no size in points
  const qreal points = size > 0 ? size : QFontInfo(font).pointSizeF();
  if (!family.isEmpty())
    font.setFamily(family);
  font.setPointSizeF(points * zoom / 100);
  return font;
}

void EditorOptions::applyTo(CodeEdit *edit, int zoom) const
{
  edit->setCodeFont(font(zoom));
  edit->setShowLineNumbers(lineNumbers);
  edit->setMarkCurrentLine(currentLine);
  edit->setLineWrapMode(wrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
  edit->setShowWhitespace(whitespace);
  edit->setMarginColumn(margin);
}
