// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

/// Profiles: QtDMMs with settings of their own, one settings file each in
/// the config folder (QtDMM_<id>.conf, the default one QtDMM.conf), started
/// with --config-id <id>. My devices (devices.conf) are shared by all; each
/// profile has its own windows and its own saved benches in use. A profile
/// runs at most once (the settings lock, main.cpp).
namespace Profiles
{
struct Profile
{
  QString   id;        ///< empty: the default profile
  QString   file;      ///< its settings file
  bool      running = false;
  QDateTime lastUsed;  ///< when its QtDMM last ended (kLastUsed); invalid: never used
};

/// The settings key QtDMM writes when it ends: the date of "last used". A new
/// profile or a copy has it empty (never used); settings from before it was
/// written have none, their file's date counts.
inline constexpr const char *kLastUsed = "Profile/last-used";

/// The profiles in @p configDir (empty: the usual folder), the default one first.
QList<Profile> list(const QString &configDir = {});

/// The settings file of profile @p id.
QString settingsFile(const QString &id, const QString &configDir = {});

/// The picture of the windows of the profile with settings @p settingsFile, saved when its
/// QtDMM ends: QtDMM_lab.jpg next to QtDMM_lab.conf.
QString previewFile(const QString &settingsFile);

/// True when a QtDMM holds the settings file @p file.
bool isRunning(const QString &file);

/// True for a name a profile can have: letters, digits, - and _.
bool validId(const QString &id);

/// A new profile @p id: the default profile's settings without its bench (open
/// devices, windows, layout), so no first-start questions; its servers get
/// ports no other profile has (assignPorts()). False with @p error when it
/// exists or could not be written.
bool create(const QString &id, const QString &configDir = {}, QString *error = nullptr);

/// A copy of profile @p from as @p to, bench and picture included; ports as create().
bool duplicate(const QString &from, const QString &to, const QString &configDir = {}, QString *error = nullptr);

/// Renames profile @p from to @p to, picture included; not the default one, not a running one.
bool rename(const QString &from, const QString &to, const QString &configDir = {}, QString *error = nullptr);

/// Gives the servers of the profile with settings @p file (SCPI, HiSLIP, web
/// view) the first ports from their defaults on that no other profile in
/// @p configDir has, so two profiles can run at once. VXI-11 is off: its
/// port 111 is one for the computer.
void assignPorts(const QString &file, const QString &configDir = {});

/// Moves the settings of profile @p id and its picture to the trash, or with
/// @p permanently deletes them for good (where there is no trash); not the
/// default one, not a running one.
bool remove(const QString &id, const QString &configDir = {}, QString *error = nullptr, bool permanently = false);

/// The arguments of this QtDMM for profile @p id: the same as its own, with
/// another --config-id and without the devices to connect (--connect, --also).
QStringList arguments(const QString &id);
/// The same from @p given instead of this QtDMM's own (tests).
QStringList arguments(const QString &id, const QStringList &given);

/// Brings profile @p id to the front when it runs, else starts it.
bool open(const QString &id, const QString &configDir = {}, QString *error = nullptr);
}   // namespace Profiles
