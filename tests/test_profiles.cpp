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
    check(lab.value("Scpi/enabled").toBool(), "SCPI stays on");
    check(lab.value("Scpi/port").toInt() == 5026 && lab.value("Scpi/hislip-port").toInt() == 4881
            && lab.value("WebView/port").toInt() == 8089 && !lab.value("Scpi/vxi11", true).toBool(),
          QString("ports of its own: SCPI %1, HiSLIP %2, web %3")
            .arg(lab.value("Scpi/port").toInt())
            .arg(lab.value("Scpi/hislip-port").toInt())
            .arg(lab.value("WebView/port").toInt()));
  }

  // a copy, and a copy renamed
  {
    QFile f(Profiles::previewFile(Profiles::settingsFile("lab", cfg)));
    check(f.open(QIODevice::WriteOnly) && f.write("jpeg") == 4, "lab has a picture");
  }
  check(Profiles::duplicate("lab", "lab2", cfg, &error), "duplicated: " + error);
  {
    QSettings lab2(Profiles::settingsFile("lab2", cfg), QSettings::IniFormat);
    check(lab2.value("Update/check").toBool(), "the copy has lab's settings");
    check(lab2.contains(Profiles::kLastUsed) && lab2.value(Profiles::kLastUsed).toString().isEmpty(), "the copy: never used");
    check(lab2.value("Scpi/port").toInt() == 5027 && lab2.value("Scpi/hislip-port").toInt() == 4882
            && lab2.value("WebView/port").toInt() == 8090,
          QString("the copy's ports: %1").arg(lab2.value("Scpi/port").toInt()));
  }
  check(QFile::exists(Profiles::previewFile(Profiles::settingsFile("lab2", cfg))), "the picture copied");
  check(!Profiles::duplicate("lab", "lab2", cfg, &error), "a copy onto an existing one is refused");
  check(Profiles::duplicate({}, "def2", cfg, &error), "the default profile copied: " + error);
  check(QSettings(Profiles::settingsFile("def2", cfg), QSettings::IniFormat).contains("Windows/open-devices"),
        "a copy keeps the bench");

  check(Profiles::rename("lab2", "lab3", cfg, &error), "renamed: " + error);
  check(!QFile::exists(Profiles::settingsFile("lab2", cfg)) && QFile::exists(Profiles::settingsFile("lab3", cfg))
          && QFile::exists(Profiles::previewFile(Profiles::settingsFile("lab3", cfg))),
        "settings and picture under the new name");
  check(!Profiles::rename({}, "x", cfg, &error), "the default profile keeps its name");
  check(!Profiles::rename("lab3", "lab", cfg, &error), "not onto an existing one");
  QFile::remove(Profiles::settingsFile("lab3", cfg));
  QFile::remove(Profiles::previewFile(Profiles::settingsFile("lab3", cfg)));
  QFile::remove(Profiles::settingsFile("def2", cfg));
  QFile::remove(Profiles::previewFile(Profiles::settingsFile("lab", cfg)));

  const QList<Profiles::Profile> all = Profiles::list(cfg);
  check(all.size() == 2 && all.at(0).id.isEmpty() && all.at(1).id == "lab", QString("listed: %1").arg(all.size()));
  check(!all.at(1).running, "lab is not running");
  check(!all.at(1).lastUsed.isValid(), "a new profile: never used");
  check(all.at(0).lastUsed.isValid(), "settings without the key: their file's date");

  {
    QLockFile lock(Profiles::settingsFile("lab", cfg) + ".running");
    check(lock.tryLock(0), "lab locked as a running QtDMM does");
    check(Profiles::isRunning(Profiles::settingsFile("lab", cfg)), "lab runs");
    check(!Profiles::remove("lab", cfg, &error), "a running profile is not deleted: " + error);
    check(!Profiles::rename("lab", "lab9", cfg, &error), "a running profile is not renamed: " + error);
  }
  check(!Profiles::remove({}, cfg, &error), "the default profile is not deleted");

  check(Profiles::arguments("lab").endsWith("lab"), "arguments with --config-id");
  check(!Profiles::arguments({}).contains("--config-id"), "the default: without --config-id");
  check(Profiles::arguments("lab", { "--debug", "--connect", "a", "--also=b", "-connect", "c", "--config-id", "x", "--vxi11-rpc", "own" })
          == QStringList({ "--debug", "--vxi11-rpc", "own", "--config-id", "lab" }),
        "another profile: without this one's devices and id");

  const QString picture = Profiles::previewFile(Profiles::settingsFile("lab", cfg));
  const QFileInfo settingsInfo(Profiles::settingsFile("lab", cfg));
  check(picture == settingsInfo.dir().filePath(settingsInfo.completeBaseName() + ".jpg"), "the picture next to the settings: " + picture);
  {
    QFile f(picture);
    check(f.open(QIODevice::WriteOnly) && f.write("jpeg") == 4, "a picture written");
  }

  // for good, where there is no trash
  check(Profiles::create("gone", cfg, &error), "another one: " + error);
  check(Profiles::remove("gone", cfg, &error, true), "deleted for good: " + error);
  check(!QFile::exists(Profiles::settingsFile("gone", cfg)), "its settings are gone");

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
