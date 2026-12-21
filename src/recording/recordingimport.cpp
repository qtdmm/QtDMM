// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/recordingimport.h"

#include "recording/recordingfile.h"

std::shared_ptr<const RecordingStore::Loaded> RecordingImport::read(const QString &path, QString *error, FileProgress *progress)
{
  FileProgress::part(progress, 0.93);
  std::optional<Recording> rec = RecordingFile::read(path, error, progress);
  if (!rec)
    return nullptr;
  // the columns of the file's own meter; those of others come with several values
  const Recording own = RecordingFile::devicePart(*rec, rec->device);
  rec.reset();
  FileProgress::part(progress, 1);
  auto loaded = std::make_shared<RecordingStore::Loaded>(RecordingStore::prepared(own, progress));
  return progress && progress->cancelled() ? nullptr : loaded;
}

bool RecordingImport::start(const QString &path, const Done &done)
{
  struct Result
  {
    std::shared_ptr<const RecordingStore::Loaded> loaded;
    QString error;
  };
  const auto result = std::make_shared<Result>();
  return begin([path, result](FileProgress *progress) { result->loaded = read(path, &result->error, progress); },
               [result, done](bool cancelled)
  {
    done(result->loaded, !result->loaded && cancelled ? QString() : result->error);
  });
}
