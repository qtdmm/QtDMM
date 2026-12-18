// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/newscriptdlg.h"

#include "automation/ui/tilebutton.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

NewScriptDlg::NewScriptDlg(QWidget *parent)
  : QDialog(parent)
{
  setWindowTitle(tr("New script"));
  auto *layout = new QVBoxLayout(this);
  layout->addWidget(new QLabel(tr("How do you want to write the new script?"), this));

  auto *row = new QHBoxLayout;
  row->addStretch(1);
  const struct { Choice choice; const char *icon; QString text; QString toolTip; } tiles[] = {
    { Blocks, ":/automation/script-blocks.svg", tr("&Blocks") + '\n' + tr("put together, no typing"),
      tr("Build the script from blocks; the Python is written for you") },
    { Python, ":/automation/script-python.svg", tr("&Python") + '\n' + tr("write the code"),
      tr("Write the script in Python, with QtDMM's Python package") },
  };
  for (const auto &t : tiles)
  {
    auto *button = new TileButton(this);
    button->setIcon(QIcon(QLatin1String(t.icon)));
    button->setIconSize(QSize(48, 48));
    button->setText(t.text);
    button->setToolTip(t.toolTip);
    // wide enough for the longest line in this language and font
    int width = 180;
    for (const QString &line : QString(t.text).remove('&').split('\n'))
      width = qMax(width, button->fontMetrics().horizontalAdvance(line) + 24);
    button->setFixedSize(width, 120);
    const Choice choice = t.choice;
    connect(button, &QToolButton::clicked, this, [this, choice]
    {
      m_choice = choice;
      accept();
    });
    row->addWidget(button);
  }
  row->addStretch(1);
  layout->addLayout(row);

  auto *hint = new QLabel(tr("A script of blocks can become Python later (Edit as Python, above its code), "
                             "but not the other way round."), this);
  hint->setWordWrap(true);
  hint->setEnabled(false);   // the grey of a note
  layout->addWidget(hint);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(buttons);
}
