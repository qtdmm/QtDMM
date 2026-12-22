// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

#include <functional>

#include "core/updatecheck.h"

class FlatpakUpdate;
class NewsFeed;
struct NewsItem;
class UpdateDownload;

class QHBoxLayout;
class QLabel;
class Settings;

/// The update banner below the alarm banner: asks once whether QtDMM may
/// look for new versions, then offers a newer one with Download, What's new
/// and Skip this version; also the answer of Check for updates. Hidden
/// otherwise. The looking is UpdateCheck's; keys Update/check (unset: not
/// asked yet), Update/beta, Update/skip, Update/last (ISO date of the last
/// check at start, at most one a day).
///
/// The same question covers the news of qtdmm.de (NewsFeed, Update/news):
/// at start the newest entry not seen yet (News/seen, the newest guid
/// shown; the first fetch only remembers it) with Read and All news. A
/// release's entry is not shown on its own: What's new of the update offer
/// opens it. While an update is offered the news wait a day.
///
/// A pre-release (rc, dev) is offered pre-releases too, until its release.
///
/// The Windows installer and the AppImage are downloaded and checked here
/// (UpdateDownload), with the progress in the banner. The installer: Install
/// now hands it to the window (installReady()), which closes and starts it.
/// The AppImage replaces $APPIMAGE at once (UpdateCheck::replaceAppImage());
/// Restart now asks the window to close and start it (restartReady()).
/// The macOS bundle is replaced from the disk image while QtDMM runs
/// (UpdateCheck::installDmg()), Restart now as for the AppImage; where it
/// may not write, the disk image opens in the Finder instead. A bundle
/// installed by Homebrew is offered releases only, with Homebrew's command.
/// The Flatpak is updated by Flatpak's portal (FlatpakUpdate) from our
/// repository; Restart now starts the new version (restartReady() with an
/// empty path). Other kinds download in the browser.
///
/// A build from the sources behind master is told of the new commits; with
/// its sources still there, Update and build pulls, builds and replaces it
/// (RebuildDlg, SourceBuild), Restart now as for the AppImage.
class UpdateBar : public QWidget
{
  Q_OBJECT
public:
  explicit UpdateBar(Settings *settings, QWidget *parent = nullptr);

  /// At program start: asks the first time, else checks once a day when allowed.
  void startupCheck();
  /// Check for updates: at once, also a skipped version, with an answer either way.
  void checkNow();

  /// Whether pre-releases are offered: Update/beta, or this is one.
  bool beta() const;
  /// How this copy is installed (UpdateCheck::installKind(); tests set another).
  void setInstallKind(UpdateCheck::Install kind) { m_kind = kind; }
  /// The Flatpak's update (tests set a stand-in); the bar owns it.
  void setFlatpakUpdate(FlatpakUpdate *update);

Q_SIGNALS:
  /// The installer @p path is downloaded and checked, and the user wants it
  /// now: close QtDMM and run it (UpdateCheck::runInstaller()).
  void installReady(const QString &path);
  /// The AppImage, the macOS bundle @p path (….app) or a build from the
  /// sources was replaced by the new version, or the Flatpak updated
  /// (@p path empty), and the user wants
  /// it now: close QtDMM and start it (UpdateCheck::restartAppImage(),
  /// UpdateCheck::restartBundle(), FlatpakUpdate::restart()).
  void restartReady(const QString &path);

private:
  struct Button
  {
    QString text;
    std::function<void()> action;
  };
  /// Shows @p text with @p buttons and a close button.
  void showMessage(const QString &text, const QList<Button> &buttons);
  void ask();
  void checked(const QByteArray &feed);
  /// The versions (m_feed) and the news fetched: offer, answer, show news.
  void finish(const QList<NewsItem> &news);
  void showNews(const QList<NewsItem> &news);
  /// Update/news, unset: as Update/check.
  bool newsEnabled() const;
  void offer(const UpdateRelease &release);
  /// A build from the sources behind master: what is new, how to get it.
  void offerMaster(const MasterCommit &master);
  /// Downloads the installer of @p release, the banner shows how far.
  void download(const UpdateRelease &release, const UpdateFile &file);
  /// The Flatpak through its portal, the banner shows how far.
  void updateFlatpak(const UpdateRelease &release);
  /// macOS: the checked disk image @p dmg over the running bundle.
  void installDmg(const UpdateRelease &release, const QString &dmg);
  /// The download @p path is checked: install or offer it.
  void downloaded(const UpdateRelease &release, const UpdateFile &file, const QString &path);

  Settings *m_settings;
  UpdateCheck *m_check;
  UpdateDownload *m_download;
  FlatpakUpdate *m_flatpak;
  NewsFeed *m_news;
  QByteArray m_feed;   ///< latest.json of the running check
  UpdateCheck::Install m_kind;
  QLabel *m_text;
  QHBoxLayout *m_buttons;
  bool m_manual = false;   ///< the running check was asked for: answer it
};
