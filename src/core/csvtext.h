// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QRegularExpression>
#include <QString>

/// Names and notes in a CSV may come from anyone (a SCPI client, a bench
/// file), and a spreadsheet takes a cell that begins with = + - or @ for a
/// formula. An apostrophe before it makes it text; reading takes it away.
namespace CsvText
{
inline QString guarded(const QString &text)
{
  static const QRegularExpression formula(QStringLiteral("^'*[=+\\-@\\t\\r]"));
  return formula.match(text).hasMatch() ? '\'' + text : text;
}

inline QString unguarded(const QString &text)
{
  static const QRegularExpression guard(QStringLiteral("^'+[=+\\-@\\t\\r]"));
  return guard.match(text).hasMatch() ? text.mid(1) : text;
}
}
