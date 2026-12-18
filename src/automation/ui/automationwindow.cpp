// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/automationwindow.h"

#include "automation/ui/newscriptdlg.h"
#include "automation/ui/workspaceview.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QMenu>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QUndoGroup>
#include <QUndoStack>

AutomationWindow::AutomationWindow(const BlockRegistry *registry, QWidget *parent)
  : QMainWindow(parent),
    m_registry(registry),
    m_tabs(new QTabWidget(this)),
    m_undoGroup(new QUndoGroup(this))
{
  m_tabs->setTabsClosable(true);
  m_tabs->setDocumentMode(true);
  m_tabs->setMovable(true);
  setCentralWidget(m_tabs);
  connect(m_tabs, &QTabWidget::tabCloseRequested, this, &AutomationWindow::closeTab);
  connect(m_tabs, &QTabWidget::currentChanged, this, [this]
  {
    if (AutomationDocument *doc = current())
    {
      m_undoGroup->setActiveStack(doc->undoStack());
      updateTab(doc);
    }
    updateActions();
  });

  buildActions();
  resize(1500, 860);
  addDocument();
}

namespace
{

// a theme icon; without one the tool button shows the text
  QAction *action(QObject *parent, const QString &icon, const QString &text, const QKeySequence &key = {})
  {
    auto *a = new QAction(QIcon::fromTheme(icon), text, parent);
    a->setShortcut(key);
    a->setToolTip(key.isEmpty() ? text : QString("%1 (%2)").arg(text, key.toString(QKeySequence::NativeText)));
    return a;
  }

}

