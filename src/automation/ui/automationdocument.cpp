// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/ui/automationdocument.h"

#include "automation/core/blockmodel.h"
#include "automation/core/blockregistry.h"
#include "automation/core/blocktexts.h"
#include "automation/core/pythongenerator.h"
#include "automation/ui/flyoutview.h"
#include "automation/ui/snapshotcommand.h"
#include "automation/ui/workspaceview.h"
#include "automation/ui/codeedit.h"
#include "automation/ui/pythonhighlighter.h"

#include <memory>

#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <QHBoxLayout>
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

AutomationDocument::AutomationDocument(const BlockRegistry *registry, QWidget *parent)
  : QWidget(parent),
    m_model(new BlockModel(registry, this)),
    m_undo(new QUndoStack(this))
{
  auto *outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);
  m_pages = new QStackedWidget(this);
  outer->addWidget(m_pages);
  auto *split = new QSplitter(Qt::Horizontal, m_pages);
  m_pages->addWidget(split);
  // a script in Python: only its code, editable
  // (line numbers, indent, Ctrl+/ and the brackets of QtDMM's script editor)
  m_python = new CodeEdit(m_pages);
  m_python->setLineWrapMode(QPlainTextEdit::NoWrap);
  connect(m_python, &CodeEdit::zoomRequested, this, [this](int steps)
  {
    zoomBy(steps > 0 ? 1.1 : 1 / 1.1);
  });
  m_highlighter = new PythonHighlighter(m_python->document());
  m_highlighter->setDark(palette().color(QPalette::Base).lightness() < 128);
  m_pages->addWidget(m_python);
  connect(m_python->document(), &QTextDocument::modificationChanged, this, &AutomationDocument::titleChanged);

  m_categories = new QListWidget(split);
  m_categories->setIconSize(QSize(8, 22));
  m_categories->setFrameShape(QFrame::NoFrame);
  // light like the workspace, also in a dark window design: its own text colour
  m_categories->setStyleSheet("QListWidget{background:#f0f2f5;color:#1d2633;font-weight:600;}"
                              "QListWidget::item{padding:4px 6px;}"
                              "QListWidget::item:selected{background:#d5dbe4;color:#1d2633;}");
  for (const QString &c : registry->categories())
  {
    auto *item = new QListWidgetItem(stripe(QColor(registry->categoryColour(c))),
                                     BlockTexts::tr(c), m_categories);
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
  // the caption, and at its right the way from blocks to Python
  auto *head = new QWidget(right);
  head->setObjectName("pythonHead");
  head->setStyleSheet("#pythonHead{background:#edf0f4;}");
  auto *headLayout = new QHBoxLayout(head);
  headLayout->setContentsMargins(10, 4, 4, 4);
  auto *caption = new QLabel(tr("PYTHON 3"), head);
  caption->setStyleSheet("font-weight:700;color:#627084;");
  headLayout->addWidget(caption);
  headLayout->addStretch(1);
  auto *editPython = new QToolButton(head);
  editPython->setObjectName("editAsPython");
  editPython->setIcon(QIcon::fromTheme("document-edit", QIcon::fromTheme("text-x-python")));
  editPython->setText(tr("Edit as Python"));
  editPython->setToolTip(tr("Continue the script in Python; there is no way back to blocks"));
  editPython->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  editPython->setAutoRaise(true);
  editPython->setStyleSheet("QToolButton{color:#3c4a5c;}");   // on the light caption, also in a dark design
  connect(editPython, &QToolButton::clicked, this, [this] { convertToPython(); });
  headLayout->addWidget(editPython);
  layout->addWidget(head);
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

  // another category: its blocks; a click on the current one hides or
  // shows the column of blocks, as Blockly's toolbox does
  auto changed = std::make_shared<bool>(false);
  connect(m_categories, &QListWidget::currentItemChanged, this, [this, changed](QListWidgetItem * item)
  {
    if (!item)
      return;
    *changed = QApplication::mouseButtons() != Qt::NoButton;   // by a click, not by the keys
    m_flyout->showCategory(item->data(Qt::UserRole).toString());
    m_flyout->show();
  });
  connect(m_categories, &QListWidget::itemClicked, this, [this, changed](QListWidgetItem *)
  {
    if (!*changed)
      m_flyout->setVisible(m_flyout->isHidden());
    *changed = false;
  });
  m_categories->setCurrentRow(0);

  connect(m_model, &BlockModel::changed, this, &AutomationDocument::updateCode);
  connect(m_model, &BlockModel::changed, m_flyout, &FlyoutView::refreshVariables);
  connect(m_workspace, &WorkspaceView::committed, this, [this](const QJsonObject & before, const QString & text)
  {
    m_undo->push(new SnapshotCommand(m_model, before, m_model->toJson(), text));
  });
  connect(m_undo, &QUndoStack::cleanChanged, this, &AutomationDocument::titleChanged);
  updateCode();
}

