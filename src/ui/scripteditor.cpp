// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scripteditor.h"

#include "core/safefile.h"
#include "core/settings.h"
#include "service/scriptlibrary.h"
#include "service/scriptrunner.h"
#include "automation/core/blockregistry.h"
#include "automation/core/blockmodel.h"
#include "automation/core/pythongenerator.h"
#include "automation/ui/automation.h"
#include "automation/ui/automationdocument.h"
#include "automation/ui/workspaceview.h"
#include "automation/ui/codeedit.h"
#include "automation/ui/findbar.h"
#include "ui/plaintext.h"
#include "automation/ui/pythonhighlighter.h"

#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QProcess>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSplitter>
#include <QStatusBar>
#include <QStringDecoder>
#include <QTabBar>
#include <QTabWidget>
#include <QUndoStack>
#include <QTextBrowser>
#include <QTimer>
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
  CodeEdit      *edit = nullptr;    ///< null in a tab of blocks
  AutomationDocument *blocks = nullptr;   ///< a .blocks.json, else null
  QTextBrowser  *output = nullptr;
  PythonHighlighter *highlighter = nullptr;
  QPointer<ScriptRunner> runner;
  bool           crlf = false;      ///< the file's lines end with CR LF (kept)
  bool           isUtf8 = true;     ///< else only to read: saving would spoil it
  QString        runPython;         ///< blocks: the x.py of the last F5
  QVector<int>   runLines;          ///< blocks: block id of each line of its code
};

namespace
{
const QString kGeometryKey = QStringLiteral("Scripts/editor-geometry");
const QString kZoomKey = QStringLiteral("Scripts/editor-zoom");
constexpr int kMinZoom = 50;
constexpr int kMaxZoom = 300;
constexpr int kZoomStep = 10;
constexpr int kMessageMs = 4000;
const QString kBlocksSuffix = QStringLiteral(".blocks.json");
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
    setWindowTitle(t ? tr("%1 - Script editor").arg(QFileInfo(t->path).fileName()) : tr("Script editor"));
    if (m_findBar)
      m_findBar->setEditor(t ? t->edit : nullptr);
    updateActions();
    updateStatus();
  });
  connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &ScriptEditor::fileChanged);

  m_zoom = qBound(kMinZoom, m_settings->getInt(kZoomKey, 100), kMaxZoom);
  m_findBar = new FindBar(this);
  connect(m_findBar, &FindBar::message, this, [this](const QString &text)
  {
    if (text.isEmpty())
      statusBar()->clearMessage();
    else
      statusBar()->showMessage(text, kMessageMs);
  });
  auto *central = new QWidget(this);
  auto *layout = new QVBoxLayout(central);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(m_tabs, 1);
  layout->addWidget(m_findBar);
  setCentralWidget(central);

  buildToolBar();
  buildMenus();
  buildStatusBar();
  applyOptions();
  updateActions();

  const QByteArray geometry = QByteArray::fromBase64(m_settings->getString(kGeometryKey).toLatin1());
  if (!geometry.isEmpty())
    restoreGeometry(geometry);
}

void ScriptEditor::buildToolBar()
{
  // Save | Run Stop | Find | Device (arrow: the
  // devices) | External editor; text as on the main toolbar (setToolButtonStyle)
  QToolBar *bar = addToolBar(tr("Script"));
  bar->setObjectName("ScriptToolBar");
  bar->setMovable(false);
  bar->setFloatable(false);
  m_saveAction = bar->addAction(QIcon::fromTheme("document-save"), tr("&Save"), this, [this] { save(); });
  m_saveAction->setShortcut(QKeySequence::Save);
  bar->addSeparator();
  m_runAction = bar->addAction(QIcon::fromTheme("media-playback-start"), tr("R&un"), this, [this] { run(); });
  m_runAction->setShortcut(Qt::Key_F5);
  m_runAction->setToolTip(tr("Saves and runs the script (F5)"));
  m_stopAction = bar->addAction(QIcon::fromTheme("process-stop"), tr("S&top"), this, &ScriptEditor::stop);
  m_stopAction->setEnabled(false);
  bar->addSeparator();
  m_findAction = bar->addAction(QIcon::fromTheme("edit-find"), tr("&Find"), this, [this] { m_findBar->showFind(false); });
  m_findAction->setShortcut(QKeySequence::Find);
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
  m_externalAction = bar->addAction(QIcon::fromTheme("document-edit"), tr("&External editor"), this, [this]
  {
    if (const Tab *t = current())
      openExternally(t->path);
  });
  m_externalAction->setToolTip(tr("Opens the file in the system's editor; changes there are read here again"));
}

