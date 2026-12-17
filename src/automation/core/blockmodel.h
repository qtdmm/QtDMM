// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "automation/core/block.h"

#include <QJsonObject>
#include <QObject>
#include <QVector>

#include <memory>
#include <vector>

class BlockRegistry;

/// The blocks of one workspace, without any GUI. Every change goes through
/// here and ends in changed(); the view follows. Saved as JSON (the
/// .blocks.json file); Python is only generated from it.
class BlockModel : public QObject
{
  Q_OBJECT
public:
  static constexpr int FormatVersion = 1;

  explicit BlockModel(const BlockRegistry *registry, QObject *parent = nullptr);
  ~BlockModel() override;

  const BlockRegistry *registry() const
  {
    return m_registry;
  }

  /// A new root block with the definition's default field values; nullptr for an unknown type.
  Block *create(const QString &type, QPointF pos = {});
  /// Removes block and everything hanging on it (inputs, statements, next chain).
  void remove(Block *block);
  /// Takes block (with its next chain) off its parent; it becomes a root at pos.
  void detach(Block *block, QPointF pos);
  void setPos(Block *block, QPointF pos);
  void setField(Block *block, const QString &name, const QString &value);

  /// Whether value may plug into target's input name (type check).
  bool accepts(const Block *target, const QString &input, const Block *value) const;
  /// Connects a detached root. Insertions keep what was there: an occupied
  /// next or statement slot goes below the inserted chain.
  bool connectNext(Block *target, Block *block);
  bool connectStatement(Block *target, const QString &name, Block *block);
  bool connectInput(Block *target, const QString &name, Block *block);

  /// The workspace's variables, sorted: the declared ones (they stay when
  /// no block uses them, as in Blockly) and any a field uses.
  QStringList variables() const;
  /// Declares a variable; false for an invalid or existing name.
  bool addVariable(const QString &name);
  /// Declares every variable a field uses (after a finished edit).
  void adoptUsedVariables();
  /// Renames a variable in the list and in every variable field.
  void renameVariable(const QString &from, const QString &to);
  /// Removes a variable and every block that uses it.
  void deleteVariable(const QString &name);
  /// How many blocks use the variable.
  int variableUses(const QString &name) const;

  /// Names declared by fields with "declares": kind (e.g. the form's parameters), in workspace order.
  QStringList declaredNames(const QString &kind) const;
  /// After a declaring field changed from one name to another: the references follow.
  void renameReferences(const QString &kind, const QString &from, const QString &to);

  QVector<Block *> roots() const;
  QVector<Block *> blocks() const;
  bool isEmpty() const
  {
    return m_blocks.empty();
  }

  QJsonObject toJson() const;
  /// Replaces the workspace; blocks of unknown types are dropped (message in error).
  bool fromJson(const QJsonObject &o, QString *error = nullptr);
  void clear();

  /// Makes a copy of block's subtree (not its next chain) as a new root.
  Block *duplicate(const Block *block, QPointF pos);

signals:
  void changed();
  void blockAdded(Block *block);
  void blockRemoved(Block *block);

private:
  void notify();
  Block *createSilent(const QString &type, int id = 0);
  void unlink(Block *block);
  void removeSilent(Block *block);
  QJsonObject blockJson(const Block *b) const;
  QStringList usedVariables() const;
  Block *blockFromJson(const QJsonObject &o, QString *error);

  const BlockRegistry *m_registry;
  std::vector<std::unique_ptr<Block>> m_blocks;
  int m_nextId = 1;
  QStringList m_variables;   ///< declared, in creation order
  bool m_quiet = false;
};
