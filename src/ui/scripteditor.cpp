// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scripteditor.h"

#include "core/settings.h"
#include "service/scriptrunner.h"
#include "ui/codeedit.h"
#include "ui/pythonhighlighter.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QProcess>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSplitter>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif

struct ScriptEditor::Tab
{
  QString        path;
  QSplitter     *page = nullptr;
  CodeEdit      *edit = nullptr;
  QTextBrowser  *output = nullptr;
  PythonHighlighter *highlighter = nullptr;
  QPointer<ScriptRunner> runner;
};

namespace
{
const QString kGeometryKey = QStringLiteral("Scripts/editor-geometry");
const QRegularExpression kTraceback(R"re(File "(.+)", line (\d+))re");

bool isDark(const QPalette &p)
{
  return p.color(QPalette::Base).lightness() < 128;
}
}

ScriptEditor::ScriptEditor(Settings *settings, Runner runner, std::function<QStringList()> deviceNames, QWidget *parent)
  : QMainWindow(parent, Qt::Window)
  , m_settings(settings)
  , m_runner(std::move(runner))
  , m_deviceNames(std::move(deviceNames))
  , m_tabs(new QTabWidget(this))
  , m_watcher(new QFileSystemWatcher(this))
{
  setObjectName("ScriptEditor");
  setWindowTitle(tr("Script editor"));
  resize(900, 700);
  m_tabs->setTabsClosable(true);
  m_tabs->setDocumentMode(true);
  m_tabs->setMovable(true);
  connect(m_tabs, &QTabWidget::tabCloseRequested, this, &ScriptEditor::closeTab);
  connect(m_tabs, &QTabWidget::currentChanged, this, [this]
  {
    const Tab *t = current();
    const bool running = t && t->runner && t->runner->isRunning();
    m_runAction->setEnabled(t && !running);
    m_stopAction->setEnabled(running);
    setWindowTitle(t ? tr("%1 - Script editor").arg(QFileInfo(t->path).fileName()) : tr("Script editor"));
  });
  connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &ScriptEditor::fileChanged);

  // the find bar below the tabs, hidden until Ctrl+F
  m_findBar = new QWidget(this);
  m_find = new QLineEdit(m_findBar);
  m_find->setPlaceholderText(tr("Find"));
  m_find->setClearButtonEnabled(true);
  m_replace = new QLineEdit(m_findBar);
  m_replace->setPlaceholderText(tr("Replace with"));
  m_case = new QCheckBox(tr("Match &case"), m_findBar);
  auto *next = new QToolButton(m_findBar);
  next->setText(tr("&Next"));
  auto *prev = new QToolButton(m_findBar);
  prev->setText(tr("&Previous"));
  auto *one = new QToolButton(m_findBar);
  one->setText(tr("&Replace"));
  auto *all = new QToolButton(m_findBar);
  all->setText(tr("Replace a&ll"));
  auto *hide = new QToolButton(m_findBar);
  hide->setIcon(QIcon::fromTheme("window-close"));
  hide->setAutoRaise(true);
  auto *findRow = new QHBoxLayout;
  findRow->addWidget(m_find, 1);
  findRow->addWidget(prev);
  findRow->addWidget(next);
  findRow->addWidget(m_case);
  findRow->addWidget(hide);
  m_replaceRow = new QWidget(m_findBar);
  auto *replaceRow = new QHBoxLayout(m_replaceRow);
  replaceRow->setContentsMargins(0, 0, 0, 0);
  replaceRow->addWidget(m_replace, 1);
  replaceRow->addWidget(one);
  replaceRow->addWidget(all);
  auto *findLayout = new QVBoxLayout(m_findBar);
  findLayout->setContentsMargins(4, 2, 4, 2);
  findLayout->addLayout(findRow);
  findLayout->addWidget(m_replaceRow);
  m_findBar->hide();
  connect(m_find, &QLineEdit::returnPressed, this, [this] { find(false); });
  connect(next, &QToolButton::clicked, this, [this] { find(false); });
  connect(prev, &QToolButton::clicked, this, [this] { find(true); });
  connect(one, &QToolButton::clicked, this, [this] { replace(false); });
  connect(all, &QToolButton::clicked, this, [this] { replace(true); });
  connect(hide, &QToolButton::clicked, m_findBar, &QWidget::hide);

  auto *central = new QWidget(this);
  auto *layout = new QVBoxLayout(central);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(m_tabs, 1);
  layout->addWidget(m_findBar);
  setCentralWidget(central);

  // Save | Run Stop | Find | Device (arrow: the
  // devices) | External editor; text as on the main toolbar (setToolButtonStyle)
  QToolBar *bar = addToolBar(tr("Script"));
  bar->setObjectName("ScriptToolBar");
  bar->setMovable(false);
  bar->setFloatable(false);
  QAction *saveAction = bar->addAction(QIcon::fromTheme("document-save"), tr("&Save"), this, [this] { save(); });
  saveAction->setShortcut(QKeySequence::Save);
  bar->addSeparator();
  m_runAction = bar->addAction(QIcon::fromTheme("media-playback-start"), tr("R&un"), this, [this] { run(); });
  m_runAction->setShortcut(Qt::Key_F5);
  m_runAction->setToolTip(tr("Saves and runs the script (F5)"));
  m_stopAction = bar->addAction(QIcon::fromTheme("process-stop"), tr("S&top"), this, &ScriptEditor::stop);
  m_stopAction->setEnabled(false);
  bar->addSeparator();
  QAction *findAction = bar->addAction(QIcon::fromTheme("edit-find"), tr("&Find"), this, [this] { showFind(false); });
  findAction->setShortcut(QKeySequence::Find);
  QAction *replaceAction = new QAction(tr("Replace"), this);
  replaceAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
  connect(replaceAction, &QAction::triggered, this, [this] { showFind(true); });
  addAction(replaceAction);
  bar->addSeparator();
  // the open devices, filled as the menu opens
  auto *deviceMenu = new QMenu(this);
  connect(deviceMenu, &QMenu::aboutToShow, this, [this, deviceMenu] { fillDeviceMenu(deviceMenu); });
  QAction *deviceAction = bar->addAction(QIcon::fromTheme("insert-text"), tr("&Device"));
  deviceAction->setToolTip(tr("Inserts qd.device(\"...\") with the name of an open device"));
  deviceAction->setMenu(deviceMenu);
  if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(deviceAction)))
    button->setPopupMode(QToolButton::InstantPopup);
  bar->addSeparator();
  bar->addAction(QIcon::fromTheme("document-edit"), tr("&External editor"), this, [this]
  {
    if (const Tab *t = current())
      openExternally(t->path);
  })->setToolTip(tr("Opens the file in the system's editor; changes there are read here again"));

  const QByteArray geometry = QByteArray::fromBase64(m_settings->getString(kGeometryKey).toLatin1());
  if (!geometry.isEmpty())
    restoreGeometry(geometry);
}