void ScriptEditor::buildMenus()
{
  QMenu *file = menuBar()->addMenu(tr("&File"));
  file->addAction(QIcon::fromTheme("document-new"), tr("&New..."), QKeySequence(Qt::CTRL | Qt::Key_N), this, &ScriptEditor::newRequested);
  file->addAction(QIcon::fromTheme("document-open"), tr("&Open..."), QKeySequence(Qt::CTRL | Qt::Key_O), this, &ScriptEditor::chooseFile);
  file->addSeparator();
  file->addAction(m_saveAction);
  m_tabActions << file->addAction(QIcon::fromTheme("document-save-as"), tr("Save &as..."), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S),
                                  this, &ScriptEditor::chooseSaveAs);
  m_blockActions << m_tabActions.last();
  m_tabActions << file->addAction(tr("Save a&ll"), this, &ScriptEditor::saveAll);
  m_blockActions << m_tabActions.last();
  file->addSeparator();
  file->addAction(m_externalAction);
  file->addSeparator();
  m_tabActions << file->addAction(QIcon::fromTheme("window-close"), tr("&Close tab"), QKeySequence(Qt::CTRL | Qt::Key_W), this,
                                  [this] { closeTab(m_tabs->currentIndex()); });
  m_blockActions << m_tabActions.last();

  // the text takes undo, copy and paste by their keys itself, also the
  // fields of the find bar: here for the mouse, the keys as a reminder
  QMenu *edit = menuBar()->addMenu(tr("&Edit"));
  // in a tab of blocks: its undo stack
  const auto undoRedo = [this, edit](const QString &text, const QKeySequence &key, bool redo)
  {
    QAction *a = edit->addAction(text, key, this, [this, redo]
    {
      if (const Tab *t = current(); t && t->blocks)
        redo ? t->blocks->undoStack()->redo() : t->blocks->undoStack()->undo();
      else if (CodeEdit *e = currentEdit())
        redo ? e->redo() : e->undo();
    });
    m_changeActions << a;
    m_blockActions << a;
  };
  undoRedo(tr("&Undo"), QKeySequence::Undo, false);
  undoRedo(tr("&Redo"), QKeySequence::Redo, true);
  edit->addSeparator();
  editAction(edit, tr("Cu&t"), QKeySequence::Cut, &CodeEdit::cut);
  editAction(edit, tr("&Copy"), QKeySequence::Copy, [this](CodeEdit *e)
  {
    // from the output when that is where the selection was made
    if (const Tab *t = current(); t && t->output->hasFocus())
      t->output->copy();
    else
      e->copy();
  }, false);
  editAction(edit, tr("&Paste"), QKeySequence::Paste, &CodeEdit::paste);
  editAction(edit, tr("Select &all"), QKeySequence::SelectAll, &CodeEdit::selectAll, false);
  edit->addSeparator();
  edit->addAction(m_findAction);
  editAction(edit, tr("Find &next"), Qt::Key_F3, [this](CodeEdit *) { m_findBar->find(false); }, false);
  editAction(edit, tr("Find pre&vious"), Qt::SHIFT | Qt::Key_F3, [this](CodeEdit *) { m_findBar->find(true); }, false);
  editAction(edit, tr("R&eplace..."), Qt::CTRL | Qt::Key_H, [this](CodeEdit *) { m_findBar->showFind(true); });
  editAction(edit, tr("&Go to line..."), Qt::CTRL | Qt::Key_G, [this](CodeEdit *) { chooseLine(); }, false);
  edit->addSeparator();
  editAction(edit, tr("C&omment in or out"), Qt::CTRL | Qt::Key_Slash, &CodeEdit::toggleComment);
  editAction(edit, tr("&Duplicate line"), Qt::CTRL | Qt::Key_D, &CodeEdit::duplicateLines);
  editAction(edit, tr("&Move line up"), Qt::ALT | Qt::Key_Up, [](CodeEdit *e) { e->moveLines(true); });
  editAction(edit, tr("Move line do&wn"), Qt::ALT | Qt::Key_Down, [](CodeEdit *e) { e->moveLines(false); });

  QMenu *view = menuBar()->addMenu(tr("&View"));
  QAction *larger = view->addAction(tr("&Larger"), this, [this] { setZoom(m_zoom + kZoomStep); });
  larger->setShortcuts({ QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal) });
  view->addAction(tr("&Smaller"), QKeySequence(Qt::CTRL | Qt::Key_Minus), this, [this] { setZoom(m_zoom - kZoomStep); });
  view->addAction(tr("&Normal size"), QKeySequence(Qt::CTRL | Qt::Key_0), this, [this] { setZoom(100); });
  view->addSeparator();
  const auto addOption = [this, view](const QString &text, bool EditorOptions::*option)
  {
    QAction *a = view->addAction(text);
    a->setCheckable(true);
    connect(a, &QAction::toggled, this, [this, option](bool on)
    {
      m_options.*option = on;
      m_options.store(m_settings);
      m_settings->save();
      applyOptions();
      Q_EMIT optionsChanged();
    });
    return a;
  };
  m_wrapAction = addOption(tr("&Wrap long lines"), &EditorOptions::wrap);
  m_whitespaceAction = addOption(tr("Show &blanks"), &EditorOptions::whitespace);
  view->addSeparator();
  m_outputAction = view->addAction(tr("&Output"));
  m_outputAction->setCheckable(true);
  m_tabActions << m_outputAction;
  m_blockActions << m_outputAction;   // blocks run too
  connect(m_outputAction, &QAction::triggered, this, [this](bool on)
  {
    if (const Tab *t = current())
      t->output->setVisible(on);
  });
  view->addSeparator();
  // no role: macOS would move it into the application menu as QtDMM's settings
  view->addAction(tr("&Editor settings..."), this, &ScriptEditor::settingsRequested)->setMenuRole(QAction::NoRole);

  QMenu *script = menuBar()->addMenu(tr("&Script"));
  script->addAction(m_runAction);
  script->addAction(m_stopAction);
  m_tabActions << m_findAction << m_externalAction;
  m_changeActions << m_saveAction;
  m_blockActions << m_saveAction;
}

