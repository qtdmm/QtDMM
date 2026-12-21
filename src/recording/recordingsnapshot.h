// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVector>

#include "core/sampletypes.h"
#include "recording/recordingfile.h"
#include "recording/recordingseries.h"

class FileProgress;

/// A step of the grid: the recording at the sample time, for the export.
struct GridPoint
{
  qint64  t = 0;            ///< ms since the start of the recording, a multiple of the step
  double  value = 0;        ///< the time-weighted mean over the step (the value at t for the first); NaN = none
  Quality quality = Quality::Valid;   ///< the worst in the step
  quint32 limit = 0;        ///< the limit test's verdicts and the meter's states in the step (SampleFlag::Limit*, State)
};

/// What a RecordingStore holds at one moment (RecordingStore::snapshot()),
/// all of it by value: the export's rows are made from it in another thread
/// (RecordingExport) while the store goes on recording. Taking one is cheap,
/// the series share their points with the store until it changes them.
struct RecordingSnapshot
{
  /// Another value: of the same meter, or with foreign of another one,
  /// whose time 0 is at offset on this time.
  struct Other
  {
    RecordingSeries series;
    QString device;
    bool    foreign = false;
    qint64  offset = 0;
  };
  /// A mark as meta.json has it, but for its time.
  struct Mark
  {
    qint64      t = 0;   ///< ms since startTime
    QJsonObject json;
  };

  bool            raw = false;       ///< every reading, not the grid
  RecordingSeries series;            ///< the main value
  QList<Other>    more;
  QList<Mark>     marks;
  QString         unit;
  QString         device;            ///< Recording::device
  QJsonObject     meta;              ///< Recording::meta but for the marks
  QDateTime       startTime;
  qint64          origin = 0;        ///< RecordingStore::origin()
  qint64          duration = 0;      ///< RecordingStore::duration()
  int             sampleTime = 1;    ///< tenths of a second
  int             loadedGrid = 0;    ///< the points are the steps of this grid (a file); 0 = readings
  bool            holdOrigin = false;///< the start stays, several meters on one time base

  /// The rows of the export, see RecordingStore::toRecording(). Cancelled
  /// by @p progress it has only some of them.
  Recording toRecording(FileProgress *progress = nullptr) const;
  /// The grid of @p values, its first step at @p start.
  QVector<GridPoint> gridOf(const RecordingSeries &values, int tenths, qint64 start = 0) const;
};