ScriptEditor::Tab *ScriptEditor::tabOf(int index) const
{
  const QWidget *page = m_tabs->widget(index);
  for (Tab *t : m_open)
    if (t->page == page)
      return t;
  return nullptr;
}

ScriptEditor::Tab *ScriptEditor::current() const
{
  return tabOf(m_tabs->currentIndex());
}

CodeEdit *ScriptEditor::currentEdit() const
{
  const Tab *t = current();
  return t ? t->edit : nullptr;
}

QTextBrowser *ScriptEditor::currentOutput() const
{
  const Tab *t = current();
  return t ? t->output : nullptr;
}

int ScriptEditor::fileCount() const
{
  return int(m_open.size());
}

QString ScriptEditor::currentPath() const
{
  const Tab *t = current();
  return t ? t->path : QString();
}

bool ScriptEditor::open(const QString &path)
{
  const QString abs = QFileInfo(path).absoluteFilePath();
  for (Tab *t : std::as_const(m_open))
    if (t->path == abs)
    {
      m_tabs->setCurrentWidget(t->page);
      show();
      raise();
      activateWindow();
      return true;
    }
  QFile f(abs);
  if (!f.open(QIODevice::ReadOnly))
  {
    QMessageBox::warning(this, tr("Script editor"), tr("Could not read %1.").arg(QDir::toNativeSeparators(abs)));
    return false;
  }
  auto *t = new Tab;
  t->path = abs;
  t->page = new QSplitter(Qt::Vertical, m_tabs);
  t->edit = new CodeEdit(t->page);
  t->edit->setPlainText(QString::fromUtf8(f.readAll()));
  t->edit->document()->setModified(false);
  t->edit->setReadOnly(!QFileInfo(abs).isWritable());
  t->highlighter = new PythonHighlighter(t->edit->document());
  t->highlighter->setDark(isDark(palette()));
  t->output = new QTextBrowser(t->page);
  t->output->setOpenLinks(false);
  t->output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  t->output->document()->setMaximumBlockCount(20000);   // as the console: a script printing for hours
  t->output->hide();   // until it runs
  t->page->addWidget(t->edit);
  t->page->addWidget(t->output);
  t->page->setStretchFactor(0, 3);
  t->page->setStretchFactor(1, 1);
  connect(t->output, &QTextBrowser::anchorClicked, this, [this, t](const QUrl &url)
  {
    // line:<n> in this file, else the file at a line
    if (url.scheme() == "line")
      t->edit->goToLine(url.path().toInt());
    else if (url.isLocalFile() && open(url.toLocalFile()))
      if (CodeEdit *e = currentEdit())
        e->goToLine(url.fragment().toInt());
  });
  connect(t->edit->document(), &QTextDocument::modificationChanged, this, [this, t] { updateTitle(t); });
  m_open << t;
  m_tabs->setCurrentIndex(m_tabs->addTab(t->page, QFileInfo(abs).fileName()));
  m_tabs->setTabToolTip(m_tabs->indexOf(t->page), QDir::toNativeSeparators(abs));
  updateTitle(t);
  m_watcher->addPath(abs);
  show();
  raise();
  activateWindow();
  t->edit->setFocus();
  return true;
}

