// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

/// Writing a file whole or not at all.
namespace SafeFile
{
/// Writes @p data as the file @p path, which replaces an old one only when
/// all of it is written: on a full disk QIODevice::write() gives the number
/// of bytes that still fitted, not -1. False: the old file is as it was,
/// @p error says why.
bool write(const QString &path, const QByteArray &data, QString *error = nullptr);
}
