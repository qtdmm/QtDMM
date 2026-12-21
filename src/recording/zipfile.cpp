// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/zipfile.h"

#include <miniz.h>

#include <limits>
#include <memory>

#include "recording/fileprogress.h"

namespace
{
// deflated piece by piece, the same bytes as in one go; nothing when it
// fails or is cancelled
std::optional<QByteArray> deflated(const QByteArray &data, FileProgress *progress)
{
  // 32 probes instead of the default 128: a third faster on a large
  // recording, the file larger by up to about 1 %
  constexpr int kProbes = 32;
  constexpr qsizetype kPiece = qsizetype(1) << 20;
  QByteArray out;
  auto put = [](const void *bytes, int size, void *to) -> mz_bool
  {
    static_cast<QByteArray *>(to)->append(static_cast<const char *>(bytes), size);
    return MZ_TRUE;
  };
  const auto deflate = std::make_unique<tdefl_compressor>();   // too large for the stack of a thread
  if (tdefl_init(deflate.get(), put, &out, kProbes) != TDEFL_STATUS_OKAY)
    return std::nullopt;
  for (qsizetype at = 0; at < data.size(); at += kPiece)
  {
    const qsizetype size = qMin(kPiece, data.size() - at);
    const bool last = at + size == data.size();
    if (!FileProgress::step(progress, at, data.size())
        || tdefl_compress_buffer(deflate.get(), data.constData() + at, size_t(size), last ? TDEFL_FINISH : TDEFL_NO_FLUSH)
             != (last ? TDEFL_STATUS_DONE : TDEFL_STATUS_OKAY))
      return std::nullopt;
  }
  return out;
}
}

bool ZipWriter::add(const QByteArray &name, const QByteArray &data, bool store, const QDateTime &time, FileProgress *progress)
{
  // the sizes and offsets are 32 bits, the number of entries 16
  constexpr qint64 kLimit = 0xffffffffLL;
  if (m_entries.size() >= 0xffff || qint64(m_data.size()) + data.size() + name.size() + 30 > kLimit)
    return false;
  QByteArray payload;
  quint16 method = 0;
  if (!store && !data.isEmpty())
  {
    const std::optional<QByteArray> packed = deflated(data, progress);
    if (!packed)
      return false;
    payload = *packed;
    method = 8;
  }
  else
    payload = data;
  if (qint64(m_data.size()) + payload.size() + name.size() + 30 > kLimit)
    return false;
  const quint32 crc = quint32(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const mz_uint8 *>(data.constData()), size_t(data.size())));

  Entry e;
  e.name = name;
  e.crc = crc;
  e.compressed = quint32(payload.size());
  e.uncompressed = quint32(data.size());
  e.method = method;
  e.offset = quint32(m_data.size());
  // MS-DOS date and time, local, two seconds a step
  e.time = 0;
  e.date = 0x21;   // 1980-01-01
  const QDateTime local = time.toLocalTime();
  if (local.isValid() && local.date().year() >= 1980 && local.date().year() < 2108)
  {
    e.time = quint16((local.time().hour() << 11) | (local.time().minute() << 5) | (local.time().second() / 2));
    e.date = quint16(((local.date().year() - 1980) << 9) | (local.date().month() << 5) | local.date().day());
  }
  m_entries << e;

  // local file header
  put32(0x04034b50);
  put16(20);            // version needed
  put16(0x0800);        // flags: UTF-8 names
  put16(method);
  put16(e.time); put16(e.date);
  put32(crc);
  put32(e.compressed);
  put32(e.uncompressed);
  put16(quint16(name.size()));
  put16(0);             // extra
  m_data += name;
  m_data += payload;
  return true;
}

QByteArray ZipWriter::finish()
{
  const quint32 cdStart = quint32(m_data.size());
  for (const Entry &e : m_entries)
  {
    put32(0x02014b50);
    put16(20); put16(20);
    put16(0x0800);
    put16(e.method);
    put16(e.time); put16(e.date);
    put32(e.crc);
    put32(e.compressed);
    put32(e.uncompressed);
    put16(quint16(e.name.size()));
    put16(0); put16(0);   // extra, comment
    put16(0);             // disk
    put16(0); put32(0);   // attributes
    put32(e.offset);
    m_data += e.name;
  }
  const quint32 cdSize = quint32(m_data.size()) - cdStart;
  put32(0x06054b50);
  put16(0); put16(0);
  put16(quint16(m_entries.size())); put16(quint16(m_entries.size()));
  put32(cdSize);
  put32(cdStart);
  put16(0);
  return m_data;
}

