// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/blockmodel.h"

#include "automation/core/blockdefinition.h"
#include "automation/core/blockregistry.h"
#include "automation/core/pythongenerator.h"

#include <QJsonArray>

#include <algorithm>
#include <functional>

BlockModel::BlockModel(const BlockRegistry *registry, QObject *parent)
  : QObject(parent), m_registry(registry)
{
}

BlockModel::~BlockModel() = default;

void BlockModel::notify()
{
  if (!m_quiet)
    emit changed();
}

Block *BlockModel::createSilent(const QString &type, int id)
{
  const BlockDefinition *def = m_registry->find(type);
  if (!def)
    return nullptr;
  auto b = std::make_unique<Block>();
  b->def = def;
  b->id = id > 0 ? id : m_nextId;
  m_nextId = qMax(m_nextId, b->id) + 1;
  for (const auto &row : def->rows)
    for (const auto &e : row)
      if (e.kind == BlockElement::Field)
        b->fields.insert(e.name, e.defaultValue);
  Block *raw = b.get();
  m_blocks.push_back(std::move(b));
  emit blockAdded(raw);
  return raw;
}

Block *BlockModel::create(const QString &type, QPointF pos)
{
  Block *b = createSilent(type);
  if (b)
  {
    b->pos = pos;
    notify();
  }
  return b;
}

void BlockModel::unlink(Block *b)
{
  Block *p = b->parent;
  if (!p)
    return;
  switch (b->link)
  {
    case Block::Next: p->next = nullptr; break;
    case Block::Input: p->inputs.remove(b->linkName); break;
    case Block::Statement: p->statements.remove(b->linkName); break;
    case Block::None: break;
  }
  b->parent = nullptr;
  b->link = Block::None;
  b->linkName.clear();
}

void BlockModel::removeSilent(Block *b)
{
  unlink(b);
  QVector<Block *> kids;
  for (Block *x : std::as_const(b->inputs)) kids << x;
  for (Block *x : std::as_const(b->statements)) kids << x;
  if (b->next) kids << b->next;
  for (Block *k : kids)
    removeSilent(k);
  emit blockRemoved(b);
  for (auto it = m_blocks.begin(); it != m_blocks.end(); ++it)
    if (it->get() == b)
    {
      m_blocks.erase(it);
      break;
    }
}

void BlockModel::remove(Block *block)
{
  if (!block)
    return;
  removeSilent(block);
  notify();
}

void BlockModel::detach(Block *block, QPointF pos)
{
  unlink(block);
  block->pos = pos;
  notify();
}

void BlockModel::setPos(Block *block, QPointF pos)
{
  block->pos = pos;
}

void BlockModel::setField(Block *block, const QString &name, const QString &value)
{
  block->fields.insert(name, value);
  notify();
}

bool BlockModel::accepts(const Block *target, const QString &input, const Block *value) const
{
  if (!target || !value || value->def->shape != BlockDefinition::Value)
    return false;
  const BlockElement *e = target->def->element(input);
  if (!e || e->kind != BlockElement::Input)
    return false;
  return e->check.isEmpty() || value->def->output.isEmpty() || e->check.contains(value->def->output);
}

static bool canChain(const Block *b)
{
  return b->def->shape == BlockDefinition::Statement;
}

bool BlockModel::connectNext(Block *target, Block *block)
{
  if (!target || !block || block->parent || !canChain(block) || block->contains(target)
      || target->def->shape == BlockDefinition::Value)
    return false;
  Block *old = target->next;
  if (old)
    unlink(old);
  target->next = block;
  block->parent = target;
  block->link = Block::Next;
  if (old)
  {
    Block *tail = block->lastInChain();
    tail->next = old;
    old->parent = tail;
    old->link = Block::Next;
  }
  notify();
  return true;
}

bool BlockModel::connectStatement(Block *target, const QString &name, Block *block)
{
  const BlockElement *e = target ? target->def->element(name) : nullptr;
  if (!e || e->kind != BlockElement::Statements || !block || block->parent || !canChain(block)
      || block->contains(target))
    return false;
  Block *old = target->statements.value(name);
  if (old)
    unlink(old);
  target->statements.insert(name, block);
  block->parent = target;
  block->link = Block::Statement;
  block->linkName = name;
  if (old)
  {
    Block *tail = block->lastInChain();
    tail->next = old;
    old->parent = tail;
    old->link = Block::Next;
  }
  notify();
  return true;
}

