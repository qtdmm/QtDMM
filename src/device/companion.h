// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

/// The vendor program a device is reached through (DmmDecoder::companion()):
/// the OWON VDS1022 is read from the SCPI server of OWON's PC software, so
/// that program has to run first. Empty for every other device.
struct CompanionInfo
{
  QString desktopId;   ///< its desktop entry without ".desktop": the command and name come from there (Linux)
  QString name;        ///< shown when no desktop entry gives one: "OWON VDS1022 software"

  bool isValid() const { return !desktopId.isEmpty() || !name.isEmpty(); }
};

/// Finding and starting a companion program. The command is the one the
/// person typed in the device settings, else the Exec line of the program's
/// desktop entry.
namespace Companion
{
/// The path of @p desktopId's desktop entry in the applications folders, empty when none.
QString desktopFile(const QString &desktopId);

/// The command of a desktop entry's Exec value as program and arguments:
/// quoting and escapes as the Desktop Entry Specification has them, field
/// codes (%f, %U, ...) dropped, %% kept as %.
QStringList splitExec(const QString &exec);

/// A command line as typed in the settings: arguments split at spaces, "double quotes" keep one together.
QStringList splitCommand(const QString &command);

/// The command to start: @p command if given, else the desktop entry's. Empty when neither.
QStringList command(const CompanionInfo &info, const QString &command);

/// The name for menus: the desktop entry's Name, else CompanionInfo::name.
QString displayName(const CompanionInfo &info);

/// True for an address of this computer: localhost, 127.x, ::1 or one of its interfaces.
bool isLocalHost(const QString &host);

/// True when something accepts connections on @p host : @p port within @p timeoutMs.
bool listening(const QString &host, quint16 port, int timeoutMs = 300);

/// Starts @p command detached from QtDMM (it keeps running when QtDMM ends);
/// false with @p error set when it could not be started.
bool start(const QStringList &command, QString *error = nullptr);
}   // namespace Companion
