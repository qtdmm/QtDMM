// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/snapshotcommand.h"

#include "automation/core/blockmodel.h"

SnapshotCommand::SnapshotCommand(BlockModel *model, const QJsonObject &before, const QJsonObject &after,
                                 const QString &text)
  : QUndoCommand(text), m_model(model), m_before(before), m_after(after)
{
}

void SnapshotCommand::undo()
{
  m_model->fromJson(m_before);
}

void SnapshotCommand::redo()
{
  if (m_first)
  {
    m_first = false;
    return;
  }
  m_model->fromJson(m_after);
}