QAction *ScriptEditor::editAction(QMenu *menu, const QString &text, const QKeySequence &key, std::function<void(CodeEdit *)> work,
                                  bool changes)
{
  QAction *a = menu->addAction(text, key, this, [this, work = std::move(work)]
  {
    if (CodeEdit *e = currentEdit())
      work(e);
  });
  (changes ? m_changeActions : m_tabActions) << a;
  return a;
}

void ScriptEditor::buildStatusBar()
{
  const auto addButton = [this](const QString &tip)
  {
    auto *b = new QToolButton(this);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setToolTip(tip);
    statusBar()->addPermanentWidget(b);
    return b;
  };
  m_position = addButton(tr("Go to line (Ctrl+G)"));
  connect(m_position, &QToolButton::clicked, this, &ScriptEditor::chooseLine);
  m_insertMode = addButton(tr("Insert or overwrite (Ins)"));
  connect(m_insertMode, &QToolButton::clicked, this, [this] { setOverwrite(!m_overwrite); });
  m_lineEnds = new QLabel(this);
  m_lineEnds->setToolTip(tr("How the file ends its lines; kept when saving"));
  statusBar()->addPermanentWidget(m_lineEnds);
  m_encoding = new QLabel(this);
  statusBar()->addPermanentWidget(m_encoding);
  m_zoomButton = addButton(tr("Size of the text; a click sets it back to 100 %"));
  connect(m_zoomButton, &QToolButton::clicked, this, [this] { setZoom(100); });
}

void ScriptEditor::updateActions()
{
  const Tab *t = current();
  const bool running = t && t->runner && t->runner->isRunning();
  m_runAction->setEnabled(t && !running);
  m_stopAction->setEnabled(running);
  for (QAction *a : std::as_const(m_tabActions))
    a->setEnabled(t && (!t->blocks || m_blockActions.contains(a)));
  for (QAction *a : std::as_const(m_changeActions))
    a->setEnabled(t && (t->blocks ? m_blockActions.contains(a) : !t->edit->isReadOnly()));
  if (t && t->blocks)
  {
    const QUndoStack *undo = t->blocks->undoStack();
    for (QAction *a : std::as_const(m_blockActions))
      if (a->shortcut() == QKeySequence::Undo || a->shortcut() == QKeySequence::Redo)
        a->setEnabled(a->shortcut() == QKeySequence::Undo ? undo->canUndo() : undo->canRedo());
  }
  // isHidden(): also right while the window itself is not shown
  m_outputAction->setChecked(t && !t->output->isHidden());
}