AutomationDocument::~AutomationDocument()
{
  // a modified stack says cleanChanged while it goes: not to a half-gone tab
  disconnect(m_undo, nullptr, this, nullptr);
  disconnect(m_python->document(), nullptr, this, nullptr);
}

void AutomationDocument::updateCode()
{
  PythonGenerator gen;
  const QString code = gen.generate(*m_model);
  m_code->setPlainText(code.isEmpty() ? tr("# Drag blocks into the workspace to generate Python.") : code);
}

QString AutomationDocument::title() const
{
  if (!m_fileName.isEmpty())
    return QFileInfo(m_fileName).fileName();
  if (!m_suggested.isEmpty())
    return QFileInfo(m_suggested).fileName();
  return tr("untitled");
}

bool AutomationDocument::isModified() const
{
  return m_mode == Mode::Blocks ? !m_undo->isClean() : m_python->document()->isModified();
}

bool AutomationDocument::isPristine() const
{
  return m_fileName.isEmpty() && m_suggested.isEmpty() && !isModified()
         && m_mode == Mode::Blocks && m_model->isEmpty();
}

void AutomationDocument::setUnmodified()
{
  m_undo->setClean();
  m_python->document()->setModified(false);
  emit titleChanged();
}

void AutomationDocument::setMode(Mode mode)
{
  m_mode = mode;
  m_pages->setCurrentIndex(mode == Mode::Blocks ? 0 : 1);
  if (mode == Mode::Python)
    m_python->setFocus();
  emit modeChanged();
  emit titleChanged();
}

