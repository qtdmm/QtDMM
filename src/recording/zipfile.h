// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class FileProgress;

/// A plain ZIP writer: local headers with the sizes known up front, no data
/// descriptors, no extra fields, then the central directory. miniz's own
/// writer sets the data-descriptor flag on every entry, which LibreOffice
/// rejects for the stored "mimetype" entry an ODS must begin with. Deflate
/// and CRC come from miniz.
class ZipWriter
{
public:
  /// Adds @p data as @p name, deflated or, with @p store, as it is, dated
  /// @p time (none: 1980-01-01). False when deflate fails or the archive
  /// would pass 4 GiB or 65535 entries (no ZIP64).
  /// Also false when @p progress says cancelled.
  bool add(const QByteArray &name, const QByteArray &data, bool store, const QDateTime &time = {},
           FileProgress *progress = nullptr);
  /// The archive with all entries added.
  QByteArray finish();

private:
  struct Entry { QByteArray name; quint32 crc, compressed, uncompressed, offset; quint16 method, time, date; };
  void put16(quint16 v) { m_data.append(char(v & 0xff)).append(char(v >> 8)); }
  void put32(quint32 v) { put16(quint16(v & 0xffff)); put16(quint16(v >> 16)); }
  QByteArray m_data;
  QList<Entry> m_entries;
};

/// The entry @p name of ZIP archive @p zip, nothing when it has none, exceeds
/// @p maxBytes, or @p zip is no archive (miniz's reader).
std::optional<QByteArray> zipEntry(const QByteArray &zip, const QString &name, qint64 maxBytes);

/// A file of a ZIP archive, unpacked.
struct ZipFileEntry
{
  QString    name;   ///< its path in the archive, '/' between folders
  QByteArray data;
};
/// All files of the ZIP archive @p zip (folders left out), in the archive's
/// order; nothing when @p zip is no archive, a file cannot be unpacked or
/// all of them unpacked would pass @p maxTotal bytes.
std::optional<QList<ZipFileEntry>> zipFiles(const QByteArray &zip, qint64 maxTotal);
/// The same, one file after the other given to @p visit, so only one of them
/// is in memory; false stops. False as well as zipFiles() gives nothing, and
/// for an archive that unpacks to far more than its size (a ZIP bomb).
bool zipVisit(const QByteArray &zip, qint64 maxTotal, const std::function<bool(const ZipFileEntry &)> &visit);
/// The names of its files, nothing unpacked; nothing when it is no archive.
std::optional<QStringList> zipNames(const QByteArray &zip);
