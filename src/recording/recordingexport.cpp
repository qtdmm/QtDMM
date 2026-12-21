// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/recordingexport.h"

#include <memory>
#include <utility>

void RecordingExport::Job::saved() const
{
  for (const Source &s : m_stores)
    if (s.store)
      s.store->saved(s.changes);
}

RecordingExport::RecordingExport(QObject *parent) : FileJob(parent) {}

bool RecordingExport::start(const Job &job, const Done &done)
{
  struct Result
  {
    bool    ok = false;
    QString error;
  };
  const auto result = std::make_shared<Result>();
  // the thread has its own snapshot, given up there as soon as the rows are made
  Job written = job;
  const auto snapshot = std::make_shared<RecordingSnapshot>(std::exchange(written.snapshot, {}));
  return begin([snapshot, result, path = job.path, columns = job.columns](FileProgress *progress)
  {
    FileProgress::part(progress, RecordingFile::rowsShare(path));
    const Recording recording = std::exchange(*snapshot, {}).toRecording(progress);
    if (!progress->cancelled())
      result->ok = RecordingFile::writeAny(recording, path, &result->error, columns, progress);
  },
  [written, result, done](bool cancelled)
  {
    if (result->ok)
      written.saved();
    if (done)
      done(result->ok, !result->ok && cancelled ? QString() : result->error);
  });
}
