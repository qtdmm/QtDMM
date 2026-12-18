// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/findbar.h"

#include "automation/ui/codeedit.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QShortcut>
#include <QToolButton>
#include <QVBoxLayout>

FindBar::FindBar(QWidget *parent)
  : QWidget(parent)
{
  m_find = new QLineEdit(this);
  m_find->setPlaceholderText(tr("Find"));
  m_find->setClearButtonEnabled(true);
  m_replace = new QLineEdit(this);
  m_replace->setPlaceholderText(tr("Replace with"));
  m_case = new QCheckBox(tr("Match &case"), this);
  auto *next = new QToolButton(this);
  next->setText(tr("&Next"));
  auto *prev = new QToolButton(this);
  prev->setText(tr("&Previous"));
  auto *one = new QToolButton(this);
  one->setText(tr("&Replace"));
  auto *all = new QToolButton(this);
  all->setText(tr("Replace a&ll"));
  auto *close = new QToolButton(this);
  close->setIcon(QIcon::fromTheme("window-close"));
  close->setAutoRaise(true);
  close->setToolTip(tr("Close (Esc)"));
  auto *findRow = new QHBoxLayout;
  findRow->addWidget(m_find, 1);
  findRow->addWidget(prev);
  findRow->addWidget(next);
  findRow->addWidget(m_case);
  findRow->addWidget(close);
  m_replaceRow = new QWidget(this);
  auto *replaceRow = new QHBoxLayout(m_replaceRow);
  replaceRow->setContentsMargins(0, 0, 0, 0);
  replaceRow->addWidget(m_replace, 1);
  replaceRow->addWidget(one);
  replaceRow->addWidget(all);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(4, 2, 4, 2);
  layout->addLayout(findRow);
  layout->addWidget(m_replaceRow);
  QWidget::hide();   // until Ctrl+F
  connect(m_find, &QLineEdit::returnPressed, this, [this] { find(false); });
  connect(next, &QToolButton::clicked, this, [this] { find(false); });
  connect(prev, &QToolButton::clicked, this, [this] { find(true); });
  connect(one, &QToolButton::clicked, this, [this] { replace(false); });
  connect(all, &QToolButton::clicked, this, [this] { replace(true); });
  connect(close, &QToolButton::clicked, this, &FindBar::hideFind);
  connect(m_find, &QLineEdit::textChanged, this, &FindBar::markSearch);
  connect(m_case, &QCheckBox::toggled, this, &FindBar::markSearch);
  // the window's Esc, only while the bar is shown (a hidden widget's
  // shortcut does not fire)
  auto *esc = new QShortcut(Qt::Key_Escape, this);
  connect(esc, &QShortcut::activated, this, &FindBar::hideFind);
}

void FindBar::setEditor(CodeEdit *edit)
{
  if (m_edit == edit)
    return;
  if (m_edit)
    m_edit->setSearch(QString(), false);
  m_edit = edit;
  if (!m_edit)
    hide();
  markSearch();
}

void FindBar::markSearch()
{
  // only while the bar is there
  if (m_edit)
    m_edit->setSearch(isHidden() ? QString() : m_find->text(), m_case->isChecked());
}

void FindBar::showFind(bool replace)
{
  if (!m_edit)
    return;
  m_replaceRow->setVisible(replace);
  show();
  if (m_edit->textCursor().hasSelection())
    m_find->setText(m_edit->textCursor().selectedText());
  markSearch();
  m_find->setFocus();
  m_find->selectAll();
}

void FindBar::hideFind()
{
  if (isHidden())
    return;
  hide();
  markSearch();
  if (m_edit)
    m_edit->setFocus();
}

void FindBar::find(bool backwards)
{
  if (!m_edit || m_find->text().isEmpty())
    return;
  QTextDocument::FindFlags flags;
  if (backwards)
    flags |= QTextDocument::FindBackward;
  if (m_case->isChecked())
    flags |= QTextDocument::FindCaseSensitively;
  if (m_edit->find(m_find->text(), flags))
  {
    emit message(QString());
    return;
  }
  // from the other end once
  const QTextCursor before = m_edit->textCursor();
  QTextCursor c = before;
  c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
  m_edit->setTextCursor(c);
  if (m_edit->find(m_find->text(), flags))
    emit message(backwards ? tr("Search goes on at the end") : tr("Search goes on at the start"));
  else
  {
    m_edit->setTextCursor(before);
    emit message(tr("Not found: %1").arg(m_find->text()));
  }
}

void FindBar::replace(bool all)
{
  if (!m_edit || m_edit->isReadOnly() || m_find->text().isEmpty())
    return;
  const Qt::CaseSensitivity cs = m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
  if (all)
  {
    QTextCursor c(m_edit->document());
    c.beginEditBlock();
    QTextDocument::FindFlags flags;
    if (cs == Qt::CaseSensitive)
      flags |= QTextDocument::FindCaseSensitively;
    int count = 0;
    for (QTextCursor hit = m_edit->document()->find(m_find->text(), 0, flags); !hit.isNull();
         hit = m_edit->document()->find(m_find->text(), hit, flags), ++count)
      hit.insertText(m_replace->text());
    c.endEditBlock();
    emit message(tr("Places replaced: %1").arg(count));
    return;
  }
  QTextCursor c = m_edit->textCursor();
  if (c.hasSelection() && c.selectedText().compare(m_find->text(), cs) == 0)
    c.insertText(m_replace->text());
  find(false);
}