void AutomationWindow::buildActions()
{
  QToolBar *tb = addToolBar(tr("Editor"));
  tb->setMovable(false);
  tb->setFloatable(false);
  tb->setToolButtonStyle(Qt::ToolButtonFollowStyle);
  tb->setIconSize(QSize(22, 22));
  setContextMenuPolicy(Qt::NoContextMenu);   // no "hide toolbar" menu

  QAction *newAct = action(this, "document-new", tr("New"), QKeySequence::New);
  QAction *openAct = action(this, "document-open", tr("Open…"), QKeySequence::Open);
  QAction *saveAct = action(this, "document-save", tr("Save"), QKeySequence::Save);
  QAction *saveAsAct = action(this, "document-save-as", tr("Save as…"), QKeySequence::SaveAs);
  QAction *exportAct = action(this, "document-export", tr("Export Python…"), QKeySequence(Qt::CTRL | Qt::Key_E));
  QAction *quitAct = action(this, "application-exit", tr("Quit"), QKeySequence::Quit);
  QAction *closeAct = action(this, "window-close", tr("Close tab"), QKeySequence(Qt::CTRL | Qt::Key_W));
  QAction *undo = m_undoGroup->createUndoAction(this, tr("Undo"));
  undo->setIcon(QIcon::fromTheme("edit-undo"));
  undo->setShortcut(QKeySequence::Undo);
  QAction *redo = m_undoGroup->createRedoAction(this, tr("Redo"));
  redo->setIcon(QIcon::fromTheme("edit-redo"));
  redo->setShortcut(QKeySequence::Redo);
  QAction *zoomIn = action(this, "zoom-in", tr("Zoom in"), QKeySequence::ZoomIn);
  QAction *zoomOut = action(this, "zoom-out", tr("Zoom out"), QKeySequence::ZoomOut);
  QAction *zoomReset = action(this, "zoom-original", tr("Reset zoom"), QKeySequence(Qt::CTRL | Qt::Key_0));
  QAction *cleanAct = action(this, "format-justify-left", tr("Clean up blocks"));
  QAction *convertAct = action(this, "text-x-python", tr("Convert to Python…"));
  convertAct->setToolTip(tr("Continue the script in Python; there is no way back to blocks"));

  connect(newAct, &QAction::triggered, this, &AutomationWindow::newScript);
  connect(openAct, &QAction::triggered, this, &AutomationWindow::open);
  connect(saveAct, &QAction::triggered, this, [this] { current()->save(); });
  connect(saveAsAct, &QAction::triggered, this, [this] { current()->saveAs(); });
  connect(exportAct, &QAction::triggered, this, [this] { current()->exportPython(); });
  connect(closeAct, &QAction::triggered, this, [this] { closeTab(m_tabs->currentIndex()); });
  connect(quitAct, &QAction::triggered, this, &QWidget::close);
  connect(zoomIn, &QAction::triggered, this, [this] { current()->workspace()->zoomBy(1.2); });
  connect(zoomOut, &QAction::triggered, this, [this] { current()->workspace()->zoomBy(1 / 1.2); });
  connect(zoomReset, &QAction::triggered, this, [this] { current()->workspace()->resetZoom(); });
  connect(cleanAct, &QAction::triggered, this, [this] { current()->workspace()->cleanUp(); });
  connect(convertAct, &QAction::triggered, this, [this] { current()->convertToPython(); });

  for (QAction *a :
       {
         newAct, openAct, saveAct
       })
    tb->addAction(a);
  QAction *sep1 = tb->addSeparator();
  tb->addAction(undo);
  tb->addAction(redo);
  QAction *sep2 = tb->addSeparator();
  for (QAction *a :
       {
         zoomIn, zoomOut, zoomReset
       })
    tb->addAction(a);
  QAction *sep3 = tb->addSeparator();

  auto *samples = new QComboBox(tb);
  samples->addItem(tr("Hello"), ":/automation/samples/hello.blocks.json");
  samples->addItem(tr("Diode curve (QtDMM)"), ":/automation/samples/diode_curve.blocks.json");
  samples->addItem(tr("Meter log with form (QtDMM)"), ":/automation/samples/meter_log.blocks.json");
  samples->addItem(tr("Supply off when an alarm raises (QtDMM)"), ":/automation/samples/alarm_cutoff.blocks.json");
  samples->setCurrentIndex(-1);
  samples->setPlaceholderText(tr("Samples…"));
  samples->setToolTip(tr("Open a sample"));
  QAction *samplesAct = tb->addWidget(samples);
  connect(samples, &QComboBox::activated, this, [this, samples](int i)
  {
    freeDocument()->openFile(samples->itemData(i).toString());
    samples->setCurrentIndex(-1);
  });

  auto *spacer = new QWidget(tb);
  spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  tb->addWidget(spacer);

  // everything else behind the hamburger button
  auto *more = new QMenu(this);
  more->addAction(saveAsAct);
  more->addAction(exportAct);
  more->addAction(closeAct);
  more->addSeparator();
  more->addAction(cleanAct);
  more->addAction(convertAct);
  more->addSeparator();
  more->addAction(quitAct);
  auto *menuButton = new QToolButton(tb);
  menuButton->setIcon(QIcon::fromTheme("application-menu", QIcon::fromTheme("open-menu-symbolic")));
  if (menuButton->icon().isNull())
    menuButton->setText(QStringLiteral("☰"));
  menuButton->setToolTip(tr("Menu"));
  menuButton->setMenu(more);
  menuButton->setPopupMode(QToolButton::InstantPopup);
  menuButton->setStyleSheet("QToolButton::menu-indicator{image:none;}");
  tb->addWidget(menuButton);

  // the shortcuts of menu-only actions work without the menu open
  addActions({saveAsAct, exportAct, closeAct, quitAct, cleanAct});
  // undo and redo of the Python are the text editor's own
  m_undoAct = undo;
  m_redoAct = redo;
  m_blockActions = { sep1, undo, redo, sep2, zoomIn, zoomOut, zoomReset, sep3, samplesAct, exportAct, cleanAct, convertAct };
}

AutomationDocument *AutomationWindow::current() const
{
  return qobject_cast<AutomationDocument *>(m_tabs->currentWidget());
}

int AutomationWindow::count() const
{
  return m_tabs->count();
}

AutomationDocument *AutomationWindow::addDocument()
{
  auto *doc = new AutomationDocument(m_registry, m_tabs);
  m_undoGroup->addStack(doc->undoStack());
  connect(doc, &AutomationDocument::titleChanged, this, [this, doc] { updateTab(doc); });
  connect(doc, &AutomationDocument::modeChanged, this, &AutomationWindow::updateActions);
  m_tabs->setCurrentIndex(m_tabs->addTab(doc, doc->title()));
  updateTab(doc);
  return doc;
}

