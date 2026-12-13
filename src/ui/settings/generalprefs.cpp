// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/generalprefs.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QToolButton>

#include "core/desktopintegration.h"
#include "core/settings.h"
#include "core/updatecheck.h"

GeneralPrefs::GeneralPrefs(QWidget *parent) : SettingsPage(parent)
{
  m_label = tr("General");
  m_description = tr("Program exit and the programs QtDMM runs.");
  m_iconName = "configure";

  QFormLayout *form = createForm();
  auto check = [this](const QString &text, const char *name, const QString &tip)
  {
    auto *box = new QCheckBox(text, this);
    box->setObjectName(name);
    box->setToolTip(tip);
    return box;
  };

  addSection(form, tr("At program exit"));
  ui_alertUnsavedData = check(tr("&Alert unsaved data"), "ui_alertUnsavedData",
                              tr("Asks before unsaved recordings are lost: at exit, and before an "
                                 "import replaces them."));
  ui_saveWindowPos = check(tr("Save window &position"), "ui_saveWindowPos",
                           tr("The next start opens the window where it was."));
  ui_saveWindowSize = check(tr("Save window si&ze"), "ui_saveWindowSize",
                            tr("The next start opens the window in the size it had."));
  ui_saveBench = check(tr("Save the &bench"), "ui_saveBench",
                       tr("The bench is saved as it stands; off: a changed bench asks, and the next start "
                          "opens it as last saved."));
  form->addRow(QString(), ui_saveBench);
  form->addRow(QString(), ui_alertUnsavedData);
  form->addRow(QString(), ui_saveWindowPos);
  form->addRow(QString(), ui_saveWindowSize);

  // the programs QtDMM runs: sigrok-cli for the meters it reads through sigrok
  addSection(form, tr("Programs"));
  ui_sigrokExe = new QLineEdit(this);
  ui_sigrokExe->setObjectName("ui_sigrokExe");
  ui_sigrokExe->setPlaceholderText("sigrok-cli");
  ui_sigrokExe->setMinimumWidth(fontMetrics().horizontalAdvance('x') * 32);
  ui_sigrokExe->setToolTip(tr("The program QtDMM runs for the meters it reads through sigrok; "
                              "a name is searched in the PATH."));
  auto *browse = new QToolButton(this);
  browse->setObjectName("ui_sigrokExeButton");
  browse->setIcon(QIcon::fromTheme("document-open"));
  browse->setToolTip(tr("Choose sigrok-cli"));
  connect(browse, &QToolButton::clicked, this, [this]
  {
    QString filter = "sigrok-cli";
#ifdef Q_OS_WIN
    filter += ".exe";
#endif
    const QString file = QFileDialog::getOpenFileName(this, tr("Sigrok-cli executable"), QString(),
                                                      QString("sigrok (%1)").arg(filter));
    if (!file.isEmpty())
      ui_sigrokExe->setText(file);
  });
  form->addRow(tr("&sigrok-cli:"), row({ ui_sigrokExe, browse }, false));
  // LabPlot for Export, Then open in LabPlot; empty: searched
  ui_labPlotExe = new QLineEdit(this);
  ui_labPlotExe->setObjectName("ui_labPlotExe");
  ui_labPlotExe->setPlaceholderText(tr("searched"));
  ui_labPlotExe->setToolTip(tr("The program the export opens a recording in; empty: labplot in the PATH, "
                               "the Flatpak or the usual place."));
  auto *browseLabPlot = new QToolButton(this);
  browseLabPlot->setObjectName("ui_labPlotExeButton");
  browseLabPlot->setIcon(QIcon::fromTheme("document-open"));
  browseLabPlot->setToolTip(tr("Choose LabPlot"));
  connect(browseLabPlot, &QToolButton::clicked, this, [this]
  {
    const QString file = QFileDialog::getOpenFileName(this, tr("LabPlot executable"));
    if (!file.isEmpty())
      ui_labPlotExe->setText(QDir::toNativeSeparators(file));
  });
  form->addRow(tr("&LabPlot:"), row({ ui_labPlotExe, browseLabPlot }, false));

  // where New project basket starts; the basket itself is optional
  addSection(form, tr("Project"));
  ui_basketBase = new QLineEdit(this);
  ui_basketBase->setObjectName("ui_basketBase");
  ui_basketBase->setMinimumWidth(fontMetrics().horizontalAdvance('x') * 45);
  ui_basketBase->setPlaceholderText(defaultBasketBase());
  ui_basketBase->setToolTip(tr("New projects are made in this folder."));
  auto *browseBase = new QToolButton(this);
  browseBase->setObjectName("ui_basketBaseButton");
  browseBase->setIcon(QIcon::fromTheme("document-open"));
  browseBase->setToolTip(tr("Choose the folder for new projects"));
  connect(browseBase, &QToolButton::clicked, this, [this]
  {
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Folder for new projects"), basketBase());
    if (!dir.isEmpty())
      ui_basketBase->setText(QDir::toNativeSeparators(dir));
  });
  form->addRow(tr("&Folder for new projects:"), row({ ui_basketBase, browseBase }, false));
  ui_byType = check(tr("Files into folders by &type"), "ui_byType",
                    tr("Benches, recordings, images, analysis and documents each go into a folder of their own in "
                       "the project, made with the first file. Files already there stay where they are."));
  form->addRow(QString(), ui_byType);

  if (DesktopIntegration::available())
    addDesktopSection(form);

  // a new version: the banner asks at the first start (ui/updatebar.h)
  if (UpdateCheck::enabled())
  {
    addSection(form, tr("Updates"));
    ui_updateCheck = check(tr("Look for a &new version at start"), "ui_updateCheck",
                           tr("Once a day QtDMM fetches the list of releases from qtdmm.github.io and offers "
                              "a newer version; nothing else is sent."));
    ui_updateBeta = check(tr("Also release &candidates"), "ui_updateBeta",
                          tr("Offers the release candidates (rc) of the next version too."));
    ui_news = check(tr("Show ne&ws from qtdmm.de"), "ui_news",
                    tr("At start, once a day, the newest entry of the news on qtdmm.de that was not shown yet."));
    form->addRow(QString(), ui_updateCheck);
    form->addRow(QString(), ui_updateBeta);
    form->addRow(QString(), ui_news);
    connect(ui_updateCheck, &QCheckBox::toggled, ui_updateBeta, &QWidget::setEnabled);
  }
}