void ScriptEditor::updateTitle(Tab *tab)
{
  const int i = m_tabs->indexOf(tab->page);
  if (i < 0)
    return;
  QString title = QFileInfo(tab->path).fileName();
  if (tab->edit->isReadOnly())
    title += " " + tr("(read only)");
  m_tabs->setTabText(i, (tab->edit->document()->isModified() ? "*" : "") + title.replace('&', "&&"));
}

bool ScriptEditor::save()
{
  Tab *t = current();
  return t && saveTab(t);
}

bool ScriptEditor::saveTab(Tab *tab)
{
  if (tab->edit->isReadOnly())
    return !tab->edit->document()->isModified();
  QSaveFile f(tab->path);
  if (!f.open(QIODevice::WriteOnly) || f.write(tab->edit->toPlainText().toUtf8()) < 0 || !f.commit())
  {
    QMessageBox::warning(this, tr("Script editor"),
                         tr("Could not save %1: %2").arg(QDir::toNativeSeparators(tab->path), f.errorString()));
    return false;
  }
  tab->edit->document()->setModified(false);
  // QSaveFile replaces the file: watch the new one
  m_watcher->removePath(tab->path);
  m_watcher->addPath(tab->path);
  Q_EMIT saved(tab->path);
  return true;
}

bool ScriptEditor::maySave(Tab *tab)
{
  if (!tab->edit->document()->isModified())
    return true;
  m_tabs->setCurrentWidget(tab->page);
  const auto answer = QMessageBox::question(this, tr("Script editor"),
                                            tr("%1 has changed. Save it?").arg(QFileInfo(tab->path).fileName()),
                                            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
  if (answer == QMessageBox::Cancel)
    return false;
  return answer == QMessageBox::Discard || saveTab(tab);
}

void ScriptEditor::discard(const QString &path)
{
  const QString abs = QFileInfo(path).absoluteFilePath();
  for (int i = 0; i < m_tabs->count(); ++i)
    if (Tab *t = tabOf(i); t && QFileInfo(t->path).absoluteFilePath() == abs)
    {
      t->edit->document()->setModified(false);
      closeTab(i);
      // the last one deleted: no empty editor stays behind
      if (m_tabs->count() == 0)
        close();
      return;
    }
}

void ScriptEditor::closeTab(int index)
{
  Tab *t = tabOf(index);
  if (!t || !maySave(t))
    return;
  // a running script runs on: Stop stays in the Scripts menu
  m_watcher->removePath(t->path);
  m_open.removeOne(t);
  m_tabs->removeTab(index);
  t->page->deleteLater();
  delete t;
}

void ScriptEditor::closeEvent(QCloseEvent *event)
{
  for (Tab *t : std::as_const(m_open))
    if (!maySave(t))
    {
      event->ignore();
      return;
    }
  // closed without saving: those changes go
  for (Tab *t : std::as_const(m_open))
    t->edit->document()->setModified(false);
  m_settings->setString(kGeometryKey, QString::fromLatin1(saveGeometry().toBase64()));
  m_settings->save();
  while (m_tabs->count() > 0)
    closeTab(0);
  event->accept();
}

void ScriptEditor::fileChanged(const QString &path)
{
  for (Tab *t : std::as_const(m_open))
  {
    if (t->path != path)
      continue;
    // an editor that replaces the file: watch it again
    if (QFileInfo::exists(path) && !m_watcher->files().contains(path))
      m_watcher->addPath(path);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
      return;
    const QString text = QString::fromUtf8(f.readAll());
    if (text == t->edit->toPlainText())   // our own save
      return;
    if (t->edit->document()->isModified()
        && QMessageBox::question(this, tr("Script editor"),
                                 tr("%1 was changed outside and here. Load the other version and lose the changes here?")
                                   .arg(QFileInfo(path).fileName())) != QMessageBox::Yes)
      return;
    const int line = t->edit->textCursor().blockNumber() + 1;
    t->edit->setPlainText(text);
    t->edit->document()->setModified(false);
    t->edit->goToLine(line);
    return;
  }
}

void ScriptEditor::run()
{
  Tab *t = current();
  if (!t || (t->runner && t->runner->isRunning()))
    return;
  if (t->edit->document()->isModified() && !saveTab(t))
    return;
  const QString path = t->path;
  m_runner(path, [this, t, path](ScriptRunner *runner) { attachRun(t, path, runner); });
}

void ScriptEditor::attachRun(Tab *t, const QString &path, ScriptRunner *runner)
{
  // the tab may have gone while the form was asked for
  if (!runner || !m_open.contains(t) || t->path != path)
    return;
  t->runner = runner;
  t->output->clear();
  t->output->show();
  m_runAction->setEnabled(false);
  m_stopAction->setEnabled(true);
  connect(runner, &ScriptRunner::output, t->output, [this, t](const QString &text, bool isError) { appendOutput(t, text, isError); });
  connect(runner, &ScriptRunner::finished, t->output, [this, t](int code, bool crashed)
  {
    const QString end = crashed ? tr("Stopped or crashed.") : tr("Ended with exit code %1.").arg(code);
    t->output->append(QString("<p style=\"color:gray\">%1</p>").arg(end.toHtmlEscaped()));
    if (t == current())
    {
      m_runAction->setEnabled(true);
      m_stopAction->setEnabled(false);
    }
  });
}

void ScriptEditor::stop()
{
  if (Tab *t = current(); t && t->runner)
    t->runner->stop();
}

bool ScriptEditor::openExternally(const QString &path)
{
#ifdef Q_OS_WIN
  // a .py's default action is Python: the verb "edit", Notepad without one
  const std::wstring file = QDir::toNativeSeparators(path).toStdWString();
  if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"edit", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32)
    return true;
  return QProcess::startDetached("notepad.exe", { QDir::toNativeSeparators(path) });
#else
  return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
#endif
}