AutomationDocument *AutomationWindow::freeDocument()
{
  AutomationDocument *doc = current();
  return doc && doc->isPristine() ? doc : addDocument();
}

void AutomationWindow::updateTab(AutomationDocument *doc)
{
  const int i = m_tabs->indexOf(doc);
  if (i < 0)
    return;
  QString title = doc->title();
  m_tabs->setTabText(i, (doc->isModified() ? "*" : "") + title.replace('&', "&&"));
  m_tabs->setTabToolTip(i, doc->fileName().isEmpty() ? doc->title() : QDir::toNativeSeparators(doc->fileName()));
  if (doc == current())
    setWindowTitle(doc->title() + (doc->isModified() ? QStringLiteral("*") : QString()));   // the display name follows
}

void AutomationWindow::updateActions()
{
  AutomationDocument *doc = current();
  const bool blocks = doc && doc->mode() == AutomationDocument::Mode::Blocks;
  // hidden actions keep their shortcuts unless disabled: Ctrl+Z must reach the text editor
  for (QAction *a : std::as_const(m_blockActions))
  {
    a->setVisible(blocks);
    a->setEnabled(blocks);
  }
  if (blocks)
  {
    m_undoGroup->setActiveStack(doc->undoStack());
    m_undoAct->setEnabled(m_undoGroup->canUndo());   // as the stack says, not just "blocks"
    m_redoAct->setEnabled(m_undoGroup->canRedo());
    statusBar()->showMessage(tr("Drag blocks from the left · click a field to edit it · drop on the trash or back on the left to delete"));
  }
  else
    statusBar()->showMessage(tr("Python script for QtDMM's Python package (import qtdmm)"));
}

bool AutomationWindow::openFile(const QString &fileName)
{
  const QString path = fileName.startsWith(":") ? fileName : QFileInfo(fileName).absoluteFilePath();
  for (int i = 0; i < m_tabs->count(); ++i)
  {
    auto *doc = qobject_cast<AutomationDocument *>(m_tabs->widget(i));
    if (doc && !doc->fileName().isEmpty() && QFileInfo(doc->fileName()).absoluteFilePath() == path)
    {
      m_tabs->setCurrentIndex(i);
      return true;
    }
  }
  AutomationDocument *doc = freeDocument();
  if (doc->openFile(path))
    return true;
  if (m_tabs->count() > 1 && doc->isPristine())
    closeTab(m_tabs->indexOf(doc));
  return false;
}

void AutomationWindow::open()
{
  const QString dir = current() ? QFileInfo(current()->fileName()).path() : QString();
  const QStringList names = QFileDialog::getOpenFileNames(this, tr("Open script"), dir,
                            tr("Scripts (*.blocks.json *.py);;Blocks (*.blocks.json);;Python (*.py)"));
  for (const QString &name : names)
    openFile(name);
}

void AutomationWindow::newScript()
{
  NewScriptDlg dlg(this);
  if (dlg.exec() != QDialog::Accepted)
    return;
  freeDocument()->newScript(dlg.choice() == NewScriptDlg::Python ? AutomationDocument::Mode::Python
                            : AutomationDocument::Mode::Blocks);
}

bool AutomationWindow::closeTab(int index)
{
  auto *doc = qobject_cast<AutomationDocument *>(m_tabs->widget(index));
  if (!doc || !doc->maybeSave())
    return false;
  m_undoGroup->removeStack(doc->undoStack());
  m_tabs->removeTab(index);
  doc->deleteLater();
  if (m_tabs->count() == 0)
    addDocument();   // always a tab to work in
  return true;
}

void AutomationWindow::closeEvent(QCloseEvent *e)
{
  for (int i = 0; i < m_tabs->count(); ++i)
  {
    auto *doc = qobject_cast<AutomationDocument *>(m_tabs->widget(i));
    m_tabs->setCurrentIndex(i);
    if (doc && !doc->maybeSave())
    {
      e->ignore();
      return;
    }
  }
  e->accept();
}
