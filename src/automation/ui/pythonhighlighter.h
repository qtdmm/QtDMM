// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

/// Python for the script editor: keywords, builtins, strings (also over
/// several lines with """ or '''), comments, numbers, decorators. The
/// colours follow the palette, light or dark.
class PythonHighlighter : public QSyntaxHighlighter
{
  Q_OBJECT
public:
  /// Set in the format of strings and comments (brackets there do not count).
  static constexpr int kLiteralProperty = QTextFormat::UserProperty + 1;

  explicit PythonHighlighter(QTextDocument *document);
  /// New colours for a light or dark background.
  void        setDark(bool dark);

protected:
  void        highlightBlock(const QString &text) override;

private:
  struct Rule
  {
    QRegularExpression pattern;
    QTextCharFormat   *format;
  };
  /// Strings and comments of the line from @p start, the triple quote still
  /// open at its end (0 none, 1 """, 2 ''').
  int         strings(const QString &text, int start, int open);

  QList<Rule>     m_rules;
  QTextCharFormat m_keyword, m_builtin, m_string, m_comment, m_number, m_decorator, m_self;
};
