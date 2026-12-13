// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// DesktopIntegration: the desktop file, file types and icons under
// $XDG_DATA_HOME (here a scratch folder), the Exec key quoted, and removed again.
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include "core/desktopintegration.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  QTemporaryDir dir;
  qputenv("XDG_DATA_HOME", dir.path().toUtf8());
  qputenv("APPIMAGE", (dir.path() + "/My Apps/QtDMM-27.1$x%.AppImage").toUtf8());
  qunsetenv("FLATPAK_ID");
  QCoreApplication app(argc, argv);

  const QString desktop = dir.path() + "/applications/io.github.qtdmm.qtdmm.desktop";
  const QString mime = dir.path() + "/mime/packages/io.github.qtdmm.qtdmm.xml";
  const QString icon = dir.path() + "/icons/hicolor/scalable/apps/io.github.qtdmm.qtdmm.svg";
  const QString docIcon = dir.path() + "/icons/hicolor/scalable/mimetypes/io.github.qtdmm.qtdmm.document.svg";

  check(DesktopIntegration::available(), "Linux: available");
  check(DesktopIntegration::program() == qEnvironmentVariable("APPIMAGE"), "the AppImage is the program");
  check(!DesktopIntegration::isSetUp(), "not set up at first");
  check(!DesktopIntegration::isPresent(), "nothing there at first");

  const QString text = DesktopIntegration::desktopFile("/a b/c\"d\\e");
  check(text.contains("\nExec=\"/a b/c\\\\\"d\\\\\\\\e\" %F\n"), "Exec quoted and escaped: " + text);
  check(text.contains("\nMimeType=application/x-qtdmm-recording;"), "with the file types");

  QString error;
  check(DesktopIntegration::setUp(&error), "set up: " + error);
  check(QFile::exists(desktop) && QFile::exists(mime) && QFile::exists(icon) && QFile::exists(docIcon), "the four files are there");
  check(DesktopIntegration::isSetUp(), "set up now");
  QFile file(desktop);
  check(file.open(QIODevice::ReadOnly) && file.readAll().contains("/My Apps/QtDMM-27.1\\\\$x%%.AppImage\" %F"),
        "the desktop file starts the AppImage");
  file.close();

  qputenv("APPIMAGE", "/elsewhere/QtDMM.AppImage");
  check(!DesktopIntegration::isSetUp(), "another AppImage: not set up for it");
  check(DesktopIntegration::isPresent(), "another AppImage: present, Remove takes it back");

  DesktopIntegration::remove();
  check(!QFile::exists(desktop) && !QFile::exists(mime) && !QFile::exists(icon) && !QFile::exists(docIcon), "removed");
  return failed == 0 ? 0 : 1;
}
