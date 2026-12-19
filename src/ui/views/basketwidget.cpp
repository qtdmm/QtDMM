// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/views/basketwidget.h"

#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/workspacefile.h"
#include "ui/scripteditor.h"
#include "recording/zipfile.h"
#include "ui/plaintext.h"

#include <algorithm>

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

/// The files of the basket; the folders of a kind directly in it show the
/// name project.qtdmm has for them in the language of the program.
class ProjectFileModel : public QFileSystemModel
{
public:
  using QFileSystemModel::QFileSystemModel;

  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
  {
    // the symbols of the set chosen (with System the desktop's first), not
    // whatever Qt finds: a dark folder on a dark window was hard to see
    if (role == Qt::DecorationRole && index.column() == 0)
    {
      const QString name = BasketWidget::fileIconName(fileName(index), isDir(index));
      const QIcon icon = name.isEmpty() ? QIcon() : QIcon::fromTheme(name);
      if (!icon.isNull())
        return icon;
    }
    const QString shown = (role == Qt::DisplayRole || role == Qt::EditRole) ? shownName(index) : QString();
    return shown.isEmpty() ? QFileSystemModel::data(index, role) : QVariant(shown);
  }

  // F2 and Enter without a change: the name on disk stays
  bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override
  {
    const QString shown = role == Qt::EditRole ? shownName(index) : QString();
    if (!shown.isEmpty() && value.toString() == shown)
      return true;
    return QFileSystemModel::setData(index, value, role);
  }

private:
  QString shownName(const QModelIndex &index) const
  {
    if (index.column() != 0 || !isDir(index))
      return QString();
    const QString project = rootPath();
    if (filePath(index.parent()) != project)
      return QString();
    // project.qtdmm read again only when it changed
    const QDateTime changed = QFileInfo(ProjectFolder::projectFile(project)).lastModified();
    if (project != m_project || changed != m_changed)
    {
      m_project = project;
      m_changed = changed;
      m_shown.clear();
      const QString language = QLocale().name().section('_', 0, 0);
      const QJsonObject folders = BasketWidget::readProject(project).value("folders").toObject();
      for (auto it = folders.begin(); it != folders.end(); ++it)
        m_shown.insert(it.key(), it.value().toObject().value(language).toString());
    }
    // not fileName(): it asks data() for the name shown
    const QString name = QFileSystemModel::data(index, FileNameRole).toString();
    const QString shown = m_shown.value(name);   // none in this language: the name on disk
    return shown == name ? QString() : shown;
  }

  mutable QString                 m_project;
  mutable QDateTime               m_changed;
  mutable QHash<QString, QString> m_shown;   ///< name on disk -> name shown
};

