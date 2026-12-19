// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/projectfolder.h"
#include "core/safefile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QLockFile>

#include <optional>

namespace
{
QString &folder()
{
  static QString open;
  return open;
}

bool &sortByType()
{
  static bool on = true;
  return on;
}

struct KindNames
{
  ProjectFolder::Kind kind;
  const char *name;
  const char *de, *fr, *es, *pl;
};

// fixed, not tr(): project.qtdmm carries every language, so a project passed
// on shows the names of the one who opens it [E 09.11.]
const KindNames kNames[] = {
  { ProjectFolder::Benches, "benches", "Messplätze", "Bancs de mesure", "Puestos de medida", "Stanowiska pomiarowe" },
  { ProjectFolder::Recordings, "recordings", "Aufzeichnungen", "Enregistrements", "Grabaciones", "Nagrania" },
  { ProjectFolder::Images, "images", "Bilder", "Images", "Imágenes", "Obrazy" },
  { ProjectFolder::Analysis, "analysis", "Auswertung", "Analyse", "Análisis", "Analiza" },
  { ProjectFolder::Documents, "documents", "Dokumente", "Documents", "Documentos", "Dokumenty" },
  { ProjectFolder::Photos, "photos", "Fotos", "Photos", "Fotos", "Zdjęcia" },
  { ProjectFolder::Scripts, "scripts", "Skripte", "Scripts", "Scripts", "Skrypty" },
};

// project.qtdmm, empty when there is none; none when it is no JSON object
// (edited by hand and broken: not overwritten with what could be read)
std::optional<QJsonObject> readJson(const QString &project)
{
  QFile file(ProjectFolder::projectFile(project));
  if (!file.open(QIODevice::ReadOnly))
    return QJsonObject();
  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject())
    return std::nullopt;
  return doc.object();
}

// enters the folder's names in project.qtdmm (made when missing)
void enterFolder(const QString &project, const KindNames &k)
{
  const ProjectFolder::ProjectLock lock(project);
  const std::optional<QJsonObject> read = readJson(project);
  if (!read)
    return;
  QJsonObject json = *read;
  QJsonObject folders = json.value("folders").toObject();
  if (folders.contains(k.name))
    return;
  folders[k.name] = QJsonObject{ { "en", k.name },
                                 { "de", QString::fromUtf8(k.de) },
                                 { "fr", QString::fromUtf8(k.fr) },
                                 { "es", QString::fromUtf8(k.es) },
                                 { "pl", QString::fromUtf8(k.pl) } };
  json["folders"] = folders;
  SafeFile::write(ProjectFolder::projectFileToWrite(project), QJsonDocument(json).toJson());
}
}

namespace
{
// the names of @p kind, null for Root
const KindNames *namesOf(ProjectFolder::Kind kind)
{
  for (const KindNames &k : kNames)
    if (k.kind == kind)
      return &k;
  return nullptr;
}
}

QString ProjectFolder::projectFile(const QString &project)
{
  const QDir dir(project);
  const QString file = dir.filePath(QString::fromLatin1(kProjectFile));
  if (QFileInfo::exists(file))
    return file;
  const QString old = dir.filePath(QString::fromLatin1(kOldProjectFile));
  return QFileInfo::exists(old) ? old : file;
}

QString ProjectFolder::projectFileToWrite(const QString &project)
{
  const QDir dir(project);
  const QString file = dir.filePath(QString::fromLatin1(kProjectFile));
  const QString old = dir.filePath(QString::fromLatin1(kOldProjectFile));
  if (!QFileInfo::exists(file) && QFileInfo::exists(old))
    QFile::rename(old, file);
  return file;
}

namespace
{
QString s_newProjectsDir;
}

void ProjectFolder::setNewProjectsDir(const QString &dir)
{
  s_newProjectsDir = dir;
}

QString ProjectFolder::newProjectsDir()
{
  return s_newProjectsDir;
}

QString ProjectFolder::defaultProject()
{
  return s_newProjectsDir.isEmpty() ? QString() : QDir(s_newProjectsDir).absoluteFilePath(QStringLiteral("default"));
}

