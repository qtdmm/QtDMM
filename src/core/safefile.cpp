// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/safefile.h"

#include <QCoreApplication>
#include <QSaveFile>

bool SafeFile::write(const QString &path, const QByteArray &data, QString *error)
{
  QSaveFile file(path);
  // not committed, the new one goes and the old one stays
  if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit())
    return true;
  if (error)
    // a full disk is no error for QSaveFile, only fewer bytes
    *error = file.error() == QFileDevice::NoError
               ? QCoreApplication::translate("SafeFile", "not everything could be written, is the disk full?")
               : file.errorString();
  return false;
}