BasketWidget::BasketWidget(QWidget *parent) :
  QWidget(parent)
{
  setWindowTitle(tr("Project"));
  setAcceptDrops(true);
  m_pages = new QStackedWidget(this);
  auto *outer = new QVBoxLayout(this);
  outer->setContentsMargins(0, 0, 0, 0);
  outer->addWidget(m_pages);

  m_newAction = new QAction(tr("&New project..."), this);
  m_openAction = new QAction(tr("&Open project..."), this);
  m_closeAction = new QAction(tr("&Close project"), this);
  connect(m_newAction, &QAction::triggered, this, &BasketWidget::newSLOT);
  connect(m_openAction, &QAction::triggered, this, &BasketWidget::openSLOT);
  // [E 25.11.] closed is back in the default project, made anew when gone
  connect(m_closeAction, &QAction::triggered, this, [this]
  {
    if (m_leaveCheck && !m_leaveCheck(Leave::Close))
      return;
    setFolder(ensureDefaultProject());
    Q_EMIT projectOpened();
  });
  m_describeAction = new QAction(tr("&Description..."), this);
  connect(m_describeAction, &QAction::triggered, this, &BasketWidget::describeSLOT);
  m_exportAction = new QAction(tr("E&xport project as file..."), this);
  connect(m_exportAction, &QAction::triggered, this, &BasketWidget::exportSLOT);

  // no basket open: what it is and how to get one
  auto *none = new QWidget(m_pages);
  auto *noneLayout = new QVBoxLayout(none);
  auto *what = new QLabel(tr("A project keeps its files in one folder: its benches, recordings, "
                             "pictures, PDFs, LabPlot projects."), none);
  what->setWordWrap(true);
  what->setAlignment(Qt::AlignCenter);
  auto *create = new QPushButton(m_newAction->text(), none);
  auto *choose = new QPushButton(m_openAction->text(), none);
  connect(create, &QPushButton::clicked, m_newAction, &QAction::trigger);
  connect(choose, &QPushButton::clicked, m_openAction, &QAction::trigger);
  noneLayout->addStretch();
  noneLayout->addWidget(what);
  noneLayout->addWidget(create, 0, Qt::AlignCenter);
  noneLayout->addWidget(choose, 0, Qt::AlignCenter);
  noneLayout->addStretch();
  m_pages->addWidget(none);

  // the basket: its folder, a bar, the files
  auto *page = new QWidget(m_pages);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(4, 4, 4, 4);
  auto *bar = new QHBoxLayout;
  // its name; a click offers another basket
  m_title = new QToolButton(page);
  m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  m_title->setPopupMode(QToolButton::InstantPopup);
  m_title->setToolButtonStyle(Qt::ToolButtonTextOnly);
  m_title->setAutoRaise(true);
  auto *baskets = new QMenu(m_title);
  baskets->addAction(m_describeAction);
  baskets->addSeparator();
  baskets->addActions({ m_newAction, m_openAction });
  baskets->addSeparator();
  baskets->addAction(m_exportAction);
  baskets->addSeparator();
  baskets->addAction(m_closeAction);
  m_title->setMenu(baskets);
  // icons only: the window is often a narrow column
  auto *add = new QToolButton(page);
  add->setText(tr("&Add..."));
  add->setIcon(QIcon::fromTheme("list-add", style()->standardIcon(QStyle::SP_FileDialogNewFolder)));
  add->setToolButtonStyle(Qt::ToolButtonIconOnly);
  add->setAutoRaise(true);
  add->setToolTip(tr("Copy files into the project"));
  connect(add, &QToolButton::clicked, this, &BasketWidget::addSLOT);
  // a photo of the setup: into "photos", with a note in the graph (PhotoDlg)
  auto *photo = new QToolButton(page);
  photo->setObjectName("ui_basketPhoto");
  photo->setText(tr("&Photo..."));
  photo->setIcon(QIcon::fromTheme("camera-photo"));
  photo->setToolButtonStyle(Qt::ToolButtonIconOnly);
  photo->setAutoRaise(true);
  photo->setToolTip(tr("Photo of the setup into the project, with a note in the graph"));
  connect(photo, &QToolButton::clicked, this, &BasketWidget::photoRequested);
  auto *open = new QToolButton(page);
  open->setText(tr("Open &folder"));
  open->setIcon(QIcon::fromTheme("document-open", style()->standardIcon(QStyle::SP_DirOpenIcon)));
  open->setToolButtonStyle(Qt::ToolButtonIconOnly);
  open->setAutoRaise(true);
  open->setToolTip(tr("Show the project in the file manager"));
  connect(open, &QToolButton::clicked, this, [this]
  {
    QDir().mkpath(m_folder);
    openWithSystem(m_folder);
  });
  bar->addWidget(m_title, 1);
  bar->addWidget(add);
  bar->addWidget(photo);
  bar->addWidget(open);
  layout->addLayout(bar);
  m_description = new QLabel(page);
  m_description->setTextFormat(Qt::PlainText);   // a project may come from someone else
  m_description->setWordWrap(true);
  m_description->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  layout->addWidget(m_description);
  m_empty = new QLabel(tr("Empty. Drop files here or add them with Add..."), page);
  m_empty->setAlignment(Qt::AlignCenter);
  m_empty->setWordWrap(true);
  m_empty->setEnabled(false);
  layout->addWidget(m_empty);
  m_model = new ProjectFileModel(this);
  m_model->setReadOnly(false);   // renaming in place
  m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
  m_view = new QTreeView(page);
  m_view->setModel(m_model);
  // folders open in place; files and folders are dragged into folders (or
  // out to other programs), drops go to BasketWidget::dropEvent()
  m_view->setDragEnabled(true);
  m_view->setDragDropMode(QAbstractItemView::DragOnly);
  m_model->sort(3, Qt::DescendingOrder);   // newest first
  m_view->setEditTriggers(QAbstractItemView::EditKeyPressed);
  m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
  m_view->setContextMenuPolicy(Qt::CustomContextMenu);
  // the names, newest first: the window is often a narrow column; size,
  // type and date are in the file manager
  for (int column = 1; column < m_model->columnCount(); ++column)
    m_view->setColumnHidden(column, true);
  m_view->setHeaderHidden(true);
  layout->addWidget(m_view, 1);
  connect(m_view, &QTreeView::activated, this, [this](const QModelIndex &index)
  {
    if (!m_model->isDir(index))
      Q_EMIT openRequested(pathAt(index));
  });
  connect(m_view, &QTreeView::customContextMenuRequested, this, &BasketWidget::contextMenu);
  connect(m_model, &QFileSystemModel::directoryLoaded, this, &BasketWidget::updateEmpty);
  connect(m_model, &QAbstractItemModel::rowsInserted, this, &BasketWidget::updateEmpty);
  // the project's own file is QtDMM's, not one of the person's: not listed
  auto hideProjectFile = [this]
  {
    if (m_folder.isEmpty())
      return;
    for (const char *name : { ProjectFolder::kProjectFile, ProjectFolder::kOldProjectFile })
      if (const QModelIndex file = m_model->index(QDir(m_folder).filePath(QString::fromLatin1(name))); file.isValid())
        m_view->setRowHidden(file.row(), file.parent(), true);
  };
  connect(m_model, &QFileSystemModel::directoryLoaded, this, hideProjectFile);
  connect(m_model, &QAbstractItemModel::rowsInserted, this, hideProjectFile);
  connect(m_model, &QAbstractItemModel::layoutChanged, this, hideProjectFile);
  connect(m_model, &QAbstractItemModel::rowsRemoved, this, &BasketWidget::updateEmpty);
  m_pages->addWidget(page);
  showFolder();
}