void ScriptEditor::updateStatus()
{
  const Tab *t = current();
  for (QWidget *w : std::initializer_list<QWidget *>{ m_position, m_insertMode, m_lineEnds, m_encoding })
    w->setVisible(t && t->edit);
  m_zoomButton->setText(tr("%1 %").arg(m_zoom));
  if (!t || !t->edit)
    return;
  const QTextCursor c = t->edit->textCursor();
  QString position = tr("Line %1, column %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1);
  if (c.hasSelection())
    position += " " + tr("(%1 selected)").arg(c.selectionEnd() - c.selectionStart());
  m_position->setText(position);
  m_insertMode->setText(m_overwrite ? tr("OVR", "overwrite mode") : tr("INS", "insert mode"));
  m_lineEnds->setText(t->crlf ? "CRLF" : "LF");
  m_encoding->setText(t->isUtf8 ? QStringLiteral("UTF-8") : tr("not UTF-8"));
  m_encoding->setToolTip(t->isUtf8 ? QString() : tr("Read only: saving would change the characters that are not UTF-8"));
}

void ScriptEditor::setOverwrite(bool on)
{
  m_overwrite = on;
  for (const Tab *t : std::as_const(m_open))
    if (t->edit)
      t->edit->setOverwriteMode(on);
  updateStatus();
}

void ScriptEditor::setZoom(int percent)
{
  m_zoom = qBound(kMinZoom, percent, kMaxZoom);
  m_settings->setInt(kZoomKey, m_zoom);   // written with the window's geometry
  for (const Tab *t : std::as_const(m_open))
    applyView(t);
  updateStatus();
}

void ScriptEditor::applyView(const Tab *tab)
{
  if (tab->edit)
    m_options.applyTo(tab->edit, m_zoom);
  tab->output->setFont(m_options.font(m_zoom));
}

void ScriptEditor::applyOptions()
{
  m_options = EditorOptions::load(m_settings);
  for (QAction *a : { m_wrapAction, m_whitespaceAction })
  {
    const QSignalBlocker block(a);
    a->setChecked(a == m_wrapAction ? m_options.wrap : m_options.whitespace);
  }
  for (const Tab *t : std::as_const(m_open))
    applyView(t);
  updateStatus();
}

void ScriptEditor::chooseFile()
{
  const Tab *t = current();
  const QString dir = t ? QFileInfo(t->path).path() : m_folder ? m_folder() : QString();
  const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Open script"), dir, tr("Scripts (*.py *.pyw *.blocks.json);;Python scripts (*.py *.pyw);;Blocks (*.blocks.json);;All files (*)"));
  for (const QString &path : paths)
    open(path);
}

void ScriptEditor::chooseSaveAs()
{
  const Tab *t = current();
  if (!t)
    return;
  // a read-only one is an example: its copy goes to the own scripts
  QString path = t->path;
  if (t->edit && t->edit->isReadOnly() && m_folder)
    path = QDir(m_folder()).filePath(QFileInfo(path).fileName());
  QDir().mkpath(QFileInfo(path).path());
  QFileDialog dialog(this, tr("Save script as"), QFileInfo(path).path(),
                     t->blocks ? tr("Blocks (*.blocks.json)") : tr("Python scripts (*.py *.pyw);;All files (*)"));
  dialog.setAcceptMode(QFileDialog::AcceptSave);
  dialog.setDefaultSuffix(t->blocks ? "blocks.json" : "py");
  dialog.selectFile(QFileInfo(path).fileName());
  if (dialog.exec() == QDialog::Accepted)
    saveAs(dialog.selectedFiles().value(0));
}

void ScriptEditor::chooseLine()
{
  CodeEdit *e = currentEdit();
  if (!e)
    return;
  bool ok = false;
  const int line = QInputDialog::getInt(this, tr("Go to line"), tr("Line (1 to %1):").arg(e->blockCount()),
                                        e->textCursor().blockNumber() + 1, 1, e->blockCount(), 1, &ok);
  if (ok)
    e->goToLine(line);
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

AutomationDocument *ScriptEditor::currentBlocks() const
{
  const Tab *t = current();
  return t ? t->blocks : nullptr;
}

bool ScriptEditor::isModified(const Tab *tab) const
{
  return tab->blocks ? tab->blocks->isModified() : tab->edit && tab->edit->document()->isModified();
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
  if (!QFileInfo(abs).isReadable() || QFileInfo(abs).isDir())
  {
    QMessageBox::warning(this, tr("Script editor"), plainText(tr("Could not read %1.").arg(QDir::toNativeSeparators(abs))));
    return false;
  }
  const bool blocks = abs.endsWith(kBlocksSuffix, Qt::CaseInsensitive);
  Tab *t = addTab(abs, blocks);
  if (blocks)
    t->blocks->openFile(abs);
  else
    load(t);
  updateTitle(t);
  m_watcher->addPath(abs);
  show();
  raise();
  activateWindow();
  if (t->edit)
    t->edit->setFocus();
  return true;
}

ScriptEditor::Tab *ScriptEditor::addTab(const QString &abs, bool blocks)
{
  auto *t = new Tab;
  t->path = abs;
  t->page = new QSplitter(Qt::Vertical, m_tabs);
  t->output = new QTextBrowser(t->page);
  t->output->setOpenLinks(false);
  t->output->document()->setMaximumBlockCount(20000);   // as the console: a script printing for hours
  t->output->hide();   // until it runs
  if (blocks)
  {
    t->blocks = new AutomationDocument(registry(), t->page);
    // the open devices and the alarms to pick in the blocks' fields
    t->blocks->setSuggestions([this](const QString &kind)
    {
      if (kind == "device" && m_deviceNames)
        return m_deviceNames();
      if (kind == "alarm" && m_alarmNames)
        return m_alarmNames();
      return QStringList();
    });
    t->page->addWidget(t->blocks);
    connect(t->blocks, &AutomationDocument::titleChanged, this, [this, t] { updateTitle(t); });
    connect(t->blocks->undoStack(), &QUndoStack::indexChanged, this, &ScriptEditor::updateActions);
    // "Edit as Python": the document is Python now, the tab becomes a Python tab
    connect(t->blocks, &AutomationDocument::modeChanged, this, [this, t]
    {
      if (t->blocks->mode() == AutomationDocument::Mode::Python)
        QTimer::singleShot(0, this, [this, t] { if (m_open.contains(t)) blocksToPython(t); });
    });
  }
  else
  {
    t->edit = new CodeEdit(t->page);
    t->highlighter = new PythonHighlighter(t->edit->document());
    t->highlighter->setDark(isDark(palette()));
    t->page->addWidget(t->edit);
    t->edit->setOverwriteMode(m_overwrite);
    connect(t->edit, &CodeEdit::overwriteToggled, this, [this] { setOverwrite(!m_overwrite); });
    connect(t->edit, &CodeEdit::zoomRequested, this, [this](int steps) { setZoom(m_zoom + steps * kZoomStep); });
    connect(t->edit, &QPlainTextEdit::cursorPositionChanged, this, &ScriptEditor::updateStatus);
    connect(t->edit, &QPlainTextEdit::selectionChanged, this, &ScriptEditor::updateStatus);
    connect(t->edit->document(), &QTextDocument::modificationChanged, this, [this, t] { updateTitle(t); });
  }
  t->page->addWidget(t->output);
  t->page->setStretchFactor(0, 3);
  t->page->setStretchFactor(1, 1);
  applyView(t);
  connect(t->output, &QTextBrowser::anchorClicked, this, [this, t](const QUrl &url)
  {
    // line:<n> in this file, else the file at a line
    if (url.scheme() == "line" && t->edit)
      t->edit->goToLine(url.path().toInt());
    else if (url.scheme() == "block" && t->blocks)
    {
      if (!t->blocks->workspace()->showBlock(url.path().toInt()))
        statusBar()->showMessage(tr("This block is no longer there."), kMessageMs);
    }
    else if (url.isLocalFile() && open(url.toLocalFile()))
      if (CodeEdit *e = currentEdit())
        e->goToLine(url.fragment().toInt());
  });
  m_open << t;
  m_tabs->setCurrentIndex(m_tabs->addTab(t->page, QFileInfo(abs).fileName()));
  m_tabs->setTabToolTip(m_tabs->indexOf(t->page), QDir::toNativeSeparators(abs));
  return t;
}

void ScriptEditor::blocksToPython(Tab *tab)
{
  // x.py next to x.blocks.json; someone else's file of that name stays: x-2.py ...
  const QString base = tab->path.chopped(int(kBlocksSuffix.size()));
  QString path = base + ".py";
  const auto isOpen = [this](const QString &p) { return std::any_of(m_open.cbegin(), m_open.cend(), [&](const Tab *o) { return o->path == p; }); };
  // our own x.py from F5 is the blocks' Python: the Python tab takes it over
  const bool ours = isUntouchedGenerated(path) && !isOpen(path);
  for (int n = 2; !ours && (QFileInfo::exists(path) || isOpen(path)); ++n)
    path = QString("%1-%2.py").arg(base).arg(n);
  const QString code = tab->blocks->pythonEdit()->toPlainText();
  const int index = m_tabs->indexOf(tab->page);
  // the blocks as last saved stay in their file
  m_watcher->removePath(tab->path);
  m_open.removeOne(tab);
  m_tabs->removeTab(index);
  tab->page->deleteLater();
  delete tab;

  Tab *t = addTab(path, false);
  m_tabs->tabBar()->moveTab(m_tabs->indexOf(t->page), index);
  m_tabs->setCurrentWidget(t->page);
  t->edit->setPlainText(code);
  t->edit->document()->setModified(true);   // not saved yet: the .py does not exist
  updateTitle(t);
  updateActions();
  updateStatus();
  t->edit->setFocus();
}

void ScriptEditor::updateTitle(Tab *tab)
{
  const int i = m_tabs->indexOf(tab->page);
  if (i < 0)
    return;
  QString title = QFileInfo(tab->path).fileName();
  if (tab->edit && tab->edit->isReadOnly())
    title += " " + tr("(read only)");
  m_tabs->setTabText(i, (isModified(tab) ? "*" : "") + title.replace('&', "&&"));
}

bool ScriptEditor::save()
{
  Tab *t = current();
  return t && saveTab(t);
}

bool ScriptEditor::saveTab(Tab *tab)
{
  if (tab->blocks)
  {
    Q_EMIT saving(tab->path);
    if (!tab->blocks->saveTo(tab->path))
      return false;
    m_watcher->removePath(tab->path);
    m_watcher->addPath(tab->path);
    statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(tab->path)), kMessageMs);
    // saved first: it trusts the new blocks, which their Python then takes
    Q_EMIT saved(tab->path);
    // a logic node of blocks: its x.py at once, the script node runs that
    // (a restart of the node takes the new one)
    if (const QString code = tab->blocks->python(); code.contains("import qtdmm.node as node"))
      writeGenerated(tab->path, code, this);
    return true;
  }
  if (tab->edit->isReadOnly())
    return !tab->edit->document()->isModified();
  if (m_options.trim)
    tab->edit->trimLines();
  Q_EMIT saving(tab->path);
  if (!write(tab, tab->path))
    return false;
  tab->edit->document()->setModified(false);
  // SafeFile replaces the file: watch the new one
  m_watcher->removePath(tab->path);
  m_watcher->addPath(tab->path);
  statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(tab->path)), kMessageMs);
  Q_EMIT saved(tab->path);
  return true;
}

