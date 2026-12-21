//======================================================================
// File:		main.cpp
// Author: Matthias Toussaint
// Created: Tue Apr 10 17:36:39 CEST 2001
//----------------------------------------------------------------------
// This file is part of QtDMM.
//
// QtDMM is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// QtDMM is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with QtDMM. If not, see <http://www.gnu.org/licenses/>.
//----------------------------------------------------------------------
// Copyright (c) 2001 Matthias Toussaint
// SPDX-License-Identifier: GPL-3.0-or-later
//======================================================================
#include <QLockFile>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QThread>
#include <QtGui>
#include <cstdlib>
#include <iostream>

#include "automation/ui/automation.h"
#include "ui/decimalpoint.h"
#include "ui/mainwindow.h"
#include "ui/mnemoniccheck.h"
#include "ui/dialogs/formulanodedlg.h"
#include "ui/dialogs/generatornodedlg.h"
#include "ui/dialogs/simgennodedlg.h"
#include "ui/dialogs/simpsunodedlg.h"
#include "ui/dialogs/integralnodedlg.h"
#include "ui/dialogs/adddevicedlg.h"
#include "ui/dialogs/profilesdlg.h"
#include "core/applog.h"
#include "core/settings.h"
#include "ui/views/qcpgraphcommon.h"
#include "device/scpi/scpidescription.h"
#include "service/instancechannel.h"
#include "service/metercontroller.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdio.h>

static void attachParentConsole()
{
  if (::AttachConsole(ATTACH_PARENT_PROCESS))
  {
    FILE *f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
  }
}
#endif

void qtdmmMessageOutput(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
  const char *prefix = "";
  switch (type)
  {
    case QtDebugMsg: prefix = context.category ? context.category : "Debug"; break;
    case QtInfoMsg: prefix = "Info"; break;
    case QtWarningMsg: prefix = "Warning"; break;
    case QtCriticalMsg: prefix = "Critical"; break;
    case QtFatalMsg: prefix = "Fatal"; break;
  }
  fprintf(stderr, "%s: %s\n", prefix, msg.toLocal8Bit().constData());
  fflush(stderr);
  const AppLog::Level level = type == QtDebugMsg ? AppLog::Debug : type == QtInfoMsg ? AppLog::Info
                              : type == QtWarningMsg ? AppLog::Warning : AppLog::Error;
  const QLatin1String category(context.category ? context.category : "default");
  AppLog::instance()->add(level, category == QLatin1String("default") ? QStringLiteral("app") : QString(category), msg);
  if (type == QtFatalMsg)
    abort();
}

void initTranslation(QApplication *app, QTranslator *QtTranslation, QTranslator *AppTranslation)
{
  const QLocale locale = QLocale::system();
  const bool english = locale.language() == QLocale::English || locale.language() == QLocale::C;
  const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
  if (QtTranslation->load(locale, "qt", "_", qtDir) || QtTranslation->load(locale, "qtbase", "_", qtDir))
    app->installTranslator(QtTranslation);
  else if (!english)
    qWarning() << "Could not load Qt translation for" << locale.name();
  const QStringList dirs = {":/Translations", QCoreApplication::applicationDirPath() + "/../share/qtdmm/translations"};
  bool loaded = false;
  for (const QString &dir : dirs)
  {
    if (AppTranslation->load(locale, "qtdmm", "_", dir))
    {
      loaded = true;
      break;
    }
  }
  if (loaded)
    app->installTranslator(AppTranslation);
  else if (!english)
    qWarning() << "Could not load App translation for" << locale.name();
}

#ifdef Q_OS_UNIX
#include <QSocketNotifier>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

