// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/profiles.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

#include "core/settings.h"
#include "service/instancechannel.h"
#include "service/webviewserver.h"

namespace
{
QString tr(const char *text)
{
  return QCoreApplication::translate("Profiles", text);
}

/// The keys of a profile's bench, left out of a new one; the rest of "Windows" are preferences.
bool benchKey(const QString &key)
{
  static const QStringList kept = { "Windows/auto-save", "Windows/design", "Windows/workspace-dir",
                                    "Windows/toolbar-hint", "Windows/title-bars-hidden", "Windows/toolbar-hidden",
                                    "Windows/sidebar" };
  if (key.startsWith("Windows/"))
    return !kept.contains(key);
  return key == "MainWindow/show-graph" || key == "Display/show";
}
}   // namespace

namespace Profiles
{
QString settingsFile(const QString &id, const QString &configDir)
{
  return Settings(id, configDir).fileName();
}

QString previewFile(const QString &settingsFile)
{
  const QFileInfo info(settingsFile);
  return info.dir().filePath(info.completeBaseName() + ".jpg");
}

bool isRunning(const QString &file)
{
  QLockFile lock(file + ".running");
  lock.setStaleLockTime(0);
  if (!lock.tryLock(0))
    return true;
  lock.unlock();
  return false;
}

bool validId(const QString &id)
{
  static const QRegularExpression valid("^[A-Za-z0-9_-]+$");
  return valid.match(id).hasMatch() && id != "default";
}

QList<Profile> list(const QString &configDir)
{
  QList<Profile> out;
  for (const QString &instance : Settings(QString(), configDir).getConfigInstances())
  {
    Profile p;
    p.id = instance == "default" ? QString() : instance;
    p.file = settingsFile(p.id, configDir);
    const QFileInfo info(p.file);
    if (!p.id.isEmpty() && !info.exists())
      continue;
    p.running = isRunning(p.file);
    const QSettings settings(p.file, QSettings::IniFormat);
    if (settings.contains(kLastUsed))
      p.lastUsed = QDateTime::fromString(settings.value(kLastUsed).toString(), Qt::ISODate);
    else if (info.exists())
      p.lastUsed = info.lastModified();
    out << p;
  }
  return out;
}

bool create(const QString &id, const QString &configDir, QString *error)
{
  auto fail = [error](const QString &text)
  {
    if (error)
      *error = text;
    return false;
  };
  if (!validId(id))
    return fail(tr("A profile name has letters, digits, - and _ only."));
  const QString file = settingsFile(id, configDir);
  if (QFileInfo::exists(file))
    return fail(tr("The profile \"%1\" exists already.").arg(id));
  const QString source = settingsFile(QString(), configDir);
  if (QFileInfo::exists(source) && !QFile::copy(source, file))
    return fail(tr("Could not write %1.").arg(file));

  {
    QSettings settings(file, QSettings::IniFormat);
    for (const QString &key : settings.allKeys())
      if (benchKey(key))
        settings.remove(key);
    settings.setValue(kLastUsed, QString());   // never used yet
    settings.sync();
    if (settings.status() != QSettings::NoError)
      return fail(tr("Could not write %1.").arg(file));
  }
  assignPorts(file, configDir);
  return true;
}

bool duplicate(const QString &from, const QString &to, const QString &configDir, QString *error)
{
  QString text;
  const QString source = settingsFile(from, configDir);
  const QString file = settingsFile(to, configDir);
  if (!validId(to))
    text = tr("A profile name has letters, digits, - and _ only.");
  else if (QFileInfo::exists(file))
    text = tr("The profile \"%1\" exists already.").arg(to);
  else if (!QFileInfo::exists(source) && !from.isEmpty())
    text = tr("The profile \"%1\" does not exist.").arg(from);
  else if (QFileInfo::exists(source) && !QFile::copy(source, file))
    text = tr("Could not write %1.").arg(file);
  if (text.isEmpty())
  {
    QFile::setPermissions(file, QFile::permissions(file) | QFile::WriteOwner);
    if (QFileInfo::exists(previewFile(source)))
      QFile::copy(previewFile(source), previewFile(file));
    QSettings(file, QSettings::IniFormat).setValue(kLastUsed, QString());   // the copy has not run yet
    assignPorts(file, configDir);
  }
  if (error)
    *error = text;
  return text.isEmpty();
}

bool rename(const QString &from, const QString &to, const QString &configDir, QString *error)
{
  QString text;
  const QString source = settingsFile(from, configDir);
  const QString file = settingsFile(to, configDir);
  if (from.isEmpty())
    text = tr("The default profile cannot be renamed.");
  else if (!validId(to))
    text = tr("A profile name has letters, digits, - and _ only.");
  else if (QFileInfo::exists(file))
    text = tr("The profile \"%1\" exists already.").arg(to);
  else if (isRunning(source))
    text = tr("The profile \"%1\" is in use: close its QtDMM first.").arg(from);
  else if (!QFile::rename(source, file))
    text = tr("Could not rename %1.").arg(source);
  else if (QFileInfo::exists(previewFile(source)))
    QFile::rename(previewFile(source), previewFile(file));
  if (error)
    *error = text;
  return text.isEmpty();
}

void assignPorts(const QString &file, const QString &configDir)
{
  struct Port
  {
    const char *key;
    int         fallback;
  };
  static const Port kPorts[] = { { "Scpi/port", 5025 }, { "Scpi/hislip-port", 4880 }, { "WebView/port", WebViewServer::kDefaultPort } };

  // every port the other profiles have, whichever server it is for
  QSet<int> taken;
  const QString own = QFileInfo(file).absoluteFilePath();
  for (const Profile &p : list(configDir))
  {
    if (QFileInfo(p.file).absoluteFilePath() == own)
      continue;
    const QSettings other(p.file, QSettings::IniFormat);
    for (const Port &port : kPorts)
      taken << other.value(port.key, port.fallback).toInt();
  }
  QSettings settings(file, QSettings::IniFormat);
  for (const Port &port : kPorts)
  {
    int value = settings.value(port.key, port.fallback).toInt();
    while (taken.contains(value) && value < 65535)
      ++value;
    settings.setValue(port.key, value);
    taken << value;
  }
  settings.setValue("Scpi/vxi11", false);
}

bool remove(const QString &id, const QString &configDir, QString *error, bool permanently)
{
  const QString file = settingsFile(id, configDir);
  auto gone = [permanently](const QString &path)
  {
    return permanently ? QFile::remove(path) : QFile::moveToTrash(path);
  };
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
  // the freedesktop trash: Qt does not make its folders where ~/.local/share is missing
  if (!permanently)
  {
    const QDir trash(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash");
    trash.mkpath("files");
    trash.mkpath("info");
  }
#endif
  QString text;
  if (id.isEmpty())
    text = tr("The default profile cannot be deleted.");
  else if (isRunning(file))
    text = tr("The profile \"%1\" is in use: close its QtDMM first.").arg(id);
  else if (!gone(file))
    text = permanently ? tr("Could not delete %1.").arg(file) : tr("Could not move %1 to the trash.").arg(file);
  else if (QFile::exists(previewFile(file)))
    gone(previewFile(file));   // without its settings a picture alone is no profile
  if (error)
    *error = text;
  return text.isEmpty();
}

QStringList arguments(const QString &id)
{
  return arguments(id, QCoreApplication::arguments().mid(1));
}

QStringList arguments(const QString &id, const QStringList &given)
{
  // not passed on: the profile, and the devices to connect, which are
  // this profile's (the other one would open them a second time)
  static const QStringList dropped { "config-id", "connect", "also" };
  const auto droppedOption = [](const QString &a, bool *withValue)
  {
    QString name = a;
    while (name.startsWith('-'))
      name.remove(0, 1);
    if (name.size() == a.size())
      return false;   // no option
    *withValue = !name.contains('=');
    return dropped.contains(name.section('=', 0, 0));
  };
  QStringList args;
  for (qsizetype i = 0; i < given.size(); ++i)
  {
    bool valueFollows = false;
    if (droppedOption(given.at(i), &valueFollows))
      i += valueFollows ? 1 : 0;
    else
      args << given.at(i);
  }
  if (!id.isEmpty())
    args << "--config-id" << id;
  return args;
}

bool open(const QString &id, const QString &configDir, QString *error)
{
  const QString file = settingsFile(id, configDir);
  QString text;
  if (isRunning(file))
  {
    if (!InstanceChannel::requestRaise(file, qEnvironmentVariable("XDG_ACTIVATION_TOKEN")))
      text = tr("The QtDMM of this profile does not answer.");
  }
  else if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), arguments(id)))
    text = tr("QtDMM could not be started.");
  if (error)
    *error = text;
  return text.isEmpty();
}
}   // namespace Profiles
