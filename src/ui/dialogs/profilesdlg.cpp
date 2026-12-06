// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/profilesdlg.h"

#include <QDialogButtonBox>
#include <QFileInfo>
#include <QPainter>
#include <QSettings>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include "core/devicelibrary.h"
#include "service/profiles.h"
#include "ui/devicesymbol.h"

namespace
{
constexpr int kIdRole = Qt::UserRole;
constexpr int kRunsRole = Qt::UserRole + 1;
const QSize kPreview(320, 200);

/// The profile's picture from when its QtDMM last ended; without one the
/// symbols of the devices it had open.
QPixmap previewOf(const Profiles::Profile &p, qreal dpr)
{
  // all of one size, so the names stand in line
  QPixmap out(kPreview * dpr);
  out.setDevicePixelRatio(dpr);
  out.fill(Qt::transparent);
  const QPixmap shot(Profiles::previewFile(p.file));
  if (!shot.isNull())
  {
    QPixmap fitted = shot.scaled(kPreview * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    fitted.setDevicePixelRatio(dpr);
    const QSizeF size = fitted.deviceIndependentSize();
    QPainter(&out).drawPixmap(QPointF((kPreview.width() - size.width()) / 2, (kPreview.height() - size.height()) / 2), fitted);
    return out;
  }
  // nothing to show yet (a profile never used, or no devices): QtDMM's own symbol
  auto placeholder = [&out, dpr]
  {
    const int side = kPreview.height() / 2;
    const QPixmap logo = DeviceSymbol::pixmap(QStringLiteral("QtDMM"), DeviceType::Virtual, QSize(side, side), dpr,
                                              DeviceSymbol::Design::Flat);
    QPainter(&out).drawPixmap((kPreview.width() - side) / 2, (kPreview.height() - side) / 2, logo);
    return out;
  };
  const QStringList ids = QSettings(p.file, QSettings::IniFormat)
                            .value("Windows/open-devices")
                            .toString()
                            .split(' ', Qt::SkipEmptyParts);
  if (ids.isEmpty())
    return placeholder();
  const DeviceLibrary library(QFileInfo(p.file).absolutePath());
  const int shown = int(std::min<qsizetype>(ids.size(), 4));
  const int side = std::min(kPreview.height(), kPreview.width() / shown);
  QPainter painter(&out);
  int x = (kPreview.width() - shown * side) / 2;
  for (int i = 0; i < shown; ++i, x += side)
    if (const std::optional<MyDevice> d = library.find(ids.at(i)))
      painter.drawPixmap(x, (kPreview.height() - side) / 2, DeviceSymbol::ofDevice(*d, QSize(side, side), dpr));
  return out;
}
}   // namespace

ProfilesDlg::ProfilesDlg(const QString &configDir, const QString &current, bool currentRuns, QWidget *parent)
  : QDialog(parent), m_configDir(configDir), m_current(current), m_currentRuns(currentRuns)
{
  setWindowTitle(tr("QtDMM: Profiles"));
  auto *layout = new QVBoxLayout(this);
  auto *intro = new QLabel(tr("Each profile is a QtDMM with settings, windows and benches of its own; "
                              "My devices are shared by all."),
                           this);
  intro->setWordWrap(true);
  layout->addWidget(intro);
  m_list = new QListWidget(this);
  m_list->setObjectName("list_Profiles");
  m_list->setIconSize(kPreview);
  m_list->setSpacing(2);
  layout->addWidget(m_list);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
  m_new = buttons->addButton(tr("&New..."), QDialogButtonBox::ActionRole);
  m_duplicate = buttons->addButton(tr("D&uplicate..."), QDialogButtonBox::ActionRole);
  m_rename = buttons->addButton(tr("&Rename..."), QDialogButtonBox::ActionRole);
  m_delete = buttons->addButton(tr("&Delete"), QDialogButtonBox::ActionRole);
  m_open = buttons->addButton(tr("&Open"), QDialogButtonBox::AcceptRole);
  m_open->setDefault(true);
  layout->addWidget(buttons);

  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(m_new, &QPushButton::clicked, this, &ProfilesDlg::newProfile);
  connect(m_delete, &QPushButton::clicked, this, &ProfilesDlg::deleteProfile);
  connect(m_duplicate, &QPushButton::clicked, this, &ProfilesDlg::duplicateProfile);
  connect(m_rename, &QPushButton::clicked, this, &ProfilesDlg::renameProfile);
  connect(m_open, &QPushButton::clicked, this, &ProfilesDlg::openProfile);
  connect(m_list, &QListWidget::itemDoubleClicked, this, &ProfilesDlg::openProfile);
  connect(m_list, &QListWidget::currentRowChanged, this, &ProfilesDlg::updateButtons);

  fill();
  resize(720, 640);
}

void ProfilesDlg::fill(const QString &select)
{
  m_list->clear();
  for (const Profiles::Profile &p : Profiles::list(m_configDir))
  {
    const bool here = p.id == m_current && m_currentRuns;
    // a running one is in use now: its file's date says nothing then
    QString state;
    if (here)
      state = tr("this QtDMM");
    else if (p.running)
      state = tr("running");
    else if (QFileInfo::exists(p.file))
      state = tr("last used %1").arg(QLocale().toString(p.changed, QLocale::ShortFormat));
    else
      state = tr("not used yet");
    auto *item = new QListWidgetItem(QString("%1\n%2").arg(p.id.isEmpty() ? tr("Default") : p.id, state), m_list);
    item->setIcon(previewOf(p, devicePixelRatioF()));
    item->setData(kIdRole, p.id);
    item->setData(kRunsRole, p.running || here);
    QFont font = item->font();
    font.setItalic(p.id.isEmpty());
    font.setBold(p.running || here);
    item->setFont(font);
    if (!select.isEmpty() && p.id == select)
      m_list->setCurrentItem(item);
  }
  // else the first one not running: the one to open, most likely
  for (int row = 0; !m_list->currentItem() && row < m_list->count(); ++row)
    if (!m_list->item(row)->data(kRunsRole).toBool())
      m_list->setCurrentRow(row);
  if (!m_list->currentItem() && m_list->count() > 0)
    m_list->setCurrentRow(0);
  updateButtons();
}

QString ProfilesDlg::selectedId() const
{
  const QListWidgetItem *item = m_list->currentItem();
  return item ? item->data(kIdRole).toString() : QString();
}

bool ProfilesDlg::selectedRuns() const
{
  const QListWidgetItem *item = m_list->currentItem();
  return item && item->data(kRunsRole).toBool();
}

void ProfilesDlg::updateButtons()
{
  const bool any = m_list->currentItem() != nullptr;
  const bool here = any && m_currentRuns && selectedId() == m_current;
  m_delete->setEnabled(any && !selectedId().isEmpty() && !selectedRuns());
  m_rename->setEnabled(m_delete->isEnabled());
  m_duplicate->setEnabled(any);
  m_open->setEnabled(any && !here);
}

QString ProfilesDlg::askName(const QString &title, const QString &label, const QString &suggestion)
{
  bool ok = false;
  const QString name = QInputDialog::getText(this, title, label, QLineEdit::Normal, suggestion, &ok).trimmed();
  return ok ? name : QString();
}

void ProfilesDlg::newProfile()
{
  const QString title = tr("QtDMM: New profile");
  QString name;
  for (;;)
  {
    name = askName(title,
                   tr("Name of the new profile (letters, digits, - and _):\n"
                      "It starts with the settings of the default profile, without its bench."),
                   name);
    if (name.isEmpty())
      return;
    QString error;
    if (Profiles::create(name, m_configDir, &error))
      break;
    QMessageBox::warning(this, title, error);
  }
  fill(name);
}

void ProfilesDlg::duplicateProfile()
{
  const QString from = selectedId();
  const QString title = tr("QtDMM: Duplicate profile");
  QString name = (from.isEmpty() ? QStringLiteral("default") : from) + "-2";
  for (;;)
  {
    name = askName(title, tr("Name of the copy (letters, digits, - and _):"), name);
    if (name.isEmpty())
      return;
    QString error;
    if (Profiles::duplicate(from, name, m_configDir, &error))
      break;
    QMessageBox::warning(this, title, error);
  }
  fill(name);
}

void ProfilesDlg::renameProfile()
{
  const QString from = selectedId();
  const QString title = tr("QtDMM: Rename profile");
  QString name = from;
  for (;;)
  {
    name = askName(title, tr("New name of the profile \"%1\" (letters, digits, - and _):").arg(from), name);
    if (name.isEmpty() || name == from)
      return;
    QString error;
    if (Profiles::rename(from, name, m_configDir, &error))
      break;
    QMessageBox::warning(this, title, error);
  }
  fill(name);
}

void ProfilesDlg::deleteProfile()
{
  const QString id = selectedId();
  const QString title = tr("QtDMM: Delete profile");
  QMessageBox question(QMessageBox::Question, title, tr("Move the settings of the profile \"%1\" to the trash?").arg(id),
                       QMessageBox::Cancel, this);
  QPushButton *trash = question.addButton(tr("Move to &trash"), QMessageBox::AcceptRole);
  question.setDefaultButton(trash);
  question.exec();
  if (question.clickedButton() != trash)
    return;
  QString error;
  if (!Profiles::remove(id, m_configDir, &error))
  {
    // no trash to take it (some systems, containers): for good, when asked
    const QString file = Profiles::settingsFile(id, m_configDir);
    if (QFileInfo::exists(file) && !Profiles::isRunning(file))
    {
      QMessageBox forGood(QMessageBox::Warning, title,
                          tr("%1\nDelete the profile \"%2\" for good? This cannot be undone.").arg(error, id),
                          QMessageBox::Cancel, this);
      QPushButton *remove = forGood.addButton(tr("Delete for &good"), QMessageBox::DestructiveRole);
      forGood.setDefaultButton(QMessageBox::Cancel);
      forGood.exec();
      if (forGood.clickedButton() == remove && !Profiles::remove(id, m_configDir, &error, true))
        QMessageBox::warning(this, title, error);
    }
    else
      QMessageBox::warning(this, title, error);
  }
  fill();
}

void ProfilesDlg::openProfile()
{
  if (!m_open->isEnabled())
    return;
  QString error;
  if (!Profiles::open(selectedId(), m_configDir, &error))
  {
    QMessageBox::warning(this, tr("QtDMM: Profiles"), error);
    fill(selectedId());
    return;
  }
  accept();
}
