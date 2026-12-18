// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/blockregistry.h"
#include "automation/ui/automation.h"
#include "automation/ui/automationwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include <QMessageBox>
#include <QTimer>

int main(int argc, char **argv)
{
  QApplication app(argc, argv);
  Automation::initResources();
  QApplication::setApplicationName("qtdmm-automation-editor");
  QApplication::setApplicationDisplayName("QtDMM Automation Editor");
  QApplication::setApplicationVersion(APP_VERSION);   // QtDMM's (CMakeLists.txt)
  QApplication::setOrganizationName("QtDMM");
  QApplication::setDesktopFileName("io.github.qtdmm.qtdmm.automation");
  QApplication::setWindowIcon(QIcon(":/automation/qtdmm.svg"));

  // the user's language: the editor's texts and the blocks', Qt's own
  Automation::installTranslator(&app);
  auto *qt = new QTranslator(&app);
  if (qt->load(QLocale(), "qtbase", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
    QApplication::installTranslator(qt);

  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();   // also the start test of the macOS bundle
  parser.addPositionalArgument("files", QApplication::translate("main", "scripts to open (.blocks.json or .py), one tab each"));
  QCommandLineOption shot("screenshot", QApplication::translate("main", "save a picture of the window to <png> and quit"), "png");
  parser.addOption(shot);
  parser.process(app);

  BlockRegistry registry;
  for (const QString &error : Automation::loadBlockSets(registry))
    QMessageBox::warning(nullptr, "qtdmm-automation-editor", error);

  AutomationWindow window(&registry);
  for (const QString &file : parser.positionalArguments())
    window.openFile(file);
  window.show();
  if (parser.isSet(shot))
  {
    const QString png = parser.value(shot);
    QTimer::singleShot(800, &window, [&window, png]
    {
      window.grab().save(png);
      QApplication::exit(0);
    });
  }
  return app.exec();
}
