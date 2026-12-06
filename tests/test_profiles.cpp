// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// Profiles: listed from the config folder with the default one first, a new
// one from the default settings without the bench, running ones kept.
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QLockFile>
#include <QSettings>
#include <QTemporaryDir>

#include "service/profiles.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  // the trash of this test only, on the same disk as the files it takes
  QTemporaryDir dir;
  qputenv("XDG_DATA_HOME", (dir.path() + "/data").toUtf8());
  QCoreApplication app(argc, argv);
  const QString cfg = dir.path() + "/config";
  QDir().mkpath(cfg);

  // the default profile: preferences and a bench
  {
    QSettings def(Profiles::settingsFile({}, cfg), QSettings::IniFormat);
    def.setValue("Update/check", true);
    def.setValue("QtDMM/revision", 84);
    def.setValue("Windows/open-devices", "ut61e");
    def.setValue("Windows/geometry-graph", "1 2 3 4");
    def.setValue("Windows/auto-save", false);
    def.setValue("MainWindow/show-graph", true);
    def.setValue("Scpi/enabled", true);
    def.setValue("Scpi/port", 5025);
  }

  check(Profiles::validId("lab-2_b") && !Profiles::validId("a b") && !Profiles::validId("") && !Profiles::validId("default"),
        "valid names");

  QString error;
  check(Profiles::create("lab", cfg, &error), "created: " + error);
  check(!Profiles::create("lab", cfg, &error) && !error.isEmpty(), "exists already: " + error);
  check(!Profiles::create("x/y", cfg, &error), "an invalid name is refused");
  {
    QSettings lab(Profiles::settingsFile("lab", cfg), QSettings::IniFormat);
    check(lab.value("Update/check").toBool() && lab.value("QtDMM/revision").toInt() == 84, "preferences taken over");
    check(!lab.contains("Windows/open-devices") && !lab.contains("Windows/geometry-graph")
            && !lab.contains("MainWindow/show-graph"),
          "the bench left out");
    check(lab.contains("Windows/auto-save"), "window preferences kept");
    check(!lab.value("Scpi/enabled").toBool(), "SCPI off: the port is the default profile's");
  }

  const QList<Profiles::Profile> all = Profiles::list(cfg);
  check(all.size() == 2 && all.at(0).id.isEmpty() && all.at(1).id == "lab", QString("listed: %1").arg(all.size()));
  check(!all.at(1).running, "lab is not running");

  {
    QLockFile lock(Profiles::settingsFile("lab", cfg) + ".running");
    check(lock.tryLock(0), "lab locked as a running QtDMM does");
    check(Profiles::isRunning(Profiles::settingsFile("lab", cfg)), "lab runs");
    check(!Profiles::remove("lab", cfg, &error), "a running profile is not deleted: " + error);
  }
  check(!Profiles::remove({}, cfg, &error), "the default profile is not deleted");

  check(Profiles::arguments("lab").endsWith("lab"), "arguments with --config-id");
  check(!Profiles::arguments({}).contains("--config-id"), "the default: without --config-id");

  const QString picture = Profiles::previewFile(Profiles::settingsFile("lab", cfg));
  const QFileInfo settingsInfo(Profiles::settingsFile("lab", cfg));
  check(picture == settingsInfo.dir().filePath(settingsInfo.completeBaseName() + ".jpg"), "the picture next to the settings: " + picture);
  {
    QFile f(picture);
    check(f.open(QIODevice::WriteOnly) && f.write("jpeg") == 4, "a picture written");
  }

  // into the trash: only where there is one (not in every CI container)
  if (Profiles::remove("lab", cfg, &error))
  {
    check(!QFile::exists(Profiles::settingsFile("lab", cfg)) && Profiles::list(cfg).size() == 1, "lab deleted");
    check(!QFile::exists(picture), "its picture along");
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // freedesktop trash: XDG_DATA_HOME (macOS and Windows have their own)
    check(QDir(dir.path() + "/data/Trash/files").count() > 2, "into this test's trash");
#endif
  }
  return failed == 0 ? 0 : 1;
}