bool AutomationDocument::maybeSave()
{
  if (!isModified())
    return true;
  const auto answer = QMessageBox::question(this, tr("Unsaved script"), tr("Save the changes to %1 first?").arg(title()),
                      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
  if (answer == QMessageBox::Save)
    return save();
  return answer == QMessageBox::Discard;
}

bool AutomationDocument::save()
{
  if (m_fileName.isEmpty())
    return saveAs();
  QSaveFile f(m_fileName);
  if (!f.open(QIODevice::WriteOnly) || f.write(contents()) < 0 || !f.commit())
  {
    QMessageBox::warning(this, tr("Save"), tr("Could not save %1: %2").arg(m_fileName, f.errorString()));
    return false;
  }
  setUnmodified();
  return true;
}

QByteArray AutomationDocument::contents() const
{
  return m_mode == Mode::Blocks ? QJsonDocument(m_model->toJson()).toJson() : m_python->toPlainText().toUtf8();
}

QString AutomationDocument::python() const
{
  return python(nullptr);
}

QString AutomationDocument::python(QVector<int> *lineBlocks) const
{
  if (lineBlocks)
    lineBlocks->clear();
  if (m_mode == Mode::Python)
    return m_python->toPlainText();
  PythonGenerator gen;
  const QString code = gen.generate(*m_model);
  if (lineBlocks)
    *lineBlocks = gen.lineBlocks();
  return code;
}

bool AutomationDocument::saveTo(const QString &path)
{
  m_fileName = path;
  m_suggested.clear();
  return save();
}

bool AutomationDocument::saveAs()
{
  const bool blocks = m_mode == Mode::Blocks;
  const QString ext = blocks ? QStringLiteral(".blocks.json") : QStringLiteral(".py");
  const QString name = QFileDialog::getSaveFileName(this, blocks ? tr("Save blocks") : tr("Save Python script"), m_fileName.isEmpty() ? m_suggested : m_fileName,
                       blocks ? tr("Blocks (*.blocks.json)") : tr("Python (*.py)"));
  if (name.isEmpty())
    return false;
  m_fileName = name.endsWith(ext) ? name : name + ext;
  m_suggested.clear();
  return save();
}

bool AutomationDocument::openFile(const QString &fileName)
{
  QFile f(fileName);
  if (!f.open(QIODevice::ReadOnly))
  {
    QMessageBox::warning(this, tr("Open"), tr("Could not open %1: %2").arg(fileName, f.errorString()));
    return false;
  }
  m_fileName = fileName.startsWith(":") ? QString() : fileName;
  // a sample: its name for the tab and for Save as
  m_suggested = fileName.startsWith(":") ? QFileInfo(fileName).fileName() : QString();
  if (!fileName.endsWith(".blocks.json"))
  {
    m_python->setPlainText(QString::fromUtf8(f.readAll()));
    setMode(Mode::Python);
    setUnmodified();
    return true;
  }
  QString error;
  m_model->fromJson(QJsonDocument::fromJson(f.readAll()).object(), &error);
  if (!error.isEmpty())
    QMessageBox::warning(this, tr("Open"), error);
  m_undo->clear();
  setMode(Mode::Blocks);
  QTimer::singleShot(0, m_workspace, &WorkspaceView::showBlocks);   // after the tab has its size
  setUnmodified();
  return true;
}

void AutomationDocument::newScript(Mode mode)
{
  m_fileName.clear();
  m_suggested.clear();
  m_model->clear();
  m_undo->clear();
  m_python->setPlainText(mode == Mode::Python
                         ? QStringLiteral("import qtdmm\n\nwith qtdmm.connect() as qd:\n    pass\n") : QString());
  setMode(mode);
  setUnmodified();
}

bool AutomationDocument::convertToPython(bool ask)
{
  if (m_mode != Mode::Blocks)
    return false;
  if (ask && QMessageBox::question(this, tr("Edit as Python"),
                                   tr("Edit this script as Python?\n\nThere is no way back to the blocks: they cannot be made from the Python again. "
                                      "A blocks file already saved stays as it is; the Python is saved as a file of its own."),
                                   QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
    return false;
  PythonGenerator gen;
  m_python->setPlainText(gen.generate(*m_model));
  // Save asks for the file: a .py of that name may be there already
  const QString base = m_fileName.isEmpty() ? m_suggested : m_fileName;
  if (base.endsWith(".blocks.json"))
    m_suggested = base.chopped(int(QStringLiteral(".blocks.json").size())) + ".py";
  m_fileName.clear();
  m_model->clear();
  m_undo->clear();
  setMode(Mode::Python);
  m_python->document()->setModified(true);   // not saved yet: the .py does not exist
  emit titleChanged();
  return true;
}

void AutomationDocument::setSuggestions(std::function<QStringList(const QString &kind)> suggestions)
{
  m_workspace->setSuggestions(std::move(suggestions));
}

void AutomationDocument::zoomBy(double factor)
{
  if (m_mode == Mode::Blocks)
  {
    if (factor == 0)
      m_workspace->resetZoom();
    else
      m_workspace->zoomBy(factor);
    return;
  }
  m_pythonZoom = factor == 0 ? 100 : qBound(50, int(m_pythonZoom * factor + 0.5), 400);
  QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  font.setPointSizeF(font.pointSizeF() * m_pythonZoom / 100);
  m_python->setCodeFont(font);
}

void AutomationDocument::exportPython()
{
  QString suggestion = m_fileName.isEmpty() ? m_suggested : m_fileName;
  suggestion.replace(".blocks.json", ".py");
  const QString name = QFileDialog::getSaveFileName(this, tr("Export Python"), suggestion, tr("Python (*.py)"));
  if (name.isEmpty())
    return;
  QSaveFile f(name);
  PythonGenerator gen;
  if (!f.open(QIODevice::WriteOnly) || f.write(gen.generate(*m_model).toUtf8()) < 0 || !f.commit())
    QMessageBox::warning(this, tr("Export Python"), tr("Could not write %1: %2").arg(name, f.errorString()));
}