bool BlockModel::connectInput(Block *target, const QString &name, Block *block)
{
  if (!block || block->parent || block->contains(target) || !accepts(target, name, block)
      || target->inputs.value(name))
    return false;
  target->inputs.insert(name, block);
  block->parent = target;
  block->link = Block::Input;
  block->linkName = name;
  notify();
  return true;
}

namespace
{

// calls f(block, field name) for every variable field
  template<typename F>
  void forEachVariableField(const std::vector<std::unique_ptr<Block>> &blocks, F f)
  {
    for (const auto &b : blocks)
      for (const auto &row : b->def->rows)
        for (const auto &e : row)
          if (e.kind == BlockElement::Field && e.fieldKind == BlockElement::Variable)
            f(b.get(), e.name);
  }

}

QStringList BlockModel::usedVariables() const
{
  QStringList out;
  forEachVariableField(m_blocks, [&out](Block * b, const QString & field)
  {
    const QString v = b->field(field);
    if (!v.isEmpty() && !out.contains(v))
      out << v;
  });
  return out;
}

QStringList BlockModel::variables() const
{
  QStringList out = m_variables;
  for (const QString &v : usedVariables())
    if (!out.contains(v))
      out << v;
  out.sort(Qt::CaseInsensitive);
  return out;
}

bool BlockModel::addVariable(const QString &name)
{
  if (!PythonGenerator::isIdentifier(name) || m_variables.contains(name))
    return false;
  m_variables << name;
  notify();
  return true;
}

void BlockModel::adoptUsedVariables()
{
  for (const QString &v : usedVariables())
    if (PythonGenerator::isIdentifier(v) && !m_variables.contains(v))
      m_variables << v;
}

void BlockModel::renameVariable(const QString &from, const QString &to)
{
  forEachVariableField(m_blocks, [&](Block * b, const QString & field)
  {
    if (b->field(field) == from)
      b->fields.insert(field, to);
  });
  m_variables.removeAll(from);
  if (!m_variables.contains(to))
    m_variables << to;
  notify();
}

int BlockModel::variableUses(const QString &name) const
{
  int n = 0;
  forEachVariableField(m_blocks, [&](Block * b, const QString & field)
  {
    if (b->field(field) == name)
      ++n;
  });
  return n;
}

void BlockModel::deleteVariable(const QString &name)
{
  QVector<Block *> users;
  forEachVariableField(m_blocks, [&](Block * b, const QString & field)
  {
    if (b->field(field) == name && !users.contains(b))
      users << b;
  });
  // a user may sit inside another user: remove only blocks that are still there
  for (Block *u : std::as_const(users))
  {
    bool alive = false;
    for (const auto &b : m_blocks)
      alive = alive || b.get() == u;
    if (alive)
    {
      // the blocks below it stay, they move up
      Block *next = u->next;
      Block *parent = u->parent;
      const Block::Link link = u->link;
      const QString linkName = u->linkName;
      if (next)
        unlink(next);
      removeSilent(u);
      if (next)
      {
        if (parent && link == Block::Next)
          connectNext(parent, next);
        else if (parent && link == Block::Statement)
          connectStatement(parent, linkName, next);
      }
    }
  }
  m_variables.removeAll(name);
  notify();
}

QStringList BlockModel::declaredNames(const QString &kind) const
{
  QStringList out;
  // in the order a reader sees them: stacks top to bottom, blocks in chain order
  std::function<void(const Block *)> walk = [&](const Block * b)
  {
    for (; b; b = b->next)
    {
      for (const auto &row : b->def->rows)
        for (const auto &e : row)
          if (e.kind == BlockElement::Field && e.declares == kind)
          {
            const QString v = b->field(e.name);
            if (PythonGenerator::isIdentifier(v) && !out.contains(v))
              out << v;
          }
      for (const Block *c : std::as_const(b->statements))
        walk(c);
    }
  };
  QVector<Block *> rs = roots();
  std::sort(rs.begin(), rs.end(), [](const Block * a, const Block * b)
  {
    return a->pos.y() < b->pos.y();
  });
  for (const Block *r : std::as_const(rs))
    walk(r);
  return out;
}

void BlockModel::renameReferences(const QString &kind, const QString &from, const QString &to)
{
  for (const auto &b : m_blocks)
    for (const auto &row : b->def->rows)
      for (const auto &e : row)
        if (e.kind == BlockElement::Field && e.fieldKind == BlockElement::Reference && e.refers == kind
            && b->field(e.name) == from)
          b->fields.insert(e.name, to);
  notify();
}

QVector<Block *> BlockModel::roots() const
{
  QVector<Block *> out;
  for (const auto &b : m_blocks)
    if (!b->parent)
      out << b.get();
  return out;
}

