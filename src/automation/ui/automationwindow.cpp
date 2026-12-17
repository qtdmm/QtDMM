// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/automationwindow.h"

#include "automation/core/blockmodel.h"
#include "automation/core/blockregistry.h"
#include "automation/core/pythongenerator.h"
#include "automation/ui/flyoutview.h"
#include "automation/ui/snapshotcommand.h"
#include "automation/ui/workspaceview.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QToolButton>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>
#include <QVBoxLayout>

namespace
{

// a colour stripe as the category's icon, as Blockly's toolbox shows it
  QIcon stripe(const QColor &c)
  {
    QPixmap pm(8, 22);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.fillRect(QRect(0, 0, 6, 22), c);
    return QIcon(pm);
  }

}

AutomationWindow::AutomationWindow(const BlockRegistry *registry, QWidget *parent)
  : QMainWindow(parent),
    m_model(new BlockModel(registry, this)),
    m_undo(new QUndoStack(this))
{
  auto *split = new QSplitter(Qt::Horizontal, this);

  m_categories = new QListWidget(split);
  m_categories->setIconSize(QSize(8, 22));
  m_categories->setFrameShape(QFrame::NoFrame);
  m_categories->setStyleSheet("QListWidget{background:#f0f2f5;font-weight:600;}"
                              "QListWidget::item{padding:4px 6px;}"
                              "QListWidget::item:selected{background:#d5dbe4;color:#1d2633;}");
  for (const QString &c : registry->categories())
  {
    auto *item = new QListWidgetItem(stripe(QColor(registry->categoryColour(c))),
                                     QCoreApplication::translate("BlockDefinition", c.toUtf8().constData()), m_categories);
    item->setData(Qt::UserRole, c);
  }
  m_categories->setFixedWidth(150);

  m_workspace = new WorkspaceView(m_model, split);
  m_flyout = new FlyoutView(registry, m_workspace, split);
  split->insertWidget(1, m_flyout);

  auto *right = new QWidget(split);
  auto *layout = new QVBoxLayout(right);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  auto *caption = new QLabel(tr("PYTHON 3"), right);
  caption->setStyleSheet("font-weight:700;color:#627084;padding:10px;background:#edf0f4;");
  layout->addWidget(caption);
  m_code = new QPlainTextEdit(right);
  m_code->setReadOnly(true);
  m_code->setLineWrapMode(QPlainTextEdit::NoWrap);
  m_code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  m_code->setStyleSheet("QPlainTextEdit{background:#202733;color:#e7edf5;border:0;padding:12px;}");
  layout->addWidget(m_code);

  split->setStretchFactor(2, 3);
  split->setStretchFactor(3, 1);
  split->setCollapsible(0, false);
  split->setCollapsible(2, false);
  split->setSizes({150, 260, 820, 460});
  setCentralWidget(split);

  connect(m_categories, &QListWidget::currentItemChanged, this, [this](QListWidgetItem * item)
  {
    if (item)
      m_flyout->showCategory(item->data(Qt::UserRole).toString());
  });
  m_categories->setCurrentRow(0);

  connect(m_model, &BlockModel::changed, this, &AutomationWindow::updateCode);
  connect(m_model, &BlockModel::changed, m_flyout, &FlyoutView::refreshVariables);
  connect(m_workspace, &WorkspaceView::committed, this, [this](const QJsonObject & before, const QString & text)
  {
    m_undo->push(new SnapshotCommand(m_model, before, m_model->toJson(), text));
  });
  connect(m_undo, &QUndoStack::cleanChanged, this, &AutomationWindow::updateTitle);

  buildActions();
  statusBar()->showMessage(tr("Drag blocks from the left · click a field to edit it · drop on the trash or back on the left to delete"));
  resize(1500, 860);
  updateCode();
  updateTitle();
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
  QAction *undo = m_undo->createUndoAction(this, tr("Undo"));
  undo->setIcon(QIcon::fromTheme("edit-undo"));
  undo->setShortcut(QKeySequence::Undo);
  QAction *redo = m_undo->createRedoAction(this, tr("Redo"));
  redo->setIcon(QIcon::fromTheme("edit-redo"));
  redo->setShortcut(QKeySequence::Redo);
  QAction *zoomIn = action(this, "zoom-in", tr("Zoom in"), QKeySequence::ZoomIn);
  QAction *zoomOut = action(this, "zoom-out", tr("Zoom out"), QKeySequence::ZoomOut);
  QAction *zoomReset = action(this, "zoom-original", tr("Reset zoom"), QKeySequence(Qt::CTRL | Qt::Key_0));
  QAction *cleanAct = action(this, "format-justify-left", tr("Clean up blocks"));

  connect(newAct, &QAction::triggered, this, &AutomationWindow::newWorkspace);
  connect(openAct, &QAction::triggered, this, &AutomationWindow::open);
  connect(saveAct, &QAction::triggered, this, &AutomationWindow::save);
  connect(saveAsAct, &QAction::triggered, this, &AutomationWindow::saveAs);
  connect(exportAct, &QAction::triggered, this, &AutomationWindow::exportPython);
  connect(quitAct, &QAction::triggered, this, &QWidget::close);
  connect(zoomIn, &QAction::triggered, m_workspace, [this] { m_workspace->zoomBy(1.2); });
  connect(zoomOut, &QAction::triggered, m_workspace, [this] { m_workspace->zoomBy(1 / 1.2); });
  connect(zoomReset, &QAction::triggered, m_workspace, &WorkspaceView::resetZoom);
  connect(cleanAct, &QAction::triggered, m_workspace, &WorkspaceView::cleanUp);

  for (QAction *a : { newAct, openAct, saveAct })
    tb->addAction(a);
  tb->addSeparator();
  tb->addAction(undo);
  tb->addAction(redo);
  tb->addSeparator();
  for (QAction *a : { zoomIn, zoomOut, zoomReset })
    tb->addAction(a);
  tb->addSeparator();

  auto *samples = new QComboBox(tb);
  samples->addItem(tr("Hello"), ":/automation/samples/hello.blocks.json");
  samples->addItem(tr("Diode curve (QtDMM)"), ":/automation/samples/diode_curve.blocks.json");
  samples->addItem(tr("Meter log with form (QtDMM)"), ":/automation/samples/meter_log.blocks.json");
  samples->setCurrentIndex(-1);
  samples->setPlaceholderText(tr("Samples…"));
  samples->setToolTip(tr("Open a sample"));
  tb->addWidget(samples);
  connect(samples, &QComboBox::activated, this, [this, samples](int i)
  {
    loadSample(samples->itemData(i).toString());
    samples->setCurrentIndex(-1);
  });

  auto *spacer = new QWidget(tb);
  spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  tb->addWidget(spacer);

  // everything else behind the hamburger button
  auto *more = new QMenu(this);
  more->addAction(saveAsAct);
  more->addAction(exportAct);
  more->addSeparator();
  more->addAction(cleanAct);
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
  addActions({saveAsAct, exportAct, quitAct, cleanAct});
}

