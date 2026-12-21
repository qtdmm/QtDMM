// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/filejob.h"

#include <QThread>
#include <QTimer>

#include <utility>

FileJob::FileJob(QObject *parent) : QObject(parent), m_look(new QTimer(this))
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

FileJob::~FileJob()
{
  if (!m_thread)
    return;
  m_thread->disconnect(this);
  m_thread->wait();
}

void FileJob::cancel()
{
  if (m_progress)
    m_progress->cancel();
}

bool FileJob::begin(const std::function<void(FileProgress *)> &work, const std::function<void(bool)> &after)
{
  if (running())
    return false;
  m_after = after;
  m_progress = std::make_shared<FileProgress>();
  m_thread = QThread::create([work, progress = m_progress] { work(progress.get()); });
  m_thread->setParent(this);
  m_thread->setObjectName(QStringLiteral("file"));
  connect(m_thread, &QThread::finished, this, &FileJob::finish);
  m_percent = 0;
  m_look->start();
  m_thread->start(QThread::LowPriority);
  Q_EMIT runningChanged(true);
  return true;
}

void FileJob::finish()
{
  m_look->stop();
  m_thread->wait();   // finished() comes a moment before the thread has ended
  m_thread->deleteLater();
  m_thread = nullptr;
  const auto after = std::exchange(m_after, {});
  const std::shared_ptr<FileProgress> progress = std::exchange(m_progress, {});
  after(progress->cancelled());
  if (!running())   // the next may have begun there
    Q_EMIT runningChanged(false);
}
