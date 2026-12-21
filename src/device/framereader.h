//======================================================================
// File:		readerthread.h
// Author:	Matthias Toussaint
// Created:	Sat Apr 14 12:42:06 CEST 2001
//----------------------------------------------------------------------
// This file is part of QtDMM.
//
// QtDMM is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// QtDMM is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with QtDMM.  If not, see <http://www.gnu.org/licenses/>.
//----------------------------------------------------------------------
// Copyright (c) 2001 Matthias Toussaint
// SPDX-License-Identifier: GPL-3.0-or-later
//======================================================================

#pragma once

#include <QtCore>
#include <QIODevice>
#include "device/frameformat.h"
#include "device/dmmdecoder.h"

class QSerialPort;

/// Collects bytes from the port and cuts them into decoder frames.
///
/// Despite the name this is no thread any more: it listens to
/// QIODevice::readyRead() of the port set with setHandle() and feeds every
/// byte into a ring buffer. After each byte the decoder's
/// DmmDecoder::checkFormat() is asked whether the buffer now ends with a
/// complete frame; if so the frame is emitted through readEvent() and the
/// value id advances (meters that send several lines per reading, see
/// setFramesPerReading()). For polled protocols (Metex14) a request is written to
/// the port once per second (start(), startRead()), or at the decoder's
/// DmmDecoder::pollInterval(). A question that has to wait for its command
/// to settle follows on a timer of its own (DmmDecoder::followUpMs()).
class FrameReader : public QObject
{
  Q_OBJECT
public:
  FrameReader(QObject *receiver);
  /// Starts the timer that sends poll requests (see startRead()), once a second
  /// or at the decoder's DmmDecoder::pollInterval().
  void        start();
  /// Arms the next poll request; MeterConnection calls this from its own timer.
  void        startRead();
  /// Switches to a new port (or none). Connections to the old port are dropped.
  void        setHandle(QIODevice *handle);
  /// Protocol of the connected meter; decides whether polling is needed.
  void        setFormat(FrameFormat::DataFormat format) { m_format = format; };
  /// Decoder whose checkFormat()/getPacketLength() delimit the frames.
  void        setDecoder(std::shared_ptr<DmmDecoder> decoder);
  /// For a decoder that cuts frames by time (DmmDecoder::frameGapMs()): a
  /// frame is never longer than this, so a meter that never pauses still
  /// gives frames.
  static constexpr int kMaxGapFrame = 256;

  /// Number of frames one reading consists of; the id passed with
  /// readEvent() cycles through 0..num-1.
  void        setFramesPerReading(int num) { m_framesPerReading = qMax(1, num); }

Q_SIGNALS:
  /// A complete frame: exactly DmmDecoder::getPacketLength() bytes, or for a
  /// variable-length protocol (packet length 0) everything received since
  /// the previous frame, terminator included. @p t (Sample::now()) and
  /// @p wall (ms since the epoch) are when readyRead() came, in the main
  /// thread: a busy event loop still shifts them, frames of one read share
  /// them. The arrival itself would need a reader thread or the transport.
  void        readEvent(const QByteArray &, int id, qint64 t, qint64 wall);

protected:
  bool                  m_readValue;
  char                  m_fifo[FIFO_LENGTH];
  char                  m_buffer[FIFO_LENGTH];
  FrameFormat::DataFormat m_format;
  int                   m_length;
  bool                  m_sendRequest;
  int                   m_id;
  int                   m_framesPerReading;
  std::shared_ptr<DmmDecoder> m_decoder;
  void sendReadRequest();

protected Q_SLOTS:
  void socketNotifierSLOT();
  void socketClose();

private:
  QIODevice *m_port;
  QTimer    *m_gapTimer = nullptr;   ///< frameGapMs(): fires after the pause
  QTimer    *m_pollTimer = nullptr;  ///< sends the poll requests (start())
  QTimer    *m_followTimer = nullptr;  ///< runs while a question waits for its command to settle
  void       sendFollowUp();
  int        m_waitTicks = 0;        ///< poll ticks since the last request without its frame
  /// DmmDecoder::lateAnswers(): the last frame that came, until it is clear which question it answers
  struct LateFrame
  {
    QByteArray data;
    qint64     t = 0;
    qint64     wall = 0;
    int        count = 0;            ///< frames since the question, this one too
  };
  LateFrame  m_lateFrame;
  static constexpr int kLateTicks = 3;   ///< kept longer than answerWaitMs() by these
  bool       keepLate(const QByteArray &frame, qint64 t, qint64 wall);
  void       releaseLate();
  void       emitFrame(const QByteArray &frame, qint64 t, qint64 wall);
  bool       answerOverdue() const;  ///< waited two ticks and DmmDecoder::answerWaitMs()
  QByteArray m_gapFrame;             ///< frameGapMs(): the bytes since the last frame
  qint64     m_gapT = 0;             ///< frameGapMs(): Sample::now() of its first byte
  qint64     m_gapWall = 0;
  void       readByGap();
  void       emitGapFrame();
  int        pollInterval() const;   ///< the decoder's, at least 50 ms
  int        ticksPerRequest() const;   ///< above a second: several ticks, so that an urgentRequest() goes soon
  int        m_ticksLeft = 0;        ///< ticksPerRequest(): until the next request

private Q_SLOTS:
  void timer();
  /// timer()'s work: an urgent request, else the next question.
  void tick();
};

