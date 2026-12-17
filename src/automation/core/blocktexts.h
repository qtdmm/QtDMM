// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

/// The texts of the block sets, translated: categories, labels, the shown
/// names of dropdown choices. lupdate finds them in blocktexts.cpp, which
/// tools/automation_texts.py writes from the JSON. Values, defaults and the
/// Python stay as they are.
namespace BlockTexts
{
  /// @p text in the user's language (context "AutomationBlocks"); @p context
  /// tells one meaning of a word from another (BlockElement::textContext).
  QString tr(const QString &text, const QString &context = QString());
  /// A text and what tells its meaning (nullptr: none).
  struct Text
  {
    const char *source;
    const char *context;
  };
  /// Every text of the block sets, { nullptr, nullptr } at the end (blocktexts.cpp).
  extern const Text all[];
}