bool ScriptEditor::load(Tab *tab)
{
  QFile f(tab->path);
  if (!f.open(QIODevice::ReadOnly))
    return false;
  const QByteArray bytes = f.readAll();
  QStringDecoder decoder(QStringDecoder::Utf8);
  QString text = decoder(bytes);
  tab->isUtf8 = !decoder.hasError();
  if (!tab->isUtf8)
    text = QString::fromLatin1(bytes);
  tab->crlf = text.contains("\r\n");
  tab->edit->setReadOnly(!tab->isUtf8 || !QFileInfo(tab->path).isWritable());
  text.replace("\r\n", "\n");
  if (text != tab->edit->toPlainText())
  {
    const int line = tab->edit->textCursor().blockNumber() + 1;
    tab->edit->setPlainText(text);
    if (line > 1)
      tab->edit->goToLine(line);
  }
  tab->edit->document()->setModified(false);
  return true;
}

bool ScriptEditor::write(const Tab *tab, const QString &path)
{
  QString text = tab->edit->toPlainText();
  if (tab->crlf)
    text.replace('\n', "\r\n");
  QString why;
  if (SafeFile::write(path, text.toUtf8(), &why))
    return true;
  QMessageBox::warning(this, tr("Script editor"),
                       plainText(tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), why)));
  return false;
}