QString BasketWidget::fileIconName(const QString &fileName, bool dir)
{
  if (dir)
    return QStringLiteral("folder");
  const QString suffix = QFileInfo(fileName).suffix().toLower();
  static const QHash<QString, QString> names = {
    { "csv", "text-csv" }, { "qtdmm-rec", "text-csv" },
    { "xlsx", "x-office-spreadsheet" }, { "ods", "x-office-spreadsheet" },
    { "png", "image-x-generic" }, { "jpg", "image-x-generic" }, { "jpeg", "image-x-generic" },
    { "svg", "image-x-generic" }, { "bmp", "image-x-generic" },
    { "pdf", "application-pdf" },
    { "lml", "office-chart-line" },               // a LabPlot project: the analysis
    { "qtdmm-workspace", "qtdmm-arrange" },       // a bench: its arrangement
    { "txt", "text-x-generic" }, { "log", "text-x-generic" }, { "md", "text-x-generic" },
    { "yaml", "text-x-generic" }, { "json", "text-x-generic" },
  };
  return names.value(suffix);
}

bool BasketWidget::isDocument(const QString &fileName)
{
  // with the types that have an icon here
  static const QSet<QString> more = {
    "odt", "odp", "odg", "docx", "pptx", "rtf", "tsv", "tif", "tiff", "gif", "webp", "heic",
    "mp4", "webm", "mov", "mp3", "ogg", "wav", "zip", "7z", "gz", "xz", "yml", "toml", "ini",
  };
  return !fileIconName(fileName, false).isEmpty() || more.contains(QFileInfo(fileName).suffix().toLower());
}

QString BasketWidget::freeName(const QString &dir, const QString &name)
{
  const QDir d(dir);
  if (!QFileInfo::exists(d.filePath(name)))
    return d.filePath(name);
  const QFileInfo info(name);
  const QString base = info.completeBaseName(), suffix = info.suffix();
  for (int n = 2;; ++n)
  {
    const QString candidate = d.filePath(QString("%1 (%2)%3").arg(base).arg(n)
                                           .arg(suffix.isEmpty() ? QString() : "." + suffix));
    if (!QFileInfo::exists(candidate))
      return candidate;
  }
}

QString BasketWidget::freeBenchName(const QString &project, const QString &name)
{
  QSet<QString> taken;
  if (!project.isEmpty())
  {
    QDirIterator it(project, { "*.qtdmm-workspace" }, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
      const QString file = it.next();
      const std::optional<WorkspaceFile> ws = WorkspaceFile::read(file);
      taken << (ws && !ws->name.isEmpty() ? ws->name : QFileInfo(file).completeBaseName()).toLower();
    }
  }
  QString free = name;
  for (int n = 2; taken.contains(free.toLower()); ++n)
    free = QString("%1 (%2)").arg(name).arg(n);
  return free;
}

QString BasketWidget::projectOf(const QString &file, const QString &open)
{
  const QString openDir = open.isEmpty() ? QString() : QDir(open).absolutePath();
  QDir dir = QFileInfo(file).absoluteDir();
  while (true)
  {
    if (dir.absolutePath() == openDir || dir.exists(ProjectFolder::kProjectFile) || dir.exists(ProjectFolder::kOldProjectFile))
      return dir.absolutePath();
    if (!dir.cdUp())
      return QString();
  }
}

void BasketWidget::setFolder(const QString &folder)
{
  const QString dir = folder.isEmpty() ? QString() : QDir(folder).absolutePath();
  if (dir == m_folder)
    return;
  m_folder = dir;
  ProjectFolder::set(dir);
  showFolder();
  Q_EMIT folderChanged(m_folder);
}

void BasketWidget::newSLOT()
{
  // the name first, as for a bench; the folder is made in the projects'
  // folder [E 29.11.]; then what becomes of the bench (the leave check asks
  // with the name)
  QInputDialog dlg(this);
  dlg.setWindowTitle(tr("New project"));
  dlg.setLabelText(tr("&Name:"));
  dlg.setOkButtonText(tr("&Make"));
  if (dlg.exec() != QDialog::Accepted)
    return;
  QString name = dlg.textValue().trimmed();
  name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  if (name.isEmpty())
    return;
  QDir().mkpath(m_baseFolder);
  const QString dir = QDir(m_baseFolder).filePath(freeName(m_baseFolder, name));
  m_newName = QFileInfo(dir).fileName();
  const bool leave = !m_leaveCheck || m_leaveCheck(Leave::New);
  if (!leave)
  {
    m_newName.clear();
    return;
  }
  if (!QDir().mkpath(dir) || !writeProjectFile(dir))
  {
    m_newName.clear();
    Q_EMIT error(tr("Project: cannot make the folder %1").arg(QDir::toNativeSeparators(dir)));
    return;
  }
  m_newName.clear();
  setFolder(dir);
  Q_EMIT projectOpened();
}

void BasketWidget::setBaseFolder(const QString &folder)
{
  m_baseFolder = folder;
  ProjectFolder::setNewProjectsDir(folder);
}