void GeneralPrefs::addDesktopSection(QFormLayout *form)
{
  // an AppImage has no installer: QtDMM in the menu and its files opened by a double click
  addSection(form, tr("Desktop"));
  ui_desktopSetUp = new QPushButton(QIcon::fromTheme("system-run"), tr("Set up &desktop integration"), this);
  ui_desktopSetUp->setObjectName("ui_desktopSetUp");
  ui_desktopSetUp->setToolTip(tr("Puts QtDMM into the application menu and opens recordings, benches and projects "
                                 "with it on a double click, for this user and at once. For an AppImage "
                                 "or a program built here; a package does it already."));
  ui_desktopRemove = new QPushButton(QIcon::fromTheme("edit-delete"), tr("Re&move"), this);
  ui_desktopRemove->setObjectName("ui_desktopRemove");
  ui_desktopRemove->setToolTip(tr("Removes what Set up desktop integration made."));
  ui_desktopState = new QLabel(this);
  ui_desktopState->setObjectName("ui_desktopState");
  ui_desktopState->setWordWrap(true);
  form->addRow(QString(), row({ ui_desktopSetUp, ui_desktopRemove }));
  form->addRow(QString(), ui_desktopState);
  connect(ui_desktopSetUp, &QPushButton::clicked, this, [this]
  {
    QString error;
    if (!DesktopIntegration::setUp(&error))
      QMessageBox::warning(this, tr("Desktop integration"), error);
    showDesktopState();
  });
  connect(ui_desktopRemove, &QPushButton::clicked, this, [this]
  {
    DesktopIntegration::remove();
    showDesktopState();
  });
  showDesktopState();
}

void GeneralPrefs::showDesktopState()
{
  const bool done = DesktopIntegration::isSetUp();
  // one of another program (an AppImage moved) is taken back too (R28-04)
  ui_desktopRemove->setEnabled(DesktopIntegration::isPresent());
  ui_desktopState->setText(done ? tr("Set up for %1.").arg(QDir::toNativeSeparators(DesktopIntegration::program()))
                                : tr("Not set up for this program."));
}