bool ScriptEditor::saveAs(const QString &path)
{
  Tab *t = current();
  if (!t)
    return false;
  const QString abs = QFileInfo(path).absoluteFilePath();
  if (abs == t->path && (t->blocks || !t->edit->isReadOnly()))
    return saveTab(t);
  for (const Tab *other : std::as_const(m_open))
    if (other->path == abs)
    {
      QMessageBox::warning(this, tr("Script editor"),
                           plainText(tr("%1 is open in the editor. Close it first.").arg(QDir::toNativeSeparators(abs))));
      return false;
    }
  if (t->blocks)
  {
    Q_EMIT saving(t->path);
    if (!t->blocks->saveTo(abs))
      return false;
  }
  else
  {
    if (m_options.trim)
      t->edit->trimLines();
    Q_EMIT saving(t->path);
    if (!write(t, abs))
      return false;
  }
  m_watcher->removePath(t->path);
  m_watcher->addPath(abs);
  t->path = abs;
  if (t->edit)
  {
    t->isUtf8 = true;
    t->edit->setReadOnly(false);
    t->edit->document()->setModified(false);
  }
  m_tabs->setTabToolTip(m_tabs->indexOf(t->page), QDir::toNativeSeparators(abs));
  updateTitle(t);
  setWindowTitle(tr("%1 - Script editor").arg(QFileInfo(abs).fileName()));
  updateActions();
  updateStatus();
  statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(abs)), kMessageMs);
  Q_EMIT saved(abs);
  return true;
}