QString BasketWidget::ensureDefaultProject(bool make)
{
  const QString dir = ProjectFolder::defaultProject();
  if (dir.isEmpty())
    return QString();
  // not made before it is needed: only opened, nothing written
  if (!make && !QFileInfo(dir).isDir())
    return dir;
  if (!QDir().mkpath(dir))
    return QString();
  // deleted or damaged by hand: a new, empty one; the person's files stay
  bool ok = false;
  readProject(dir, &ok);
  const QString file = ProjectFolder::projectFile(dir);
  if (QFileInfo::exists(file) && !ok)
  {
    const QString broken = file + QStringLiteral(".broken");
    QFile::remove(broken);
    QFile::rename(file, broken);
  }
  return writeProjectFile(dir) ? dir : QString();
}

bool BasketWidget::writeProjectFile(const QString &dir)
{
  // one of before 27.1 counts (and is renamed on the next write)
  const QString file = ProjectFolder::projectFile(dir);
  if (QFile::exists(file))
    return true;
  const QJsonObject project{ { "format", 1 },
                             { "name", QFileInfo(dir).fileName() },
                             { "description", QString() },
                             { "created", QDateTime::currentDateTime().toString(Qt::ISODate) },
                             { "qtdmm", QCoreApplication::applicationVersion() } };
  return SafeFile::write(file, QJsonDocument(project).toJson());
}

QString BasketWidget::projectName(const QString &dir)
{
  // its folder is "default" in every language, its name is the program's
  if (ProjectFolder::isDefault(dir))
    return tr("Default");
  const QString name = readProject(dir).value("name").toString();
  return name.isEmpty() ? QFileInfo(dir).fileName() : name;
}

QJsonObject BasketWidget::readProject(const QString &dir, bool *ok)
{
  if (ok)
    *ok = true;
  QFile file(ProjectFolder::projectFile(dir));
  if (!file.open(QIODevice::ReadOnly))
    return {};
  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (ok)
    *ok = doc.isObject();
  return doc.object();
}

bool BasketWidget::setProjectDescription(const QString &dir, const QString &text)
{
  return setProjectValue(dir, "description", text);
}

bool BasketWidget::setProjectValue(const QString &dir, const QString &key, const QJsonValue &value)
{
  if (!writeProjectFile(dir))
    return false;
  const ProjectFolder::ProjectLock lock(dir);
  bool ok = false;
  QJsonObject project = readProject(dir, &ok);
  if (!ok)
    return false;   // broken by hand: kept, not overwritten with this key alone
  if (project.value(key) == value)
    return true;
  project[key] = value;
  return SafeFile::write(ProjectFolder::projectFileToWrite(dir), QJsonDocument(project).toJson());
}

void BasketWidget::describeSLOT()
{
  bool ok = false;
  const QString text = QInputDialog::getMultiLineText(this, tr("Project description"),
                                                      tr("What the project is about:"),
                                                      readProject(m_folder).value("description").toString(), &ok);
  if (!ok)
    return;
  if (!setProjectDescription(m_folder, text.trimmed()))
    Q_EMIT error(tr("Project: cannot write %1")
                   .arg(QDir::toNativeSeparators(ProjectFolder::projectFile(m_folder))));
  showFolder();
}