QVector<Block *> BlockModel::blocks() const
{
  QVector<Block *> out;
  for (const auto &b : m_blocks)
    out << b.get();
  return out;
}

QJsonObject BlockModel::blockJson(const Block *b) const
{
  QJsonObject o;
  o["type"] = b->def->type;
  if (!b->fields.isEmpty())
  {
    QJsonObject f;
    for (auto it = b->fields.cbegin(); it != b->fields.cend(); ++it)
      f[it.key()] = it.value();
    o["fields"] = f;
  }
  if (!b->inputs.isEmpty())
  {
    QJsonObject in;
    for (auto it = b->inputs.cbegin(); it != b->inputs.cend(); ++it)
      in[it.key()] = blockJson(it.value());
    o["inputs"] = in;
  }
  if (!b->statements.isEmpty())
  {
    QJsonObject st;
    for (auto it = b->statements.cbegin(); it != b->statements.cend(); ++it)
      st[it.key()] = blockJson(it.value());
    o["statements"] = st;
  }
  if (b->next)
    o["next"] = blockJson(b->next);
  return o;
}

QJsonObject BlockModel::toJson() const
{
  QJsonArray roots;
  for (const Block *b : this->roots())
  {
    QJsonObject o = blockJson(b);
    o["x"] = qRound(b->pos.x());
    o["y"] = qRound(b->pos.y());
    roots.append(o);
  }
  QJsonObject doc;
  doc["format"] = FormatVersion;
  doc["blocks"] = roots;
  doc["variables"] = QJsonArray::fromStringList(variables());
  return doc;
}

Block *BlockModel::blockFromJson(const QJsonObject &o, QString *error)
{
  Block *b = createSilent(o.value("type").toString());
  if (!b)
  {
    if (error) *error += tr("Unknown block type %1\n").arg(o.value("type").toString());
    return nullptr;
  }
  const QJsonObject f = o.value("fields").toObject();
  for (auto it = f.begin(); it != f.end(); ++it)
  {
    if (!b->fields.contains(it.key()))
      continue;
    const QString v = it.value().toString();
    // a dropdown keeps its default for a value not its own: the tile shows
    // what the Python does (R31 N4)
    if (const BlockElement *e = b->def->element(it.key()); e && e->fieldKind == BlockElement::Dropdown
        && std::none_of(e->options.cbegin(), e->options.cend(), [&v](const auto &option) { return option.second == v; }))
      continue;
    b->fields.insert(it.key(), v);
  }
  const QJsonObject in = o.value("inputs").toObject();
  for (auto it = in.begin(); it != in.end(); ++it)
    if (Block *c = blockFromJson(it.value().toObject(), error))
      if (!connectInput(b, it.key(), c))
        removeSilent(c);
  const QJsonObject st = o.value("statements").toObject();
  for (auto it = st.begin(); it != st.end(); ++it)
    if (Block *c = blockFromJson(it.value().toObject(), error))
      if (!connectStatement(b, it.key(), c))
        removeSilent(c);
  if (o.contains("next"))
    if (Block *c = blockFromJson(o.value("next").toObject(), error))
      if (!connectNext(b, c))
        removeSilent(c);
  return b;
}

bool BlockModel::fromJson(const QJsonObject &o, QString *error)
{
  clear();
  m_quiet = true;   // one changed() at the end, not one per block
  if (o.value("format").toInt() > FormatVersion && error)
    *error += tr("The file is from a newer version; parts may be missing.\n");
  for (const auto &v : o.value("blocks").toArray())
  {
    const QJsonObject r = v.toObject();
    if (Block *b = blockFromJson(r, error))
      b->pos = QPointF(r.value("x").toDouble(), r.value("y").toDouble());
  }
  for (const auto &v : o.value("variables").toArray())
    if (PythonGenerator::isIdentifier(v.toString()) && !m_variables.contains(v.toString()))
      m_variables << v.toString();
  adoptUsedVariables();
  m_quiet = false;
  notify();
  return !error || error->isEmpty();
}

void BlockModel::clear()
{
  for (Block *r : roots())
    removeSilent(r);
  m_variables.clear();
  m_nextId = 1;
  notify();
}

Block *BlockModel::duplicate(const Block *block, QPointF pos)
{
  QJsonObject o = blockJson(block);
  o.remove("next");
  QString error;
  Block *b = blockFromJson(o, &error);
  if (b)
  {
    b->pos = pos;
    notify();
  }
  return b;
}