namespace
{
int quitPipe[2] = { -1, -1 };

void quitSignal(int)
{
  // only what a signal handler may do: the event loop does the rest
  const char byte = 1;
  [[maybe_unused]] const ssize_t n = ::write(quitPipe[1], &byte, 1);
}

/// SIGTERM, SIGINT and SIGHUP (kill, Ctrl+C in a terminal, logging out)
/// quit as Ctrl+Q does - the windows close, closeEvent() keeps the bench and
/// the layout - but ask nothing (MainWindow::quitBySignal(): recordings not
/// saved go to the log); the ports are closed and a USB-TMC instrument taken
/// through libusb goes back to its kernel driver (~Transport).
void quitOnSignals(QApplication &app)
{
  if (::socketpair(AF_UNIX, SOCK_STREAM, 0, quitPipe) != 0)
    return;
  auto *notifier = new QSocketNotifier(quitPipe[0], QSocketNotifier::Read, &app);
  QObject::connect(notifier, &QSocketNotifier::activated, &app, [notifier]
  {
    notifier->setEnabled(false);
    char byte;
    [[maybe_unused]] const ssize_t n = ::read(quitPipe[0], &byte, 1);
    for (QWidget *w : QApplication::topLevelWidgets())
      if (auto *main = qobject_cast<MainWindow *>(w))
      {
        main->quitBySignal();
        return;
      }
    // no main window yet: the question of a second start and what it opens
    // wait before app.exec(), where quit() does nothing; nothing is open or
    // held to save, so end at once
    std::_Exit(1);
  });
  struct sigaction action = {};
  action.sa_handler = quitSignal;
  sigemptyset(&action.sa_mask);
  action.sa_flags = SA_RESTART;
  for (const int sig : { SIGTERM, SIGINT, SIGHUP })
    ::sigaction(sig, &action, nullptr);
}
}   // namespace
#endif

namespace
{
/// Brings the main window of this instance to the front, asked by a second
/// start (InstanceChannel). On Wayland only with the xdg-activation @p token
/// of the asking process: Qt's activation takes it from XDG_ACTIVATION_TOKEN;
/// without one the compositor may only mark the window as wanting attention.
void raiseWindow(QWidget *window, const QString &token)
{
  if (!token.isEmpty())
    qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
  if (window->isMinimized())
    window->showNormal();
  window->show();
  window->raise();
  window->activateWindow();
  QApplication::alert(window);
}

/// The files given on the command line (a file manager's double click), absolute.
QStringList commandLineFiles(const QCommandLineParser &parser)
{
  QStringList files;
  for (const QString &arg : parser.positionalArguments())
    files << QFileInfo(arg).absoluteFilePath();
  return files;
}

/// The settings of this start are in use by another QtDMM: bring that one
/// to the front, or open another profile, or nothing. Returns the exit code.
int askSecondStart(const QCommandLineParser &parser, const QString &configFile, const QString &token)
{
  const QString id = parser.value("config-id");
  const QString defaultName = QObject::tr("Default");
  QMessageBox box(QMessageBox::Question, APP_NAME,
                  QObject::tr("QtDMM is running already with the profile \"%1\".").arg(id.isEmpty() ? defaultName : id));
  QPushButton *use = box.addButton(QObject::tr("&Use the running one"), QMessageBox::AcceptRole);
  QPushButton *other = box.addButton(QObject::tr("&Other profile..."), QMessageBox::ActionRole);
  box.addButton(QMessageBox::Cancel);
  box.setDefaultButton(use);
  box.exec();

  if (box.clickedButton() == use)
  {
    if (InstanceChannel::requestRaise(configFile, token))
      return 0;
    QMessageBox::warning(nullptr, APP_NAME, QObject::tr("The running QtDMM does not answer."));
    return 1;
  }
  if (box.clickedButton() != other)
    return 1;

  ProfilesDlg profiles(parser.value("config-dir"), id, false);
  return profiles.exec() == QDialog::Accepted ? 0 : 1;
}
}   // namespace

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
  attachParentConsole();
#endif
  qInstallMessageHandler(qtdmmMessageOutput);
  // a launcher's activation token, for the running instance when this start only brings it to the front
  const QString activationToken = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
  QApplication app(argc, argv);
  DecimalPoint::install(&app);   // numbers with the point, the locale only for dates and text
#ifdef Q_OS_UNIX
  quitOnSignals(app);