bool BasketWidget::exportProject(const QString &dir, const QString &zipFile, QString *failed)
{
  auto fail = [failed](const QString &why)
  {
    if (failed)
      *failed = why;
    return false;
  };
  const QDir root(dir);
  if (!root.exists())
    return fail(tr("there is no folder %1").arg(QDir::toNativeSeparators(dir)));
  const QString top = QFileInfo(root.absolutePath()).fileName();
  const QString target = QFileInfo(zipFile).absoluteFilePath();
  // sorted: the same basket gives the same archive
  QStringList files;
  // no links: a project of someone else could have one to a file of the user's
  QDirIterator it(root.absolutePath(), QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
  while (it.hasNext())
  {
    const QString path = it.next();
    const QString name = root.relativeFilePath(path);
    // hidden folders (.git, a file manager's) and the archive itself stay out
    if (path == target || ProjectFolder::isProjectFile(name) || name.startsWith('.') || name.contains("/."))
      continue;
    files << name;
  }
  files.sort();

  // already packed: stored as they are, deflating them again gains nothing
  static const QStringList packed{ "zip", "qtdmm-rec", "xlsx", "ods", "odt", "docx", "png", "jpg", "jpeg",
                                   "pdf", "gz", "xz", "bz2", "7z", "mp4", "webm" };
  ZipWriter zip;
  QJsonArray manifest;
  for (const QString &name : files)
  {
    QFile file(root.filePath(name));
    if (!file.open(QIODevice::ReadOnly))
      return fail(tr("cannot read %1").arg(QDir::toNativeSeparators(file.fileName())));
    const QByteArray data = file.readAll();
    const QFileInfo info(file);
    if (!zip.add((top + '/' + name).toUtf8(), data, packed.contains(info.suffix().toLower()), info.lastModified()))
      return fail(tr("the project is too large for a ZIP file (4 GB)"));
    manifest.append(QJsonObject{ { "path", name },
                                 { "size", double(data.size()) },
                                 { "sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) } });
  }
  QJsonObject project = readProject(dir);
  if (!project.contains("name"))
    project["name"] = top;
  if (!project.contains("format"))
    project["format"] = 1;
  project["export"] = QJsonObject{ { "date", QDateTime::currentDateTime().toString(Qt::ISODate) },
                                   { "qtdmm", QCoreApplication::applicationVersion() },
                                   { "files", manifest } };
  if (!zip.add((top + '/' + QString::fromLatin1(ProjectFolder::kProjectFile)).toUtf8(), QJsonDocument(project).toJson(), false,
               QDateTime::currentDateTime()))
    return fail(tr("the project is too large for a ZIP file (4 GB)"));

  if (!SafeFile::write(zipFile, zip.finish()))
    return fail(tr("cannot write %1").arg(QDir::toNativeSeparators(zipFile)));
  return true;
}

void BasketWidget::exportSLOT()
{
  if (m_folder.isEmpty())
    return;
  // next to the basket, not in it
  const QFileInfo folder(m_folder);
  const QString zipFile = QFileDialog::getSaveFileName(this, tr("Export project as file"),
                                                       folder.absoluteDir().filePath(folder.fileName() + '.' + ProjectFolder::kPackedSuffix),
                                                       tr("QtDMM project (*.%1)").arg(ProjectFolder::kPackedSuffix));
  if (zipFile.isEmpty())
    return;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  QString why;
  const bool ok = exportProject(m_folder, zipFile, &why);
  QApplication::restoreOverrideCursor();
  if (!ok)
    Q_EMIT error(tr("Export project: %1").arg(why));
}

namespace
{
/// The one folder all of the files @p names lie in (as exportProject() packs
/// them), empty when they lie in more or at the top.
QString zipTop(const QStringList &names)
{
  if (names.isEmpty())
    return QString();
  const QString top = names.first().section('/', 0, 0);
  const bool all = std::all_of(names.cbegin(), names.cend(), [&top](const QString &n) { return n.startsWith(top + '/'); });
  return all ? top : QString();
}

/// The file @p in as bytes, mapped rather than read where that works; valid
/// while @p in is open.
QByteArray mapped(QFile &in)
{
  if (const uchar *data = in.size() > 0 ? in.map(0, in.size()) : nullptr)
    return QByteArray::fromRawData(reinterpret_cast<const char *>(data), qsizetype(in.size()));
  return in.readAll();
}
}

QString BasketWidget::zipProjectName(const QString &zipFile)
{
  QFile in(zipFile);
  if (!in.open(QIODevice::ReadOnly))
    return QString();
  const std::optional<QStringList> names = zipNames(mapped(in));
  if (!names || names->isEmpty())
    return QString();
  const QString top = zipTop(*names);
  return top.isEmpty() ? QFileInfo(zipFile).completeBaseName() : top;
}

bool BasketWidget::importProject(const QString &zipFile, const QString &baseDir, QString *folder, QString *failed)
{
  auto fail = [failed](const QString &why)
  {
    if (failed)
      *failed = why;
    return false;
  };
  QFile in(zipFile);
  if (!in.open(QIODevice::ReadOnly))
    return fail(tr("cannot read %1").arg(QDir::toNativeSeparators(zipFile)));
  const QByteArray zip = mapped(in);
  const QString damaged = tr("%1 is no ZIP file, is damaged or unpacks to too much").arg(QDir::toNativeSeparators(zipFile));
  const std::optional<QStringList> names = zipNames(zip);
  if (!names)
    return fail(damaged);
  if (names->isEmpty())
    return fail(tr("%1 is empty").arg(QDir::toNativeSeparators(zipFile)));

  // no path out of the folder: none absolute, none with "..", no drive, no
  // empty part ("Bench//home/x" is absolute once the top folder is cut off)
  static const QRegularExpression drive(QStringLiteral("^[A-Za-z]:"));
  for (const QString &file : *names)
  {
    const QStringList parts = file.split('/');
    const bool bad = file.contains('\\') || std::any_of(parts.cbegin(), parts.cend(), [](const QString &part) {
      return part.isEmpty() || part == QLatin1String("..") || part == QLatin1String(".") || part.contains(drive);
    });
    if (bad)
      return fail(tr("%1 has a file outside its folder: %2").arg(QDir::toNativeSeparators(zipFile), file));
  }
  // one folder at the top (as exportProject() packs it): the basket's name
  const QString top = zipTop(*names);
  auto inside = [&top](const QString &file) { return top.isEmpty() ? file : file.mid(top.size() + 1); };
  const QString name = top.isEmpty() ? QFileInfo(zipFile).completeBaseName() : top;

  // [E 25.11.] a project's ZIP only: any other is not unpacked
  QString projectFile;
  for (const QString &file : *names)
    if (ProjectFolder::isProjectFile(inside(file)))
      projectFile = file;
  if (projectFile.isEmpty())
    return fail(tr("%1 is no QtDMM project: it has no project file").arg(QDir::toNativeSeparators(zipFile)));
  constexpr qint64 kMaxProjectFile = qint64(16) << 20;
  const std::optional<QByteArray> json = zipEntry(zip, projectFile, kMaxProjectFile);
  if (!json)
    return fail(damaged);
  QJsonObject project = QJsonDocument::fromJson(*json).object();
  // what the export listed is there, unchanged: path, size and checksum
  QHash<QString, QJsonObject> listed;
  for (const QJsonValue &v : project.value("export").toObject().value("files").toArray())
    listed.insert(v.toObject().value("path").toString(), v.toObject());
  project.remove("export");

  // a folder of its own, beside any of the same name
  QString target = QDir(baseDir).filePath(name);
  for (int n = 2; QFileInfo::exists(target); ++n)
    target = QDir(baseDir).filePath(QString("%1 %2").arg(name).arg(n));
  // a copy beside one of the same name is called as its folder ("Bench 2")
  if (QFileInfo(target).fileName() != name)
    project["name"] = QFileInfo(target).fileName();
  if (!QDir().mkpath(target))
    return fail(tr("cannot make the folder %1").arg(QDir::toNativeSeparators(target)));
  const QDir dir(target);
  // each file checked and written before the next is unpacked: one at a time in memory
  QString why;
  QStringList wrong;
  auto unpack = [&](const ZipFileEntry &f)
  {
    const QString path = inside(f.name);
    if (const auto it = listed.constFind(path); it != listed.cend())
    {
      if (f.data.size() != qint64(it->value("size").toDouble())
          || QCryptographicHash::hash(f.data, QCryptographicHash::Sha256).toHex() != it->value("sha256").toString().toLatin1())
        wrong << path;
      listed.erase(it);
    }
    // nothing is kept any more, only the list of them is completed
    if (!wrong.isEmpty())
      return true;
    const bool own = f.name == projectFile;
    // an export of before 27.1 has project.json: unpacked as project.qtdmm
    const QString out = QDir::cleanPath(dir.absoluteFilePath(own ? QString::fromLatin1(ProjectFolder::kProjectFile) : path));
    // checked above already; the last word before writing
    if (!out.startsWith(dir.absolutePath() + '/'))
      why = tr("%1 has a file outside its folder: %2").arg(QDir::toNativeSeparators(zipFile), f.name);
    else if (!QDir().mkpath(QFileInfo(out).absolutePath())
             || !SafeFile::write(out, own ? QJsonDocument(project).toJson() : f.data))
      why = tr("cannot write %1").arg(QDir::toNativeSeparators(out));
    return why.isEmpty();
  };
  // what exportProject() writes at most
  constexpr qint64 kMaxTotal = qint64(4) << 30;
  if (!zipVisit(zip, kMaxTotal, unpack) && why.isEmpty())
    why = damaged;
  if (why.isEmpty())
    wrong << listed.keys();
  if (why.isEmpty() && !wrong.isEmpty())
    why = tr("missing or changed since the export: %1").arg(wrong.join(", "));
  if (!why.isEmpty())
  {
    QDir(target).removeRecursively();   // made just now, nothing of the user's in it
    return fail(why);
  }
  if (folder)
    *folder = target;
  return true;
}

void BasketWidget::openSLOT()
{
  if (m_leaveCheck && !m_leaveCheck(Leave::Open))
    return;
  // [E 25.11.] one way in: the project's own file, or a project packed into one;
  // the folder for new projects made first, else the dialog takes it for a name
  QDir().mkpath(m_baseFolder);
  const QString file = QFileDialog::getOpenFileName(this, tr("Open project"), m_folder.isEmpty() ? m_baseFolder : m_folder,
                                                    tr("QtDMM project (%1 %2 *.%3 *.zip)")
                                                      .arg(ProjectFolder::kProjectFile, ProjectFolder::kOldProjectFile, ProjectFolder::kPackedSuffix));
  if (!file.isEmpty())
    openProjectFile(file, false);   // asked above already
}

bool BasketWidget::openProjectFile(const QString &file, bool askLeave)
{
  if (askLeave && m_leaveCheck && !m_leaveCheck(Leave::Open))
    return false;
  // a packed one (*.qtdmm-project, an export before 27.1 as *.zip)
  const QString suffix = QFileInfo(file).suffix();
  if (suffix.compare("zip", Qt::CaseInsensitive) == 0 || suffix == QLatin1String(ProjectFolder::kPackedSuffix))
  {
    if (!openZip(file))
      return false;
  }
  else
    setFolder(QFileInfo(file).absolutePath());
  Q_EMIT projectOpened();
  return true;
}

bool BasketWidget::openZip(const QString &zipFile)
{
  // one of the same name there: never overwritten
  const QString name = zipProjectName(zipFile);
  const QString existing = name.isEmpty() ? QString() : QDir(m_baseFolder).filePath(name);
  if (!existing.isEmpty() && QFileInfo::exists(existing))
  {
    QString copy = existing;
    for (int n = 2; QFileInfo::exists(copy); ++n)
      copy = QDir(m_baseFolder).filePath(QString("%1 %2").arg(name).arg(n));
    QMessageBox question(QMessageBox::Question, tr("Open project"),
                         plainText(tr("A project \u201c%1\u201d is there already:\n%2").arg(name, QDir::toNativeSeparators(existing))),
                         QMessageBox::Cancel, this);
    QPushButton *open = question.addButton(tr("Open &that one"), QMessageBox::AcceptRole);
    QPushButton *unpack = question.addButton(tr("Unpack as &copy (%1)").arg(QFileInfo(copy).fileName()), QMessageBox::ActionRole);
    question.setDefaultButton(open);
    question.exec();
    if (question.clickedButton() == open)
    {
      setFolder(existing);
      return true;
    }
    if (question.clickedButton() != unpack)
      return false;
  }
  QApplication::setOverrideCursor(Qt::WaitCursor);
  QString folder, why;
  const bool ok = importProject(zipFile, m_baseFolder, &folder, &why);
  QApplication::restoreOverrideCursor();
  if (!ok)
  {
    // in a dialog: the status line is easily missed after a file dialog
    QMessageBox::warning(this, tr("Open project"), plainText(tr("Open project: %1").arg(why)));
    return false;
  }
  setFolder(folder);
  Q_EMIT error(tr("Project unpacked to %1").arg(QDir::toNativeSeparators(folder)));
  return true;
}

void BasketWidget::showFolder()
{
  m_pages->setCurrentIndex(m_folder.isEmpty() ? 0 : 1);
  // the default project is not closed: it is where closing goes
  m_closeAction->setVisible(!m_folder.isEmpty() && !ProjectFolder::isDefault(m_folder));
  if (m_folder.isEmpty())
    return;
  m_title->setText(projectName(m_folder));
  const QString description = readProject(m_folder).value("description").toString();
  m_description->setText(description);
  m_description->setVisible(!description.isEmpty());
  m_title->setToolTip(plainText(QDir::toNativeSeparators(m_folder)));
  // a folder that is not there yet shows nothing, not the whole disk
  const bool there = QFileInfo(m_folder).isDir();
  m_model->setRootPath(there ? m_folder : QString());
  m_view->setRootIndex(there ? m_model->index(m_folder) : QModelIndex());
  m_view->setVisible(there);
  updateEmpty();
}

void BasketWidget::refresh()
{
  // the model watches a folder that is there; one made since was not
  if (m_view->isHidden() || m_model->rootPath() != m_folder)
    showFolder();
  else
    updateEmpty();
}

void BasketWidget::updateEmpty()
{
  const bool there = !m_folder.isEmpty() && QFileInfo(m_folder).isDir();
  // the project file alone is empty to the person: it is not listed
  const QStringList entries = there ? QDir(m_folder).entryList(QDir::AllEntries | QDir::NoDotAndDotDot)
                                    : QStringList();
  m_empty->setVisible(std::all_of(entries.cbegin(), entries.cend(), ProjectFolder::isProjectFile));
}

QStringList BasketWidget::addFiles(const QStringList &files, const QString &dir)
{
  QStringList added;
  if (m_folder.isEmpty() || files.isEmpty())
    return added;
  // into the project itself: each into the folder of its kind
  const bool sort = dir.isEmpty() || QDir(dir) == QDir(m_folder);
  if (!QDir().mkpath(sort ? m_folder : dir))
  {
    Q_EMIT error(tr("Project: cannot make the folder %1").arg(QDir::toNativeSeparators(sort ? m_folder : dir)));
    return added;
  }
  for (const QString &file : files)
  {
    const QFileInfo info(file);
    const QString into = !sort ? dir : info.isFile() ? ProjectFolder::dirFor(m_folder, ProjectFolder::kindOf(file))
                                                     : m_folder;
    // a file already there stays as it is
    if (info.absoluteDir() == QDir(into))
      continue;
    const QString target = freeName(into, info.fileName());
    if (!info.isFile() || !QFile::copy(file, target))
      Q_EMIT error(tr("Project: cannot copy %1").arg(QDir::toNativeSeparators(file)));
    else
      added << target;
  }
  if (!m_view->isVisible())
    showFolder();
  return added;
}

QString BasketWidget::newFolder(const QString &dir)
{
  if (m_folder.isEmpty())
    return QString();
  const QString path = freeName(dir.isEmpty() ? m_folder : dir, tr("New folder"));
  if (!QDir().mkpath(path))
  {
    Q_EMIT error(tr("Project: cannot make the folder %1").arg(QDir::toNativeSeparators(path)));
    return QString();
  }
  return path;
}

QStringList BasketWidget::moveInto(const QStringList &paths, const QString &dir)
{
  QStringList moved;
  const QString into = QDir(dir).absolutePath();
  for (const QString &path : paths)
  {
    const QFileInfo info(path);
    const QString from = info.absoluteFilePath();
    // not into itself or a folder under itself, nor where it is
    if (into == from || into.startsWith(from + '/') || info.absolutePath() == into || !info.exists())
      continue;
    const QString target = freeName(into, info.fileName());
    if (QFile::rename(from, target))
      moved << target;
    else
      Q_EMIT error(tr("Project: cannot move %1").arg(QDir::toNativeSeparators(from)));
  }
  return moved;
}

void BasketWidget::addSLOT()
{
  addFiles(QFileDialog::getOpenFileNames(this, tr("Add to the project")));
}

void BasketWidget::openWithSystem(const QString &path)
{
  // Python is edited, not run: Windows' launcher runs what it opens. A
  // compiled or zipped one has nothing to edit and is not opened at all
  const QString suffix = QFileInfo(path).suffix().toLower();
  if (suffix == "pyc" || suffix == "pyo" || suffix == "pyz")
  {
    Q_EMIT error(tr("%1 is a Python program: QtDMM does not open it").arg(QDir::toNativeSeparators(path)));
    return;
  }
  // what a double click runs on Windows is in no list to be had (.exe, .bat,
  // .js, .lnk ...): documents open, anything else asks first (R25-09)
  if (!QFileInfo(path).isDir() && !isDocument(path) && suffix != "py" && suffix != "pyw")
  {
    QMessageBox box(QMessageBox::Warning, tr("Open with the system"),
                    plainText(tr("%1 is no document QtDMM knows. It may be a program, and opening it may run it: "
                                 "open it only if you know where it comes from.").arg(QDir::toNativeSeparators(path))),
                    QMessageBox::Cancel, this);
    const QPushButton *open = box.addButton(tr("&Open"), QMessageBox::AcceptRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != open)
      return;
  }
  const bool opened = suffix == "py" || suffix == "pyw" ? ScriptEditor::openExternally(path)
                                                        : QDesktopServices::openUrl(QUrl::fromLocalFile(path));
  if (!opened)
    Q_EMIT error(tr("No program opens %1").arg(QDir::toNativeSeparators(path)));
}

QString BasketWidget::pathAt(const QModelIndex &index) const
{
  return m_model->filePath(index);
}

void BasketWidget::contextMenu(const QPoint &pos)
{
  const QModelIndex index = m_view->indexAt(pos);
  QMenu menu(this);
  if (index.isValid())
  {
    const QString path = pathAt(index);
    connect(menu.addAction(tr("&Open")), &QAction::triggered, this, [this, path]
    {
      if (QFileInfo(path).isDir())
        openWithSystem(path);
      else
        Q_EMIT openRequested(path);
    });
    if (QFileInfo(path).suffix().compare("py", Qt::CaseInsensitive) == 0)
      connect(menu.addAction(QIcon::fromTheme("media-playback-start"), tr("R&un script")), &QAction::triggered, this,
              [this, path] { Q_EMIT runRequested(path); });
    connect(menu.addAction(tr("Open &with the system")), &QAction::triggered, this,
            [this, path] { openWithSystem(path); });
    connect(menu.addAction(tr("&Rename")), &QAction::triggered, this, [this, index] { m_view->edit(index); });
    menu.addSeparator();
    connect(menu.addAction(tr("Move to &trash")), &QAction::triggered, this, [this]
    {
      // the rows selected; a right click selects the row it is on
      QStringList paths;
      for (const QModelIndex &row : m_view->selectionModel()->selectedRows())
        paths << pathAt(row);
      for (const QString &p : std::as_const(paths))
        if (!QFile::moveToTrash(p))
          Q_EMIT error(tr("Project: cannot move %1 to the trash").arg(QDir::toNativeSeparators(p)));
    });
    menu.addSeparator();
  }
  // in the folder clicked on, beside the file clicked on, else at the top;
  // named at once
  const QString dir = dirAt(pos);
  connect(menu.addAction(QIcon::fromTheme("folder-new"), tr("New &folder")), &QAction::triggered, this, [this, dir]
  {
    const QString path = newFolder(dir);
    if (path.isEmpty())
      return;
    m_view->expand(m_model->index(dir));
    // the model sees the folder a moment later
    QTimer::singleShot(200, this, [this, path]
    {
      const QModelIndex index = m_model->index(path);
      if (index.isValid())
      {
        m_view->setCurrentIndex(index);
        m_view->edit(index);
      }
    });
  });
  connect(menu.addAction(tr("&Add...")), &QAction::triggered, this,
          [this, dir] { addFiles(QFileDialog::getOpenFileNames(this, tr("Add to the project")), dir); });
  menu.exec(m_view->viewport()->mapToGlobal(pos));
}

void BasketWidget::dragEnterEvent(QDragEnterEvent *event)
{
  if (!m_folder.isEmpty() && event->mimeData()->hasUrls())
    event->acceptProposedAction();
}

void BasketWidget::dragMoveEvent(QDragMoveEvent *event)
{
  // the folder it would go into, selected while over it
  const QPoint pos = m_view->viewport()->mapFrom(this, event->position().toPoint());
  const QModelIndex index = m_view->indexAt(pos);
  if (index.isValid() && m_model->isDir(index))
    m_view->setCurrentIndex(index);
  if (event->source() == m_view)
  {
    event->setDropAction(Qt::MoveAction);
    event->accept();
  }
  else
    event->acceptProposedAction();
}

QString BasketWidget::dirAt(const QPoint &pos) const
{
  const QModelIndex index = m_view->indexAt(pos);
  if (!index.isValid())
    return m_folder;
  const QString path = pathAt(index);
  return m_model->isDir(index) ? path : QFileInfo(path).absolutePath();
}

void BasketWidget::dropEvent(QDropEvent *event)
{
  QStringList files;
  for (const QUrl &url : event->mimeData()->urls())
    if (url.isLocalFile())
      files << url.toLocalFile();
  const QString dir = dirAt(m_view->viewport()->mapFrom(this, event->position().toPoint()));
  // from the list itself: moved into the folder; from elsewhere: copied
  if (event->source() == m_view)
  {
    moveInto(files, dir);
    event->setDropAction(Qt::MoveAction);
    event->accept();
    return;
  }
  addFiles(files, dir);
  event->acceptProposedAction();
}
