// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

#include <functional>
#include <memory>

#include "recording/recordingfile.h"
#include "recording/recordingsnapshot.h"
#include "recording/recordingstore.h"

class QThread;

/// Writes a recording to a file in a thread of its own: a large one takes
/// seconds (a spreadsheet much longer), and meanwhile the readings, the
/// alarms and the emergency off have to go on. One at a time.
///
/// What is written is the recording as it was at the start
/// (RecordingSnapshot). The file appears whole or not at all, as RecordingFile
/// writes it. The stores count as saved only for what is in the file: one that
/// recorded on, or began anew, stays unsaved.
class RecordingExport : public QObject
{
  Q_OBJECT
public:
  /// What to write and whose readings are in it.
  struct Job
  {
    RecordingSnapshot snapshot;
    QString           path;
    RecordingFile::Columns columns;

    /// @p store has its readings in the snapshot, as they are now.
    void add(RecordingStore *store) { m_stores << Source{ store, store->changes() }; }
    /// The file is written: those are saved.
    void saved() const;

  private:
    struct Source
    {
      QPointer<RecordingStore> store;
      quint64 changes = 0;
    };
    QList<Source> m_stores;
  };
  /// @p ok, or @p error why not (translated).
  using Done = std::function<void(bool ok, const QString &error)>;

  explicit RecordingExport(QObject *parent = nullptr);
  /// Waits for the thread: the file is written, but done is not called.
  ~RecordingExport() override;

  bool running() const { return m_thread != nullptr; }
  /// Starts @p job; @p done is called in this thread, once. False while
  /// another one runs, then nothing is done.
  bool start(const Job &job, const Done &done);

Q_SIGNALS:
  /// running() changed; at the end after done.
  void runningChanged(bool running);

private:
  struct Result
  {
    bool    ok = false;
    QString error;
  };
  void finish();

  QThread *m_thread = nullptr;
  Job      m_job;
  Done     m_done;
  std::shared_ptr<Result> m_result;
};
