// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>
#include <QHash>

#include "device/capturelog.h"
#include "device/capturesteps.h"

class QCheckBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class MeterConnection;
class Settings;

/// The frames of one meter in a window beside the others, for a report of
/// what QtDMM reads wrong: the last ones with their bytes and what QtDMM read,
/// and those kept with what the meter showed then ("The meter shows:").
/// Exported as YAML (CaptureLog) to a folder chosen in the dialog, which is
/// remembered (Capture/folder).
///
/// For a kind of meter with guided steps (CaptureSteps) the window walks
/// through them: each says what to set the meter to, and once the meter
/// shows a new state for a second (CaptureWatcher) it proposes what QtDMM
/// reads as what the meter shows; Keep takes it and goes to the next step.
///
/// For an SCPI instrument QtDMM does not know (FrameFormat::ScpiCapture)
/// the window asks: a question typed, the standard ones (standardQuestions()
/// and the user's own, Capture/scpi-questions), in a guided step those of
/// the step (CONF?, FUNC? ...). Each answer is a frame with its question.
class CaptureDlg : public QDialog
{
  Q_OBJECT
public:
  /// Shows the frames of @p dmm from now on; @p name is the device's name in
  /// the title. @p settings keeps the export folder (may be null).
  CaptureDlg(MeterConnection *dmm, const QString &name, Settings *settings, QWidget *parent = nullptr);

  const CaptureLog &log() const { return m_log; }
  /// The YAML export writes (the head from the connection's meter).
  QString     yaml() const;
  /// The guided step shown (CaptureSteps::forType()); steps().size() when
  /// all are done.
  int         step() const { return m_step; }
  const QList<CaptureSteps::Step> &steps() const { return m_steps; }
  /// The questions "Standard questions" asks before the user's own.
  static QStringList standardQuestions();
  /// Those a guided step asks for an SCPI instrument.
  static QStringList stepQuestions();
  /// Asks @p questions of an SCPI instrument (ScpiCapture), one after the other.
  void        ask(const QStringList &questions);
  /// Writes yaml() to @p file; false with @p error on failure.
  bool        write(const QString &file, QString *error) const;

private:
  void        addFrame(const QByteArray &bytes, qint64 wall, const std::optional<DmmDecoder::DmmResponse> &response);
  void        keep();
  void        exportCapture();
  bool        guided() const;
  /// The meter's protocol is not known (FrameFormat::RawCapture): no
  /// reading, no proposal, only what the user enters.
  bool        raw() const;
  /// An SCPI instrument QtDMM does not know (FrameFormat::ScpiCapture).
  bool        scpi() const;
  void        answered(quint64 tag, const QByteArray &answer, bool none);
  void        editQuestions();
  void        addKeptRow(const CaptureLog::Kept &k);
  void        showStep();
  void        skipStep();
  void        stepBack();
  void        propose();

  MeterConnection *m_dmm;
  Settings    *m_settings;
  CaptureLog   m_log;
  QTreeWidget *m_frames;
  QTreeWidget *m_kept;
  QLineEdit   *m_shown;
  QPushButton *m_keep;
  QPushButton *m_pause;
  QCheckBox   *m_allFrames;
  QLineEdit   *m_query = nullptr;          ///< a question to ask (scpi())
  QPushButton *m_askStep = nullptr;        ///< the step's questions (scpi())
  QHash<quint64, QByteArray> m_asked;      ///< the questions on their way, by tag
  QList<CaptureLog::Frame> m_batch;        ///< the answers to the step's questions

  QList<CaptureSteps::Step> m_steps;
  int          m_step = 0;
  QStringList  m_skipped;
  CaptureWatcher m_watcher;
  QString      m_proposed;   ///< the text put into "The meter shows:", replaced by the next one
  std::optional<CaptureLog::Frame> m_proposedFrame;   ///< the frame it was read from, the one Keep takes
  QGroupBox   *m_guided = nullptr;
  QLabel      *m_stepTitle = nullptr;
  QLabel      *m_stepText = nullptr;
  QLabel      *m_stepHint = nullptr;
  QPushButton *m_back = nullptr;
  QPushButton *m_skip = nullptr;
  QPushButton *m_sendKey = nullptr;
};