bool ProjectFolder::isDefault(const QString &project)
{
  return !project.isEmpty() && QDir(project).absolutePath() == defaultProject();
}

bool ProjectFolder::isProjectFile(const QString &name)
{
  return name == QLatin1String(kProjectFile) || name == QLatin1String(kOldProjectFile);
}

void ProjectFolder::set(const QString &dir)
{
  folder() = dir;
}

QString ProjectFolder::current()
{
  return folder();
}

void ProjectFolder::setByType(bool on)
{
  sortByType() = on;
}

bool ProjectFolder::byType()
{
  return sortByType();
}

ProjectFolder::Kind ProjectFolder::kindOf(const QString &file)
{
  const QString suffix = QFileInfo(file).suffix().toLower();
  if (suffix == "qtdmm-workspace")
    return Benches;
  if (suffix == "qtdmm-rec" || suffix == "csv")
    return Recordings;
  static const QStringList pictures{ "png", "jpg", "jpeg", "svg", "bmp", "gif", "webp" };
  if (pictures.contains(suffix))
    return Images;
  if (suffix == "lml")
    return Analysis;
  if (suffix == "py")
    return Scripts;
  return Documents;
}

QString ProjectFolder::folderName(Kind kind)
{
  const KindNames *k = namesOf(kind);
  return k ? QString::fromLatin1(k->name) : QString();
}

QString ProjectFolder::dirFor(const QString &project, Kind kind)
{
  const KindNames *k = namesOf(kind);
  if (project.isEmpty() || !k || !byType())
    return project;
  // the names first: the project view shows the folder by them as it appears
  enterFolder(project, *k);
  const QString dir = QDir(project).filePath(k->name);
  return QDir().mkpath(dir) ? dir : project;
}

QString ProjectFolder::proposal(const QString &proposal)
{
  if (folder().isEmpty())
    return proposal;
  const QString name = QFileInfo(proposal).fileName();
  return name.isEmpty() ? folder() : QDir(folder()).filePath(name);
}

ProjectFolder::Proposal::Proposal(const QString &proposal, Kind kind) :
  m_kind(kind)
{
  const QString project = folder();
  const QString name = QFileInfo(proposal).fileName();
  if (project.isEmpty())
  {
    m_path = proposal;
    return;
  }
  QString target = project;
  const KindNames *k = namesOf(kind);
  if (k && byType())
  {
    const QString dir = QDir(project).filePath(k->name);
    if (QFileInfo(dir).isDir())
      target = dirFor(project, kind);
    // made for the dialog only: project.qtdmm names it once a file is in it,
    // a dialog cancelled leaves the project as it was
    else if (QDir().mkpath(dir))
    {
      target = dir;
      m_project = project;
      m_made = dir;
    }
  }
  m_path = name.isEmpty() ? target : QDir(target).filePath(name);
}

void ProjectFolder::Proposal::keep(const QString &chosen)
{
  if (!m_made.isEmpty() && QFileInfo(chosen).absolutePath() == QFileInfo(m_made).absoluteFilePath())
  {
    enterFolder(m_project, *namesOf(m_kind));
    m_made.clear();
  }
}

ProjectFolder::Proposal::~Proposal()
{
  if (m_made.isEmpty())
    return;
  // a file went in after all (written in the dialog's scope): it stays, named
  if (!QDir(m_made).isEmpty())
    enterFolder(m_project, *namesOf(m_kind));
  else
    QDir().rmdir(m_made);
}

ProjectFolder::ProjectLock::ProjectLock(const QString &project)
{
  const QByteArray key = QCryptographicHash::hash(QFileInfo(project).absoluteFilePath().toUtf8(), QCryptographicHash::Sha1).toHex();
  m_lock = std::make_unique<QLockFile>(QDir::temp().filePath(QStringLiteral("qtdmm-project-%1.lock").arg(QString::fromLatin1(key))));
  m_lock->setStaleLockTime(5000);
  // not got in time: on without it, as before
  m_lock->tryLock(2000);
}

ProjectFolder::ProjectLock::~ProjectLock() = default;