#endif
  QTranslator QtTranslation;
  QTranslator AppTranslation;
  QCommandLineParser parser;

  app.setApplicationName(APP_NAME);
  app.setApplicationVersion(APP_VERSION);
  AppLog::info("app", QString("QtDMM %1, Qt %2, %3").arg(APP_VERSION, qVersion(), QSysInfo::prettyProductName()));
  app.setOrganizationName(APP_ORGANIZATION);
  app.setDesktopFileName("io.github.qtdmm.qtdmm");

  initTranslation(&app, &QtTranslation, &AppTranslation);
  // the parts of the automation editor (script editor, blocks)
  Automation::initResources();
  Automation::installTranslator(&app);
  parser.addOption({"debug", QObject::tr("protocol debugging information")});
  parser.addOption({"debug-device", QObject::tr("only the frames of <id> of My devices (repeatable)"), "id"});
  parser.addOption({"config-dir", QObject::tr("sets directory where config files are located"), "config-dir"});
  parser.addOption({"config-id", QObject::tr("sets <config-id>"), "config-id"});
  parser.addOption({"connect", QObject::tr("connects <id> of My devices at the start (repeatable)"), "id"});
  parser.addPositionalArgument("file", QObject::tr("opens a project, bench or recording"), "[file...]");
  parser.addOption({"load", QObject::tr("shows the recording <file> in the graph at the start"), "file"});
  parser.addOption({"also", QObject::tr("the same as --connect (its name before 26.4)"), "id"});
  parser.addOption({"vxi11-rpc", QObject::tr("VXI-11 portmapper for this run: auto, system (rpcbind) or own (port 111)"), "mode"});
  parser.addOption({"vxi11-portmapper-port", QObject::tr("for tests and development: VXI-11 with an own portmapper on this port instead of 111 (0: any free one) for this run; VISA and lxi-tools ask port 111"), "port"});
  QCommandLineOption checkMnemonics("check-mnemonics");
  checkMnemonics.setFlags(QCommandLineOption::HiddenFromHelp);
  parser.addOption(checkMnemonics);
  parser.addHelpOption();
  parser.addVersionOption();
  parser.process(app);

  if (parser.isSet("vxi11-rpc"))
  {
    bool ok = false;
    const Vxi11Server::RpcbindMode mode = Vxi11Server::modeFromName(parser.value("vxi11-rpc"), &ok);
    if (!ok)
    {
      std::cerr << qPrintable(QObject::tr("--vxi11-rpc: auto, system or own, not \"%1\"").arg(parser.value("vxi11-rpc"))) << std::endl;
      return 2;
    }
    ServiceHost::setVxi11RpcOverride(mode);
  }
  if (parser.isSet("vxi11-portmapper-port"))
  {
    bool ok = false;
    const uint port = parser.value("vxi11-portmapper-port").toUInt(&ok);
    bool system = false;
    if (parser.isSet("vxi11-rpc"))
      system = Vxi11Server::modeFromName(parser.value("vxi11-rpc")) == Vxi11Server::RpcbindMode::System;
    if (!ok || port > 65535 || system)
    {
      std::cerr << qPrintable(system ? QObject::tr("--vxi11-portmapper-port needs the own portmapper, not --vxi11-rpc system")
                                     : QObject::tr("--vxi11-portmapper-port: a port from 0 to 65535, not \"%1\"").arg(parser.value("vxi11-portmapper-port"))) << std::endl;
      return 2;
    }
    ServiceHost::setVxi11PortmapperPort(quint16(port));
  }

  if (parser.isSet(checkMnemonics))
  {
    Settings cfg(parser.value("config-id"), parser.value("config-dir"));
    if (!cfg.fileExists())
    {
      cfg.setInt("QtDMM/version", 0);
      cfg.setInt("QtDMM/revision", 84);
      cfg.save();
    }
  }

  const QString configFile = Settings(parser.value("config-id"), parser.value("config-dir")).fileName();
  QDir().mkpath(QFileInfo(configFile).absolutePath());
  QLockFile lock(configFile + ".running");
  lock.setStaleLockTime(0);
  if (!lock.tryLock(500))
  {
    qint64 pid = 0;
    QString host, name;
    lock.getLockInfo(&pid, &host, &name);
    const QString text = QObject::tr("QtDMM is running already with these settings (process %1).").arg(pid);
    std::cerr << qPrintable(text) << std::endl;   // the process number here, not in the question
    // files to open (a double click in the file manager) go to the running one without a question
    if (const QStringList files = commandLineFiles(parser); !files.isEmpty())
    {
      // the running one may still be starting (it listens after its window
      // is built): asked again for a few seconds (R28-05). Once delivered,
      // never again, only its answer awaited: a busy one would open the files
      // twice (R28-06)
      QElapsedTimer waited;
      waited.start();
      bool delivered = false;
      while (!InstanceChannel::requestRaise(configFile, activationToken, 1000, files, &delivered))
      {
        if (delivered || waited.elapsed() >= 5000)
          break;
        QThread::msleep(250);
      }
      if (delivered)
        return 0;   // late but there: it opens them
      const QString failed = QObject::tr("The running QtDMM does not answer, the files are not opened:\n%1")
                               .arg(QDir::toNativeSeparators(files.join('\n')));
      std::cerr << qPrintable(failed) << std::endl;
      const QString platform = QGuiApplication::platformName();
      if (platform != "offscreen" && platform != "minimal")
        QMessageBox::warning(nullptr, APP_NAME, failed);
      return 1;
    }
    const QString platform = QGuiApplication::platformName();
    if (parser.isSet(checkMnemonics) || platform == "offscreen" || platform == "minimal")
      return 1;
    return askSecondStart(parser, configFile, activationToken);
  }

  Settings graphSettings(parser.value("config-id"), parser.value("config-dir"));
  QcpGraphCommon::setOpenGlEnabledDefault(graphSettings.getBool("Graph/openGl", false));

  // the user's own SCPI instruments: in the device table before anything reads it
  for (const QString &problem : ScpiDescription::loadDir(ScpiDescription::folder(graphSettings.configDir())))
    AppLog::warning("scpi-devices", problem);

  MainWindow mainWin(parser);
  mainWin.show();
  mainWin.move(100, 100);

  // a second start with these settings brings this window to the front
  InstanceChannel channel;
  if (!channel.listen(configFile, [&mainWin](const QString &token, const QStringList &files)
                      {
                        raiseWindow(&mainWin, token);
                        for (const QString &file : files)
                          mainWin.openFileLater(file);
                      }))
    AppLog::info("app", "no instance channel: a second start cannot bring this window to the front");

  if (const QStringList files = commandLineFiles(parser); !files.isEmpty())
    QTimer::singleShot(0, &mainWin, [&mainWin, files]
    {
      for (const QString &file : files)
        mainWin.openFileLater(file);
    });

  if (parser.isSet("load"))
  {
    const QString path = parser.value("load");
    QTimer::singleShot(0, &mainWin, [&mainWin, path]
    {
      QElapsedTimer timer;
      timer.start();
      mainWin.importRecording(path, [path, timer](bool shown)
      {
        if (!shown)
          return;
        // on the console too: --load is also there to time the loading
        const QString done = QStringLiteral("%1 loaded in %2 ms").arg(path).arg(timer.elapsed());
        AppLog::info("app", done);
        std::cout << qPrintable(done) << std::endl;
      });
    });
  }

  if (parser.isSet(checkMnemonics))
  {
    auto *addDevice = new AddDeviceDlg(nullptr, &mainWin);
    addDevice->setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
    addDevice->chooseConnection(AddDeviceDlg::Cable);
    auto *formula = new FormulaNodeDlg(&mainWin);
    formula->load(QStringLiteral("Power"), FormulaNode());
    auto *generator = new GeneratorNodeDlg(&mainWin);
    generator->load(QStringLiteral("Test"), GeneratorNode());
    auto *supply = new SimPsuNodeDlg(&mainWin);
    supply->load(QStringLiteral("Bench"), SimPsuNode());
    auto *signal = new SimGenNodeDlg(&mainWin);
    signal->load(QStringLiteral("Signal"), SimGenNode());
    new ProfilesDlg(parser.value("config-dir"), parser.value("config-id"), true, &mainWin);
    auto *integral = new IntegralNodeDlg(&mainWin);
    integral->setState([] { return std::optional<Reading>(); }, [] {});
    integral->load(QStringLiteral("Energy"), IntegralNode());
    QTimer::singleShot(0, &mainWin, [&mainWin]
    {
      const QStringList conflicts = MnemonicCheck::run(&mainWin);
      for (const QString &c : conflicts)
        std::cout << qPrintable(c) << std::endl;
      std::cout << conflicts.size() << " conflict(s), language " << qPrintable(QLocale::system().name()) << std::endl;
      QCoreApplication::exit(conflicts.isEmpty() ? 0 : 1);
    });
  }

  const int result = app.exec();
  qInstallMessageHandler(nullptr);
  return result;
}