QString GeneralPrefs::defaultBasketBase()
{
  return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/QtDMM");
}

QString GeneralPrefs::basketBase() const
{
  const QString dir = ui_basketBase->text().trimmed();
  return QDir::fromNativeSeparators(dir.isEmpty() ? defaultBasketBase() : dir);
}

bool GeneralPrefs::alertUnsavedData() const
{
  return ui_alertUnsavedData->isChecked();
}

bool GeneralPrefs::saveWindowPosition() const
{
  return ui_saveWindowPos->isChecked();
}

bool GeneralPrefs::saveWindowSize() const
{
  return ui_saveWindowSize->isChecked();
}

QString GeneralPrefs::sigrokExecutable() const
{
  const QString exe = ui_sigrokExe->text().trimmed();
  return exe.isEmpty() ? QStringLiteral("sigrok-cli") : exe;
}

QString GeneralPrefs::labPlotExecutable() const
{
  return QDir::fromNativeSeparators(ui_labPlotExe->text().trimmed());
}

void GeneralPrefs::defaultsSLOT()
{
  ui_saveBench->setChecked(m_cfg->getBool("Windows/auto-save", true));
  ui_alertUnsavedData->setChecked(m_cfg->getBool("Alert/unsaved-file", true));
  ui_saveWindowPos->setChecked(m_cfg->getBool("Save/window-pos", true));
  ui_saveWindowSize->setChecked(m_cfg->getBool("Save/window-size", true));
  ui_sigrokExe->setText(m_cfg->getString("Port settings/sigrok_exe", "sigrok-cli"));
  ui_labPlotExe->setText(QDir::toNativeSeparators(m_cfg->getString("Programs/labplot")));
  ui_basketBase->setText(QDir::toNativeSeparators(m_cfg->getString("Basket/base-dir")));
  ui_byType->setChecked(m_cfg->getBool("Basket/by-type", true));
  if (ui_updateCheck)
  {
    ui_updateCheck->setChecked(m_cfg->getBool("Update/check"));
    ui_updateBeta->setChecked(m_cfg->getBool("Update/beta"));
    ui_updateBeta->setEnabled(ui_updateCheck->isChecked());
    ui_news->setChecked(m_cfg->getBool("Update/news", m_cfg->getBool("Update/check")));
  }
}

void GeneralPrefs::factoryDefaultsSLOT()
{
  ui_saveBench->setChecked(true);
  ui_alertUnsavedData->setChecked(true);
  ui_saveWindowPos->setChecked(true);
  ui_saveWindowSize->setChecked(true);
  ui_sigrokExe->setText("sigrok-cli");
  ui_labPlotExe->clear();
  ui_basketBase->clear();
  ui_byType->setChecked(true);
  if (ui_updateCheck)
  {
    ui_updateCheck->setChecked(false);
    ui_updateBeta->setChecked(false);
    ui_news->setChecked(false);
  }
}

void GeneralPrefs::applySLOT()
{
  m_cfg->setBool("Windows/auto-save", ui_saveBench->isChecked());
  m_cfg->setBool("Alert/unsaved-file", alertUnsavedData());
  m_cfg->setBool("Save/window-pos", saveWindowPosition());
  m_cfg->setBool("Save/window-size", saveWindowSize());
  m_cfg->setString("Port settings/sigrok_exe", sigrokExecutable());
  m_cfg->setString("Programs/labplot", labPlotExecutable());
  m_cfg->setString("Basket/base-dir", ui_basketBase->text().trimmed().isEmpty() ? QString() : basketBase());
  m_cfg->setBool("Basket/by-type", ui_byType->isChecked());
  // not asked yet and left off: the banner still asks
  if (ui_updateCheck && (ui_updateCheck->isChecked() || !m_cfg->getString("Update/check").isEmpty()))
    m_cfg->setBool("Update/check", ui_updateCheck->isChecked());
  if (ui_updateBeta)
    m_cfg->setBool("Update/beta", ui_updateBeta->isChecked());
  if (ui_news && (ui_news->isChecked() || !m_cfg->getString("Update/check").isEmpty()))
    m_cfg->setBool("Update/news", ui_news->isChecked());
}
