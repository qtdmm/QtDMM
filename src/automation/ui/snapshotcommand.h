// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QUndoCommand>

class BlockModel;

/// Undo step as two workspace snapshots. The change has already happened
/// when the command is pushed, so the first redo() does nothing.
class SnapshotCommand : public QUndoCommand
{
public:
  SnapshotCommand(BlockModel *model, const QJsonObject &before, const QJsonObject &after, const QString &text);

  void undo() override;
  void redo() override;

private:
  BlockModel *m_model;
  QJsonObject m_before, m_after;
  bool m_first = true;
};