void AutomationWindow::updateCode()
{
  PythonGenerator gen;
  const QString code = gen.generate(*m_model);
  m_code->setPlainText(code.isEmpty() ? tr("# Drag blocks into the workspace to generate Python.") : code);
}

void AutomationWindow::updateTitle()
{
  const QString name = m_fileName.isEmpty() ? tr("untitled") : QFileInfo(m_fileName).fileName();
  setWindowTitle(name + (m_undo->isClean() ? QString() : QStringLiteral("*")));   // the display name follows
}

bool AutomationWindow::maybeSave()
{
  if (m_undo->isClean())
    return true;
  const auto answer = QMessageBox::question(this, tr("Unsaved blocks"), tr("Save the changes first?"),
                      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
  if (answer == QMessageBox::Save)
    return save();
  return answer == QMessageBox::Discard;
}

bool AutomationWindow::save()
{
  if (m_fileName.isEmpty())
    return saveAs();
  QSaveFile f(m_fileName);
  if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(m_model->toJson()).toJson()) < 0 || !f.commit())
  {
    QMessageBox::warning(this, tr("Save"), tr("Could not save %1: %2").arg(m_fileName, f.errorString()));
    return false;
  }
  m_undo->setClean();
  updateTitle();
  return true;
}

bool AutomationWindow::saveAs()
{
  const QString name = QFileDialog::getSaveFileName(this, tr("Save blocks"), m_fileName, tr("Blocks (*.blocks.json)"));
  if (name.isEmpty())
    return false;
  m_fileName = name.endsWith(".blocks.json") ? name : name + ".blocks.json";
  return save();
}

bool AutomationWindow::openFile(const QString &fileName)
{
  QFile f(fileName);
  if (!f.open(QIODevice::ReadOnly))
  {
    QMessageBox::warning(this, tr("Open"), tr("Could not open %1: %2").arg(fileName, f.errorString()));
    return false;
  }
  QString error;
  m_model->fromJson(QJsonDocument::fromJson(f.readAll()).object(), &error);
  if (!error.isEmpty())
    QMessageBox::warning(this, tr("Open"), error);
  m_undo->clear();
  m_fileName = fileName.startsWith(":") ? QString() : fileName;
  QTimer::singleShot(0, m_workspace, &WorkspaceView::showBlocks);   // after the window has its size
  updateTitle();
  return true;
}

void AutomationWindow::open()
{
  if (!maybeSave())
    return;
  const QString name = QFileDialog::getOpenFileName(this, tr("Open blocks"), m_fileName, tr("Blocks (*.blocks.json)"));
  if (!name.isEmpty())
    openFile(name);
}

void AutomationWindow::newWorkspace()
{
  if (!maybeSave())
    return;
  m_model->clear();
  m_undo->clear();
  m_fileName.clear();
  updateTitle();
}

void AutomationWindow::loadSample(const QString &resource)
{
  if (maybeSave())
    openFile(resource);
}

void AutomationWindow::exportPython()
{
  QString suggestion = m_fileName;
  suggestion.replace(".blocks.json", ".py");
  const QString name = QFileDialog::getSaveFileName(this, tr("Export Python"), suggestion, tr("Python (*.py)"));
  if (name.isEmpty())
    return;
  QSaveFile f(name);
  PythonGenerator gen;
  if (!f.open(QIODevice::WriteOnly) || f.write(gen.generate(*m_model).toUtf8()) < 0 || !f.commit())
    QMessageBox::warning(this, tr("Export Python"), tr("Could not write %1: %2").arg(name, f.errorString()));
}

void AutomationWindow::closeEvent(QCloseEvent *e)
{
  if (maybeSave())
    e->accept();
  else
    e->ignore();
}