int ScriptEditor::tracebackLine(const QString &line, const QString &file)
{
  const QRegularExpressionMatch m = kTraceback.match(line);
  if (!m.hasMatch())
    return 0;
  const QFileInfo a(m.captured(1)), b(file);
  const bool same = a.absoluteFilePath() == b.absoluteFilePath()
                    || (a.exists() && b.exists() && a.canonicalFilePath() == b.canonicalFilePath());
  return same ? m.captured(2).toInt() : 0;
}

void ScriptEditor::appendOutput(Tab *tab, const QString &text, bool isError)
{
  // whole lines: a traceback's "File ..., line n" becomes a link
  QTextCursor c(tab->output->document());
  c.movePosition(QTextCursor::End);
  const QStringList lines = QString(text).remove('\r').split('\n');
  for (int i = 0; i < lines.size(); ++i)
  {
    if (i > 0)
      c.insertBlock();
    const QString &line = lines[i];
    QTextCharFormat f;
    if (isError)
      f.setForeground(QColor(0xd0, 0x30, 0x30));
    const QRegularExpressionMatch m = kTraceback.match(line);
    if (m.hasMatch())
    {
      const int n = tracebackLine(line, tab->path);
      c.insertText(line.left(m.capturedStart()), f);
      QTextCharFormat link = f;
      link.setAnchor(true);
      link.setFontUnderline(true);
      QUrl url = QUrl::fromLocalFile(m.captured(1));
      url.setFragment(m.captured(2));
      link.setAnchorHref(n > 0 ? QString("line:%1").arg(n) : url.toString());
      c.insertText(m.captured(0), link);
      c.insertText(line.mid(m.capturedEnd()), f);
    }
    else
      c.insertText(line, f);
  }
  tab->output->ensureCursorVisible();
}

