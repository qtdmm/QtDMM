// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

/// How a new script is written: two tiles, blocks or Python, as the tiles
/// of QtDMM's Add device. Blocks can become Python later, not back.
class NewScriptDlg : public QDialog
{
  Q_OBJECT
public:
  enum Choice { Blocks, Python };

  explicit NewScriptDlg(QWidget *parent = nullptr);
  Choice choice() const { return m_choice; }

private:
  Choice m_choice = Blocks;
};