bool ScriptEditor::saveAll()
{
  bool ok = true;
  for (Tab *t : std::as_const(m_open))
    if (isModified(t))
      ok = saveTab(t) && ok;
  return ok;
}

bool ScriptEditor::maySave(Tab *tab)
{
  if (!isModified(tab))
    return true;
  m_tabs->setCurrentWidget(tab->page);
  const auto answer = QMessageBox::question(this, tr("Script editor"),
                                            plainText(tr("%1 has changed. Save it?").arg(QFileInfo(tab->path).fileName())),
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
      if (t->blocks)
        t->blocks->undoStack()->setClean();
      else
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

ScriptEditor::~ScriptEditor() = default;   // BlockRegistry is complete here

void ScriptEditor::changeEvent(QEvent *event)
{
  QMainWindow::changeEvent(event);
  // another window design: the colours for a light or dark background
  if (event->type() == QEvent::PaletteChange)
    for (const Tab *t : std::as_const(m_open))
      if (t->highlighter)
        t->highlighter->setDark(isDark(palette()));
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
    if (t->blocks)
      t->blocks->undoStack()->setClean();
    else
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
    const QByteArray bytes = f.readAll();
    f.close();
    if (t->blocks)
    {
      // our own save, or the same blocks written otherwise
      if (QJsonDocument::fromJson(bytes) == QJsonDocument::fromJson(t->blocks->contents()))
        return;
      if (t->blocks->isModified()
          && QMessageBox::question(this, tr("Script editor"),
                                   plainText(tr("%1 was changed outside and here. Load the other version and lose the changes here?")
                                               .arg(QFileInfo(path).fileName()))) != QMessageBox::Yes)
        return;
      t->blocks->openFile(path);
      updateTitle(t);
      updateActions();
      return;
    }
    const QString text = QString::fromUtf8(bytes).replace("\r\n", "\n");
    if (text == t->edit->toPlainText())   // our own save
      return;
    if (t->edit->document()->isModified()
        && QMessageBox::question(this, tr("Script editor"),
                                 plainText(tr("%1 was changed outside and here. Load the other version and lose the changes here?")
                                             .arg(QFileInfo(path).fileName()))) != QMessageBox::Yes)
      return;
    load(t);
    updateTitle(t);
    updateActions();
    updateStatus();
    return;
  }
}

void ScriptEditor::run()
{
  Tab *t = current();
  if (!t || (t->runner && t->runner->isRunning()))
    return;
  if (isModified(t) && !saveTab(t))
    return;
  // blocks: their Python next to them runs
  const QString path = t->blocks ? writePython(t) : t->path;
  if (path.isEmpty())
    return;
  const QString tabPath = t->path;
  m_runner(path, [this, t, tabPath](ScriptRunner *runner) { attachRun(t, tabPath, runner); });
}

QString ScriptEditor::generatedPython(const QString &blocksName, const QString &code)
{
  // the hash line is over the code below it (ScriptLibrary::isGeneratedFromBlocks);
  // a line break in the name would start code (R31-03)
  QString name = blocksName;
  for (QChar &c : name)
    if (!c.isPrint())
      c = u'?';
  return QString("# %1\n# %2\n%3\n")
         .arg(tr("Written by QtDMM from %1 when it runs; changes here are lost then.").arg(name),
              tr("To go on in Python, use \"Edit as Python\" on the blocks."), ScriptLibrary::blocksHashLine(code))
         + code;
}

bool ScriptEditor::isUntouchedGenerated(const QString &path)
{
  return ScriptLibrary::isGeneratedFromBlocks(path);
}

QString ScriptEditor::writePython(Tab *tab)
{
  QVector<int> lines;
  const QString code = tab->blocks->python(&lines);
  const QString path = writeGenerated(tab->path, code, this);
  if (!path.isEmpty())
  {
    tab->runPython = path;
    tab->runLines = lines;
  }
  return path;
}

BlockRegistry *ScriptEditor::registry()
{
  if (!m_registry)
  {
    m_registry = std::make_unique<BlockRegistry>();
    for (const QString &error : Automation::loadBlockSets(*m_registry))
      qWarning() << "automation:" << error;
  }
  return m_registry.get();
}

QString ScriptEditor::writeBlocksPython(const QString &blocksPath, QWidget *ask, QString *error)
{
  QFile f(blocksPath);
  QString why;
  BlockModel model(registry());
  QJsonParseError parse{};
  const QJsonDocument doc = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll(), &parse) : QJsonDocument();
  if (!doc.isObject() || !model.fromJson(doc.object(), &why))
  {
    const QString text = tr("Could not read %1: %2")
                           .arg(QDir::toNativeSeparators(blocksPath),
                                why.isEmpty() ? (f.error() != QFile::NoError ? f.errorString() : parse.errorString()) : why);
    if (error)
      *error = text;
    else
      QMessageBox::warning(ask, tr("Script editor"), plainText(text));
    return QString();
  }
  PythonGenerator gen;
  return writeGenerated(QFileInfo(blocksPath).absoluteFilePath(), gen.generate(model), ask, error);
}

