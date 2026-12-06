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
#include <QSettings>

#include "core/settings.h"
#include "service/instancechannel.h"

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
    p.changed = info.lastModified();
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

  QSettings settings(file, QSettings::IniFormat);
  for (const QString &key : settings.allKeys())
    if (benchKey(key))
      settings.remove(key);
  settings.setValue("Scpi/enabled", false);
  settings.sync();
  if (settings.status() != QSettings::NoError)
    return fail(tr("Could not write %1.").arg(file));
  return true;
}

bool remove(const QString &id, const QString &configDir, QString *error)
{
  const QString file = settingsFile(id, configDir);
  QString text;
  if (id.isEmpty())
    text = tr("The default profile cannot be deleted.");
  else if (isRunning(file))
    text = tr("The profile \"%1\" is in use: close its QtDMM first.").arg(id);
  else if (!QFile::moveToTrash(file))
    text = tr("Could not move %1 to the trash.").arg(file);
  else if (QFile::exists(previewFile(file)))
    QFile::moveToTrash(previewFile(file));   // without its settings a picture alone is no profile
  if (error)
    *error = text;
  return text.isEmpty();
}

QStringList arguments(const QString &id)
{
  QStringList args;
  const QStringList given = QCoreApplication::arguments().mid(1);
  for (qsizetype i = 0; i < given.size(); ++i)
  {
    const QString &a = given.at(i);
    if (a == "--config-id" || a == "-config-id")
      ++i;
    else if (!a.startsWith("--config-id=") && !a.startsWith("-config-id="))
      args << a;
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
