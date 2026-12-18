// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/pythonhighlighter.h"

PythonHighlighter::PythonHighlighter(QTextDocument *document) : QSyntaxHighlighter(document)
{
  static const char *const keywords[] = { "and", "as", "assert", "async", "await", "break", "class", "continue",
                                          "def", "del", "elif", "else", "except", "finally", "for", "from",
                                          "global", "if", "import", "in", "is", "lambda", "nonlocal", "not", "or",
                                          "pass", "raise", "return", "try", "while", "with", "yield", "None",
                                          "True", "False" };
  static const char *const builtins[] = { "print", "range", "len", "abs", "min", "max", "sum", "round", "int",
                                          "float", "str", "list", "dict", "tuple", "set", "open", "enumerate",
                                          "zip", "isinstance", "sorted", "map", "filter", "any", "all", "input" };
  QStringList k, b;
  for (const char *w : keywords)
    k << QString::fromLatin1(w);
  for (const char *w : builtins)
    b << QString::fromLatin1(w);
  m_rules << Rule{ QRegularExpression("\\b(" + k.join('|') + ")\\b"), &m_keyword }
          << Rule{ QRegularExpression("\\b(" + b.join('|') + ")(?=\\s*\\()"), &m_builtin }
          << Rule{ QRegularExpression("\\b(self|cls)\\b"), &m_self }
          << Rule{ QRegularExpression("\\b(0[xX][0-9a-fA-F_]+|\\d[\\d_]*\\.?\\d*([eE][+-]?\\d+)?)\\b"), &m_number }
          << Rule{ QRegularExpression("^\\s*@[\\w.]+"), &m_decorator };
  m_string.setProperty(kLiteralProperty, true);
  m_comment.setProperty(kLiteralProperty, true);
  setDark(false);
}

void PythonHighlighter::setDark(bool dark)
{
  m_keyword.setForeground(dark ? QColor(0xc6, 0x78, 0xdd) : QColor(0x80, 0x20, 0xa0));
  m_keyword.setFontWeight(QFont::Bold);
  m_builtin.setForeground(dark ? QColor(0x61, 0xaf, 0xef) : QColor(0x1f, 0x5f, 0xb0));
  m_self.setForeground(dark ? QColor(0xe0, 0x6c, 0x75) : QColor(0xa0, 0x30, 0x30));
  m_number.setForeground(dark ? QColor(0xd1, 0x9a, 0x66) : QColor(0xa0, 0x5a, 0x00));
  m_string.setForeground(dark ? QColor(0x98, 0xc3, 0x79) : QColor(0x2a, 0x7a, 0x2a));
  m_comment.setForeground(dark ? QColor(0x7f, 0x84, 0x8e) : QColor(0x80, 0x80, 0x80));
  m_comment.setFontItalic(true);
  m_decorator.setForeground(dark ? QColor(0xe5, 0xc0, 0x7b) : QColor(0x90, 0x70, 0x00));
  rehighlight();
}

void PythonHighlighter::highlightBlock(const QString &text)
{
  for (const Rule &r : std::as_const(m_rules))
  {
    auto it = r.pattern.globalMatch(text);
    while (it.hasNext())
    {
      const QRegularExpressionMatch m = it.next();
      setFormat(int(m.capturedStart()), int(m.capturedLength()), *r.format);
    }
  }
  // strings and comments last: a keyword inside a string is a string
  setCurrentBlockState(strings(text, 0, qMax(0, previousBlockState())));
}

int PythonHighlighter::strings(const QString &text, int start, int open)
{
  int i = start;
  // a triple quote from the line before
  if (open)
  {
    const QString close = open == 1 ? QStringLiteral("\"\"\"") : QStringLiteral("'''");
    const int end = int(text.indexOf(close, i));
    if (end < 0)
    {
      setFormat(i, int(text.size()) - i, m_string);
      return open;
    }
    setFormat(i, end + 3 - i, m_string);
    i = end + 3;
  }
  while (i < text.size())
  {
    const QChar c = text[i];
    if (c == '#')
    {
      setFormat(i, int(text.size()) - i, m_comment);
      return 0;
    }
    if (c == '"' || c == '\'')
    {
      const QString triple(3, c);
      if (text.mid(i, 3) == triple)
      {
        const int end = int(text.indexOf(triple, i + 3));
        if (end < 0)
        {
          setFormat(i, int(text.size()) - i, m_string);
          return c == '"' ? 1 : 2;
        }
        setFormat(i, end + 3 - i, m_string);
        i = end + 3;
        continue;
      }
      int j = i + 1;
      while (j < text.size() && text[j] != c)
        j += text[j] == '\\' ? 2 : 1;
      setFormat(i, qMin(j + 1, int(text.size())) - i, m_string);
      i = j + 1;
      continue;
    }
    ++i;
  }
  return 0;
}
