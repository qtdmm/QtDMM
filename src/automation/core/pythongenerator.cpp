// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/pythongenerator.h"

#include "automation/core/blockdefinition.h"
#include "automation/core/blockmodel.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace
{

  constexpr int IndentWidth = 4;

  QString indent(int level)
  {
    return QString(level * IndentWidth, ' ');
  }

// statement roots in reading order: top to bottom, then left to right
  bool readingOrder(const Block *a, const Block *b)
  {
    if (!qFuzzyCompare(a->pos.y(), b->pos.y()))
      return a->pos.y() < b->pos.y();
    return a->pos.x() < b->pos.x();
  }

}

QString PythonGenerator::quote(const QString &text)
{
  QString t = text;
  t.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t");
  return "\"" + t + "\"";
}

bool PythonGenerator::isIdentifier(const QString &name)
{
  static const QRegularExpression re("^[A-Za-z_][A-Za-z0-9_]*$");
  static const QSet<QString> keywords =
  {
    "False", "None", "True", "and", "as", "assert", "async", "await", "break", "class", "continue",
    "def", "del", "elif", "else", "except", "finally", "for", "from", "global", "if", "import", "in",
    "is", "lambda", "nonlocal", "not", "or", "pass", "raise", "return", "try", "while", "with", "yield"
  };
  return re.match(name).hasMatch() && !keywords.contains(name);
}

QString PythonGenerator::fieldCode(const Block *b, const QString &name) const
{
  const BlockElement *e = b->def->element(name);
  const QString v = b->field(name);
  switch (e->fieldKind)
  {
    case BlockElement::Text:
      return quote(v);
    case BlockElement::Number:
    {
      bool ok = false;
      const double d = v.toDouble(&ok);
      // inf and nan are no Python literals (R31 N1)
      return ok && std::isfinite(d) ? v.trimmed() : (e->defaultValue.isEmpty() ? QString("0") : e->defaultValue);
    }
    case BlockElement::Identifier:
    case BlockElement::Variable:
    case BlockElement::Reference:
      return isIdentifier(v) ? v : e->defaultValue;
    case BlockElement::Dropdown:
      // only a value of its own: a .blocks file is not to bring code (R31-03)
      for (const auto &option : e->options)
        if (option.second == v)
          return v;
      return e->options.isEmpty() ? QString() : e->options.first().second;
    case BlockElement::StringList:
    {
      QStringList items;
      for (const QString &s : v.split(',', Qt::SkipEmptyParts))
        items << quote(s.trimmed());
      return "[" + items.join(", ") + "]";
    }
  }
  return v;
}

QString PythonGenerator::substitute(const Block *b, const QString &line)
{
  static const QRegularExpression re("\\{([A-Z_0-9]+)\\}");
  QString out;
  qsizetype last = 0;
  auto it = re.globalMatch(line);
  while (it.hasNext())
  {
    const auto m = it.next();
    out += line.mid(last, m.capturedStart() - last);
    last = m.capturedEnd();
    const QString name = m.captured(1);
    const BlockElement *e = b->def->element(name);
    if (!e)
      out += m.captured(0);
    else if (e->kind == BlockElement::Field)
      out += fieldCode(b, name);
    else if (e->kind == BlockElement::Input)
    {
      const Block *c = b->inputs.value(name);
      if (!c)
        out += e->empty;
      else
      {
        // an operator inside an operator (or inside x[...]) keeps its own grouping
        const bool wrap = c->def->order > 0 && b->def->order > 0;
        out += wrap ? "(" + value(c) + ")" : value(c);
      }
    }
  }
  out += line.mid(last);
  return out;
}

QString PythonGenerator::value(const Block *b)
{
  for (const auto &i : b->def->imports)
    m_imports.insert(i);
  return substitute(b, b->def->python);
}

QString PythonGenerator::statement(const Block *b, int level)
{
  for (const auto &i : b->def->imports)
    m_imports.insert(i);
  if (b->def->shape == BlockDefinition::Value)
    return QString();   // a loose value block does nothing
  QString out;
  static const QRegularExpression own("^(\\s*)\\{([A-Z_0-9]+)\\}\\s*$");
  for (const QString &line : b->def->python.split('\n'))
  {
    if (line.trimmed().isEmpty())
      continue;
    // {GLOBALS}: the model's variables as globals of a function that is
    // called again and again (a logic node's step): they keep their values
    if (line.trimmed() == "{GLOBALS}")
    {
      if (!m_variables.isEmpty())
        addLines(out, indent(level + int(line.indexOf('{')) / IndentWidth) + "global " + m_variables.join(", ") + "\n", b->id);
      continue;
    }
    const auto m = own.match(line);
    const BlockElement *e = m.hasMatch() ? b->def->element(m.captured(2)) : nullptr;
    if (e && e->kind == BlockElement::Statements)
    {
      const int inner = level + int(m.captured(1).size()) / IndentWidth;
      const QString body = statements(b->statements.value(e->name), inner);
      // an empty body needs a pass only inside a block (if, def ...), not at
      // the level of the block itself
      if (body.isEmpty() && inner > level)
        addLines(out, indent(inner) + "pass\n", b->id);
      else
        out += body;
    }
    else
      addLines(out, indent(level) + substitute(b, line) + "\n", b->id);
  }
  return out;
}

void PythonGenerator::addLines(QString &out, const QString &text, int blockId)
{
  out += text;
  m_lineBlocks.insert(m_lineBlocks.size(), text.count('\n'), blockId);
}

QString PythonGenerator::statements(const Block *first, int level)
{
  QString out;
  for (const Block *b = first; b; b = b->next)
    out += statement(b, level);
  return out;
}

QString PythonGenerator::generate(const BlockModel &model)
{
  m_imports.clear();
  m_lineBlocks.clear();
  QSet<QString> variables;
  for (const Block *b : model.blocks())
    for (const auto &row : b->def->rows)
      for (const BlockElement &e : row)
        if (e.kind == BlockElement::Field && e.fieldKind == BlockElement::Variable)
          variables.insert(fieldCode(b, e.name));
  m_variables = QStringList(variables.begin(), variables.end());
  m_variables.sort();
  QVector<Block *> roots = model.roots();
  std::sort(roots.begin(), roots.end(), readingOrder);
  QStringList parts;
  QVector<int> lines;   // of the parts, with the blank line between them
  for (const Block *r : std::as_const(roots))
  {
    if (r->def->shape == BlockDefinition::Value)
      continue;
    const QString code = statements(r, 0);
    if (!code.isEmpty())
    {
      if (!parts.isEmpty())
        lines << 0;
      parts << code;
      lines << m_lineBlocks;
    }
    m_lineBlocks.clear();
  }
  QString out;
  QStringList imports(m_imports.begin(), m_imports.end());
  imports.sort();
  for (const auto &i : std::as_const(imports))
    out += "import " + i + "\n";
  if (!imports.isEmpty() && !parts.isEmpty())
    out += "\n";
  m_lineBlocks = QVector<int>(int(out.count('\n')), 0) + lines;
  out += parts.join("\n");
  return out;
}
