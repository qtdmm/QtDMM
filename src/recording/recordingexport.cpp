// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/recordingexport.h"

#include <QThread>
#include <QTimer>

#include <utility>

void RecordingExport::Job::saved() const
{
  for (const Source &s : m_stores)
    if (s.store)
      s.store->saved(s.changes);
}

RecordingExport::RecordingExport(QObject *parent) : QObject(parent), m_look(new QTimer(this))
{
  m_look->setInterval(100);
  connect(m_look, &QTimer::timeout, this, [this]
  {
    if (percent() == m_percent)
      return;
    m_percent = percent();
    Q_EMIT progressed(m_percent);
  });
}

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
    FileProgress *progress = &result->progress;
    FileProgress::part(progress, RecordingFile::rowsShare(path));
    const Recording recording = std::exchange(snapshot, {}).toRecording(progress);
    if (progress->cancelled())
      return;
    result->ok = RecordingFile::writeAny(recording, path, &result->error, columns, progress);
  });
  m_thread->setParent(this);
  m_thread->setObjectName(QStringLiteral("export"));
  connect(m_thread, &QThread::finished, this, &RecordingExport::finish);
  m_percent = 0;
  m_look->start();
  m_thread->start(QThread::LowPriority);
  Q_EMIT runningChanged(true);
  return true;
}

void RecordingExport::cancel()
{
  if (m_result)
    m_result->progress.cancel();
}

void RecordingExport::finish()
{
  m_look->stop();
  m_thread->deleteLater();
  m_thread = nullptr;
  const Job job = std::exchange(m_job, {});
  const Done done = std::exchange(m_done, {});
  const std::shared_ptr<Result> result = std::exchange(m_result, {});
  if (result->ok)
    job.saved();
  if (done)
    done(result->ok, !result->ok && result->progress.cancelled() ? QString() : result->error);
  if (!running())   // done may have started the next
    Q_EMIT runningChanged(false);
}
