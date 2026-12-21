// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/recordingexport.h"

#include <QThread>

#include <utility>

void RecordingExport::Job::saved() const
{
  for (const Source &s : m_stores)
    if (s.store)
      s.store->saved(s.changes);
}

RecordingExport::RecordingExport(QObject *parent) : QObject(parent) {}

RecordingExport::~RecordingExport()
{
  if (!m_thread)
    return;
  m_thread->disconnect(this);
  m_thread->wait();
}

bool RecordingExport::start(const Job &job, const Done &done)
{
  if (running())
    return false;
  m_job = job;
  m_done = done;
  m_result = std::make_shared<Result>();
  // the thread has its own snapshot, given up there as soon as the rows are made
  m_thread = QThread::create([snapshot = std::exchange(m_job.snapshot, {}), path = job.path, columns = job.columns,
                              result = m_result]() mutable
  {
    const Recording recording = std::exchange(snapshot, {}).toRecording();
    result->ok = RecordingFile::writeAny(recording, path, &result->error, columns);
  });
  m_thread->setParent(this);
  m_thread->setObjectName(QStringLiteral("export"));
  connect(m_thread, &QThread::finished, this, &RecordingExport::finish);
  m_thread->start(QThread::LowPriority);
  Q_EMIT runningChanged(true);
  return true;
}

void RecordingExport::finish()
{
  m_thread->deleteLater();
  m_thread = nullptr;
  const Job job = std::exchange(m_job, {});
  const Done done = std::exchange(m_done, {});
  const std::shared_ptr<Result> result = std::exchange(m_result, {});
  if (result->ok)
    job.saved();
  if (done)
    done(result->ok, result->error);
  if (!running())   // done may have started the next
    Q_EMIT runningChanged(false);
}
