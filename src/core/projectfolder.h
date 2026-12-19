// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <memory>

class QLockFile;

/// The open project basket's folder for the save dialogs: while one is open
/// they all start there (BasketWidget sets it), so a file of the project is
/// not put somewhere else by habit.
///
/// Files go into a folder of their kind in it (benches, recordings, images,
/// analysis, documents, scripts) while that is on (setByType(), default): made with
/// the first file of the kind, named in English on disk; project.qtdmm keeps
/// the name in each language for the project view ("folders").
namespace ProjectFolder
{
enum Kind
{
  Root,         ///< the project folder itself
  Benches,      ///< .qtdmm-workspace
  Recordings,   ///< recordings, readings, any CSV
  Images,       ///< pictures of the graph, the Poincaré plot
  Analysis,     ///< LabPlot projects and their CSV
  Documents,    ///< PDF, log, anything else
  Photos,       ///< photos of the setup (PhotoStore), not by suffix
  Scripts       ///< Python scripts QtDMM runs (.py)
};

/// The project's own file in its folder: name, description, folders, the
/// bench used last (JSON) [E 25.11.]. Projects before 27.1 have
/// kOldProjectFile; it is read, and renamed on the first write.
inline constexpr char kProjectFile[] = "project.qtdmm";
inline constexpr char kOldProjectFile[] = "project.json";
/// The suffix of a project packed into one file (a ZIP inside).
inline constexpr char kPackedSuffix[] = "qtdmm-project";
/// The project file in @p project: project.qtdmm, else an old project.json
/// that is there; project.qtdmm when there is neither.
QString projectFile(const QString &project);
/// projectFile() to write: an old project.json renamed to project.qtdmm first.
QString projectFileToWrite(const QString &project);
/// Held while project.qtdmm is read, changed and written: two QtDMM in the
/// same project do not lose each other's change (R27-08). The lock file is
/// in the temp folder, not in the project. Waits up to 2 s, then goes on.
class ProjectLock
{
public:
  explicit ProjectLock(const QString &project);
  ~ProjectLock();
  ProjectLock(const ProjectLock &) = delete;
  ProjectLock &operator=(const ProjectLock &) = delete;
private:
  std::unique_ptr<QLockFile> m_lock;
};

/// Whether @p name (a file name, no folder) is a project file, new or old.
bool    isProjectFile(const QString &name);

/// The folder new projects go into (Settings → General; BasketWidget).
void    setNewProjectsDir(const QString &dir);
QString newProjectsDir();
/// [E 25.11.] The default project: open while no project of one's own is,
/// the folder "default" in newProjectsDir(), shown as "Default".
QString defaultProject();
bool    isDefault(const QString &project);

/// The basket's folder, empty for none (BasketWidget::setFolder()).
void    set(const QString &folder);
/// The folder set, empty while no basket is open.
QString current();
/// Files into folders of their kind (Basket/by-type, default on).
void    setByType(bool on);
bool    byType();
/// The kind a file added to a project is filed under, by its suffix.
Kind    kindOf(const QString &file);
/// The folder's name on disk ("recordings"), empty for Root.
QString folderName(Kind kind);
/// The folder for @p kind in the project @p project: made when missing and
/// entered in project.qtdmm with its names. The project itself while
/// byType() is off, for Root and when it cannot be made.
QString dirFor(const QString &project, Kind kind);
/// Where a save dialog starts: with a basket open the file name of
/// @p proposal in its folder (the folder itself for an empty @p proposal),
/// else @p proposal as it is.
QString proposal(const QString &proposal);

/// A save dialog's proposal in the folder of its kind: the folder is made for
/// the dialog and removed again when it stays empty (cancelled, or the file
/// went elsewhere). project.qtdmm names a folder made so only once a file is
/// in it (keep(), or when it goes). Keep it until the file is written.
class Proposal
{
public:
  Proposal(const QString &proposal, Kind kind);
  ~Proposal();
  Proposal(const Proposal &) = delete;
  Proposal &operator=(const Proposal &) = delete;
  /// The path to propose.
  QString path() const { return m_path; }
  /// The file chosen in the dialog, written later: its folder stays and is
  /// named in project.qtdmm.
  void    keep(const QString &chosen);

private:
  QString m_path;
  Kind    m_kind;
  QString m_project;  ///< the project of m_made
  QString m_made;     ///< the folder made for the dialog, empty: none
};
}
