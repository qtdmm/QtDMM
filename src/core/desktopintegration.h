// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

/// The desktop integration for the logged-in user on Linux and the BSDs
/// (freedesktop): the desktop file, the file types (shared-mime-info) and the
/// icon under $XDG_DATA_HOME (~/.local/share), so that QtDMM is in the menu
/// and a double click on a recording, bench or project opens it. For a start
/// without a package that brings them along, an AppImage above all: the
/// desktop file starts this program ($APPIMAGE, else the running binary).
namespace DesktopIntegration
{
/// Whether this platform has it (Linux, BSD; not in a Flatpak, whose own
/// export does it).
bool    available();
/// The program the desktop file starts: $APPIMAGE, else the running binary.
QString program();
/// Whether the user's desktop file is there and starts program().
bool    isSetUp();
/// Whether a desktop file of setUp() is there, for this or another program
/// (an AppImage moved or renamed): remove() takes it back.
bool    isPresent();
/// Writes the files, then updates the caches (update-mime-database,
/// update-desktop-database, if there). False and @p error when a file
/// could not be written.
bool    setUp(QString *error = nullptr);
/// Removes the files setUp() wrote.
void    remove();
/// The desktop file for @p program: the one of the package with its Exec.
QString desktopFile(const QString &program);
}   // namespace DesktopIntegration
