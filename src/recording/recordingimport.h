// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <functional>
#include <memory>

#include "recording/filejob.h"
#include "recording/recordingstore.h"

/// Reads a recording from a file in a thread of its own (FileJob), up to the
/// series a RecordingStore takes as they are (RecordingStore::Loaded).
class RecordingImport : public FileJob
{
  Q_OBJECT
public:
  /// @p loaded, or none and @p error why (translated); empty when cancelled.
  using Done = std::function<void(const std::shared_ptr<const RecordingStore::Loaded> &loaded, const QString &error)>;

  explicit RecordingImport(QObject *parent = nullptr) : FileJob(parent) {}
  /// Nobody takes it any more: cancelled.
  ~RecordingImport() override { cancel(); }

  /// Reads @p path: the values of the file's own meter (RecordingFile::devicePart()).
  /// @p done is called in this thread, once. False while another one runs.
  bool start(const QString &path, const Done &done);

  /// The same at once, in this thread.
  static std::shared_ptr<const RecordingStore::Loaded> read(const QString &path, QString *error,
                                                            FileProgress *progress = nullptr);
};
