// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include <functional>
#include <memory>

#include "recording/fileprogress.h"

class QThread;
class QTimer;

/// A file read or written in a thread of its own, one at a time, while the
/// readings, the alarms and the emergency off go on (RecordingExport,
/// RecordingImport): how far it is, and cancelling it.
class FileJob : public QObject
{
  Q_OBJECT
public:
  /// Waits for the thread; what was to follow is not done.
  ~FileJob() override;

  bool running() const { return m_thread != nullptr; }
  /// Ends the one under way soon.
  void cancel();
  /// How far it is, 0 to 100.
  int  percent() const { return m_progress ? m_progress->percent() : 0; }

Q_SIGNALS:
  /// running() changed; at the end after what followed.
  void runningChanged(bool running);
  /// percent() went on.
  void progressed(int percent);

protected:
  explicit FileJob(QObject *parent);
  /// Runs @p work in the thread, then @p after in this one, with whether it
  /// was cancelled (it may have been done all the same). running() is false
  /// in @p after: it may begin the next. False while another one runs.
  bool begin(const std::function<void(FileProgress *)> &work, const std::function<void(bool cancelled)> &after);

private:
  void finish();

  QThread *m_thread = nullptr;
  std::function<void(bool)> m_after;
  std::shared_ptr<FileProgress> m_progress;
  QTimer  *m_look;   ///< asks for the percent
  int      m_percent = 0;
};