void ScriptEditor::showFind(bool replace)
{
  m_replaceRow->setVisible(replace);
  m_findBar->show();
  if (const CodeEdit *e = currentEdit(); e && e->textCursor().hasSelection())
    m_find->setText(e->textCursor().selectedText());
  m_find->setFocus();
  m_find->selectAll();
}

void ScriptEditor::find(bool backwards)
{
  CodeEdit *e = currentEdit();
  if (!e || m_find->text().isEmpty())
    return;
  QTextDocument::FindFlags flags;
  if (backwards)
    flags |= QTextDocument::FindBackward;
  if (m_case->isChecked())
    flags |= QTextDocument::FindCaseSensitively;
  if (!e->find(m_find->text(), flags))
  {
    // from the other end once
    QTextCursor c = e->textCursor();
    c.movePosition(backwards ? QTextCursor::End : QTextCursor::Start);
    e->setTextCursor(c);
    e->find(m_find->text(), flags);
  }
}

void ScriptEditor::replace(bool all)
{
  CodeEdit *e = currentEdit();
  if (!e || e->isReadOnly() || m_find->text().isEmpty())
    return;
  const Qt::CaseSensitivity cs = m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
  if (all)
  {
    QTextCursor c(e->document());
    c.beginEditBlock();
    QTextDocument::FindFlags flags;
    if (cs == Qt::CaseSensitive)
      flags |= QTextDocument::FindCaseSensitively;
    for (QTextCursor hit = e->document()->find(m_find->text(), 0, flags); !hit.isNull();
         hit = e->document()->find(m_find->text(), hit, flags))
      hit.insertText(m_replace->text());
    c.endEditBlock();
    return;
  }
  QTextCursor c = e->textCursor();
  if (c.hasSelection() && c.selectedText().compare(m_find->text(), cs) == 0)
    c.insertText(m_replace->text());
  find(false);
}

void ScriptEditor::fillDeviceMenu(QMenu *menu)
{
  menu->clear();
  const QStringList names = m_deviceNames ? m_deviceNames() : QStringList();
  for (const QString &n : names)
    connect(menu->addAction(QString(n).replace('&', "&&")), &QAction::triggered, this, [this, n]
    {
      if (CodeEdit *e = currentEdit())
        e->insertPlainText(QString("qd.device(\"%1\")").arg(n));
    });
  if (names.isEmpty())
    menu->addAction(tr("No device open"))->setEnabled(false);
}