std::optional<QByteArray> zipEntry(const QByteArray &zip, const QString &name, qint64 maxBytes)
{
  if (maxBytes < 0)
    return std::nullopt;
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_mem(&archive, zip.constData(), size_t(zip.size()), 0))
    return std::nullopt;
  const QByteArray utf8Name = name.toUtf8();
  const int index = mz_zip_reader_locate_file(&archive, utf8Name.constData(), nullptr, 0);
  mz_zip_archive_file_stat stat{};
  const bool allowed = index >= 0 && mz_zip_reader_file_stat(&archive, mz_uint(index), &stat)
                       && stat.m_uncomp_size <= quint64(maxBytes)
                       && stat.m_uncomp_size <= quint64(std::numeric_limits<qsizetype>::max());
  QByteArray bytes;
  bool extracted = false;
  if (allowed)
  {
    bytes.resize(qsizetype(stat.m_uncomp_size));
    extracted = stat.m_uncomp_size == 0 || mz_zip_reader_extract_to_mem(&archive, mz_uint(index), bytes.data(),
                                                                          size_t(bytes.size()), 0);
  }
  mz_zip_reader_end(&archive);
  if (!extracted)
    return std::nullopt;
  return bytes;
}

std::optional<QList<ZipFileEntry>> zipFiles(const QByteArray &zip, qint64 maxTotal)
{
  QList<ZipFileEntry> files;
  if (!zipVisit(zip, maxTotal, [&files](const ZipFileEntry &f) { files << f; return true; }))
    return std::nullopt;
  return files;
}

std::optional<QStringList> zipNames(const QByteArray &zip)
{
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_mem(&archive, zip.constData(), size_t(zip.size()), 0))
    return std::nullopt;
  QStringList names;
  bool ok = true;
  const mz_uint count = mz_zip_reader_get_num_files(&archive);
  for (mz_uint i = 0; ok && i < count; ++i)
  {
    mz_zip_archive_file_stat stat;
    ok = mz_zip_reader_file_stat(&archive, i, &stat);
    if (ok && !mz_zip_reader_is_file_a_directory(&archive, i))
      names << QString::fromUtf8(stat.m_filename);
  }
  mz_zip_reader_end(&archive);
  if (!ok)
    return std::nullopt;
  return names;
}

bool zipVisit(const QByteArray &zip, qint64 maxTotal, const std::function<bool(const ZipFileEntry &)> &visit)
{
  // text of a recording packs to a tenth or so, never to this
  constexpr qint64 kMaxRatio = 200, kRatioFrom = qint64(100) << 20;
  if (maxTotal < 0)
    return false;
  mz_zip_archive archive{};
  if (!mz_zip_reader_init_mem(&archive, zip.constData(), size_t(zip.size()), 0))
    return false;
  bool ok = true;
  const mz_uint count = mz_zip_reader_get_num_files(&archive);
  // the sizes the archive says first: a small file that unpacks to more
  // than the disk holds is refused before anything is unpacked
  qint64 total = 0;
  for (mz_uint i = 0; ok && i < count; ++i)
  {
    mz_zip_archive_file_stat stat;
    ok = mz_zip_reader_file_stat(&archive, i, &stat);
    if (ok)
    {
      ok = total <= maxTotal && stat.m_uncomp_size <= quint64(maxTotal - total);
      if (ok)
        total += qint64(stat.m_uncomp_size);
    }
  }
  ok = ok && (total <= kRatioFrom || total / kMaxRatio <= zip.size());
  for (mz_uint i = 0; ok && i < count; ++i)
  {
    if (mz_zip_reader_is_file_a_directory(&archive, i))
      continue;
    mz_zip_archive_file_stat stat;
    if (!mz_zip_reader_file_stat(&archive, i, &stat))
    {
      ok = false;
      break;
    }
    // an empty file: miniz's heap of 0 bytes may be none
    if (stat.m_uncomp_size == 0)
    {
      ok = visit(ZipFileEntry{ QString::fromUtf8(stat.m_filename), QByteArray() });
      continue;
    }
    size_t size = 0;
    void *data = mz_zip_reader_extract_to_heap(&archive, i, &size, 0);
    ok = data != nullptr;
    if (ok)
    {
      const ZipFileEntry file{ QString::fromUtf8(stat.m_filename), QByteArray(static_cast<const char *>(data), qsizetype(size)) };
      mz_free(data);
      ok = visit(file);
    }
  }
  mz_zip_reader_end(&archive);
  return ok;
}
