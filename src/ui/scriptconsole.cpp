// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scriptconsole.h"

#include "service/scriptrunner.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QTextCharFormat>
#include <QTime>
#include <QVBoxLayout>

ScriptConsole::ScriptConsole(QWidget *parent)
  : QWidget(parent, Qt::Window)
  , m_tabs(new QTabWidget(this))
{
  setWindowTitle(tr("Script output"));
  setObjectName("ScriptConsole");
  resize(720, 420);
  m_tabs->setTabsClosable(true);
  m_tabs->setDocumentMode(true);
  auto *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_tabs);
  connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int index)
  {
    QWidget *page = m_tabs->widget(index);
    m_tabs->removeTab(index);
    page->deleteLater();
  });
}

void ScriptConsole::addRun(ScriptRunner *runner, const QString &name, bool show)
{
  // a node (show false) restarted: its new run in place of the old one, not
  // one more tab for every restart
  int at = -1;
  if (!show)
    for (int i = 0; i < m_tabs->count(); ++i)
      if (m_tabs->tabText(i) == name && m_tabs->widget(i)->property("node").toBool())
      {
        at = i;
        QWidget *old = m_tabs->widget(i);
        m_tabs->removeTab(i);
        old->deleteLater();
        break;
      }
  auto *page = new QWidget(m_tabs);
  page->setProperty("node", !show);
  auto *text = new QPlainTextEdit(page);
  text->setObjectName("output");
  text->setReadOnly(true);
  text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  text->setMaximumBlockCount(20000);
  auto *state = new QLabel(tr("Running since %1").arg(QTime::currentTime().toString("HH:mm:ss")), page);
  auto *stop = new QPushButton(QIcon::fromTheme("process-stop"), tr("&Stop"), page);
  auto *row = new QHBoxLayout;
  row->addWidget(state, 1);
  row->addWidget(stop);
  auto *layout = new QVBoxLayout(page);
  layout->addLayout(row);
  layout->addWidget(text, 1);
  const int index = at >= 0 ? m_tabs->insertTab(at, page, name) : m_tabs->addTab(page, name);
  if (show)
    m_tabs->setCurrentIndex(index);

  QPointer<ScriptRunner> guard(runner);
  connect(stop, &QPushButton::clicked, page, [guard, stop]
  {
    if (guard)
      guard->stop();
    stop->setEnabled(false);
  });
  connect(runner, &ScriptRunner::output, page, [text](const QString &chunk, bool isError)
  {
    QTextCursor c(text->document());
    c.movePosition(QTextCursor::End);
    QTextCharFormat f;
    if (isError)
      f.setForeground(QColor(0xd0, 0x30, 0x30));
    c.insertText(chunk, f);
    text->ensureCursorVisible();
  });
  connect(runner, &ScriptRunner::finished, page, [this, page, state, stop](int code, bool crashed)
  {
    stop->setEnabled(false);
    const QString at = QTime::currentTime().toString("HH:mm:ss");
    state->setText(crashed ? tr("Stopped or crashed at %1").arg(at)
                   : code == 0 ? tr("Finished at %1").arg(at)
                               : tr("Ended with exit code %1 at %2").arg(code).arg(at));
    const int i = m_tabs->indexOf(page);
    if (i >= 0 && (crashed || code != 0))
      m_tabs->setTabIcon(i, QIcon::fromTheme("dialog-error"));
  });
  if (!show)
    return;
  QWidget::show();
  raise();
  activateWindow();
}

int ScriptConsole::runCount() const
{
  return m_tabs->count();
}

QString ScriptConsole::textOf(int index) const
{
  const QWidget *page = m_tabs->widget(index);
  const auto *text = page ? page->findChild<QPlainTextEdit *>("output") : nullptr;
  return text ? text->toPlainText() : QString();
}