QString ScriptEditor::writeGenerated(const QString &blocksPath, const QString &code, QWidget *ask, QString *error)
{
  const auto fail = [&](const QString &text)
  {
    if (error)
      *error = text;
    else
      QMessageBox::warning(ask, tr("Script editor"), plainText(text));
    return QString();
  };
  const QString path = blocksPath.chopped(int(kBlocksSuffix.size())) + ".py";
  if (QFileInfo::exists(path) && !isUntouchedGenerated(path))
  {
    const QString text = tr("%1 is there already and was not written from these blocks, or was changed since. "
                            "Replace it with the Python of the blocks?").arg(QFileInfo(path).fileName());
    // nobody to ask: left as it is
    if (error)
      return fail(text);
    if (QMessageBox::question(ask, tr("Script editor"), plainText(text),
                              QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
      return QString();
  }
  for (const Tab *other : std::as_const(m_open))
    if (other->path == path && other->edit && other->edit->document()->isModified())
      return fail(tr("%1 is open in the editor with changes. Close it first.").arg(QFileInfo(path).fileName()));
  QString why;
  if (!SafeFile::write(path, generatedPython(QFileInfo(blocksPath).fileName(), code).toUtf8(), &why))
    return fail(tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), why));
  Q_EMIT generated(blocksPath, path);
  return path;
}

void ScriptEditor::attachRun(Tab *t, const QString &path, ScriptRunner *runner)
{
  // the tab may have gone while the form was asked for
  if (!runner || !m_open.contains(t) || t->path != path)
    return;
  t->runner = runner;
  t->output->clear();
  t->output->show();
  updateActions();
  connect(runner, &ScriptRunner::output, t->output, [this, t](const QString &text, bool isError) { appendOutput(t, text, isError); });
  connect(runner, &ScriptRunner::finished, t->output, [this, t](int code, bool crashed)
  {
    const QString end = crashed ? tr("Stopped or crashed.") : tr("Ended with exit code %1.").arg(code);
    t->output->append(QString("<p style=\"color:gray\">%1</p>").arg(end.toHtmlEscaped()));
    updateActions();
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
      // blocks: a line of their x.py points at the block it came from
      static const int head = int(generatedPython(QString(), QString()).count('\n'));
      const int py = tab->blocks ? tracebackLine(line, tab->runPython) : 0;
      const int block = py > head ? tab->runLines.value(py - head - 1) : 0;
      if (block > 0)
        link.setAnchorHref(QString("block:%1").arg(block));
      else
        link.setAnchorHref(n > 0 ? QString("line:%1").arg(n) : url.toString());
      c.insertText(m.captured(0), link);
      c.insertText(line.mid(m.capturedEnd()), f);
    }
    else
      c.insertText(line, f);
  }
  tab->output->ensureCursorVisible();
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
