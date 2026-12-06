// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

class QListWidget;
class QPushButton;

/// The profiles (Profiles): QtDMMs with settings of their own. Lists them,
/// the default one first, makes a new one or a copy, renames or deletes one
/// not running, and
/// opens one: brings it to the front when it runs, else starts it. Shown at
/// a second start ("Other profile...") and from the File menu.
class ProfilesDlg : public QDialog
{
  Q_OBJECT
public:
  /// @p current: the profile of this QtDMM, if one runs here (marked, not opened again).
  explicit ProfilesDlg(const QString &configDir, const QString &current, bool currentRuns, QWidget *parent = nullptr);

private:
  void        fill(const QString &select = {});
  QString     selectedId() const;
  bool        selectedRuns() const;
  void        updateButtons();
  void        newProfile();
  void        deleteProfile();
  void        duplicateProfile();
  void        renameProfile();
  /// Asks for a profile name; empty when cancelled.
  QString     askName(const QString &title, const QString &label, const QString &suggestion);
  void        openProfile();

  QString      m_configDir;
  QString      m_current;
  bool         m_currentRuns;
  QListWidget *m_list = nullptr;
  QPushButton *m_new = nullptr;
  QPushButton *m_delete = nullptr;
  QPushButton *m_duplicate = nullptr;
  QPushButton *m_rename = nullptr;
  QPushButton *m_open = nullptr;
};
