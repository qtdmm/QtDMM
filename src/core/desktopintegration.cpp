// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/desktopintegration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace
{
const QString kAppId = QStringLiteral("io.github.qtdmm.qtdmm");

QString dataHome()
{
  return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
}

QString desktopPath() { return dataHome() + "/applications/" + kAppId + ".desktop"; }
QString mimePath() { return dataHome() + "/mime/packages/" + kAppId + ".xml"; }
QString iconPath() { return dataHome() + "/icons/hicolor/scalable/apps/" + kAppId + ".svg"; }
QString documentIconPath() { return dataHome() + "/icons/hicolor/scalable/mimetypes/" + kAppId + ".document.svg"; }

/// @p program as the Exec key wants it: quoted, with ", `, $ and \ escaped
/// by a \, % doubled (a field code otherwise)
QString execQuoted(const QString &program)
{
  QString quoted;
  for (const QChar c : program)
  {
    if (c == '"' || c == '`' || c == '$' || c == '\\')
      quoted += '\\';
    quoted += c == '%' ? QStringLiteral("%%") : QString(c);
  }
  // the value of the key is unescaped before the quoting is: each \ once more
  quoted.replace("\\", "\\\\");
  return '"' + quoted + '"';
}

QByteArray resource(const QString &name)
{
  QFile file(":/desktop/" + name);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool write(const QString &path, const QByteArray &data, QString *error)
{
  QDir().mkpath(QFileInfo(path).absolutePath());
  QSaveFile file(path);
  if (data.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
  {
    if (error)
      *error = QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(path),
                                             data.isEmpty() ? QStringLiteral("no data") : file.errorString());
    return false;
  }
  return true;
}

/// the caches the desktop reads, where their tools are there
void updateCaches()
{
  const QString mimeTool = QStandardPaths::findExecutable("update-mime-database");
  if (!mimeTool.isEmpty())
    QProcess::execute(mimeTool, { dataHome() + "/mime" });
  const QString desktopTool = QStandardPaths::findExecutable("update-desktop-database");
  if (!desktopTool.isEmpty())
    QProcess::execute(desktopTool, { dataHome() + "/applications" });
}
}   // namespace

bool DesktopIntegration::available()
{
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS) && !defined(Q_OS_ANDROID)
  return !qEnvironmentVariableIsSet("FLATPAK_ID");
#else
  return false;
#endif
}

QString DesktopIntegration::program()
{
  const QString appImage = qEnvironmentVariable("APPIMAGE");
  return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}

QString DesktopIntegration::desktopFile(const QString &program)
{
  QString text = QString::fromUtf8(resource(kAppId + ".desktop"));
  QStringList lines = text.split('\n');
  for (QString &line : lines)
    if (line.startsWith("Exec="))
      line = "Exec=" + execQuoted(program) + " %F";
  return lines.join('\n');
}

bool DesktopIntegration::isSetUp()
{
  QFile file(desktopPath());
  return file.open(QIODevice::ReadOnly) && QString::fromUtf8(file.readAll()) == desktopFile(program())
         && QFile::exists(mimePath());
}

bool DesktopIntegration::isPresent()
{
  return QFile::exists(desktopPath()) || QFile::exists(mimePath());
}

bool DesktopIntegration::setUp(QString *error)
{
  if (!write(mimePath(), resource(kAppId + ".xml"), error) || !write(iconPath(), resource(kAppId + ".svg"), error)
      || !write(documentIconPath(), resource(kAppId + ".document.svg"), error)
      || !write(desktopPath(), desktopFile(program()).toUtf8(), error))
    return false;
  updateCaches();
  return true;
}

void DesktopIntegration::remove()
{
  for (const QString &path : { desktopPath(), mimePath(), iconPath(), documentIconPath() })
    QFile::remove(path);
  updateCaches();
}
