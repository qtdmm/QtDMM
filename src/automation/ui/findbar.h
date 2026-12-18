// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QWidget>

class CodeEdit;
class QCheckBox;
class QLineEdit;

/// Find and replace for a CodeEdit, below the text, hidden until Ctrl+F
/// (find) or Ctrl+H (replace too); Esc hides it. Every place found is marked
/// while the bar is shown. Reports with message() what a status line shows.
class FindBar : public QWidget
{
  Q_OBJECT
public:
  explicit FindBar(QWidget *parent = nullptr);

  /// The text searched in; null for none (the bar hides).
  void        setEditor(CodeEdit *edit);
  /// Shows the bar, with the replace row or without; the selection is
  /// what is searched for.
  void        showFind(bool replace);
  void        hideFind();
  void        find(bool backwards);
  void        replace(bool all);

signals:
  /// A note for the status line ("not found", "goes on at the start").
  void        message(const QString &text);

private:
  void        markSearch();

  QPointer<CodeEdit> m_edit;
  QLineEdit  *m_find;
  QLineEdit  *m_replace;
  QWidget    *m_replaceRow;
  QCheckBox  *m_case;
};
