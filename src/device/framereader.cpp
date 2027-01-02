//======================================================================
// File:		readerthread.cpp
// Author:	Matthias Toussaint
// Created:	Sat Apr 14 12:44:00 CEST 2001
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

#include <QtGui>
#include <QtWidgets>
#include <QtSerialPort>

#include <stdio.h>

#include "device/framereader.h"
#include "core/sampletypes.h"
#include "device/transports/buffereddevice.h"



FrameReader::FrameReader(QObject *receiver) :
  QObject(receiver),
  m_readValue(false),
  m_format(FrameFormat::Invalid),
  m_length(0),
  m_sendRequest(true),
  m_id(0),
  m_framesPerReading(1),
  m_decoder(nullptr)
{
  m_port = nullptr;
  m_followTimer = new QTimer(this);
  m_followTimer->setSingleShot(true);
  m_followTimer->setTimerType(Qt::PreciseTimer);
  connect(m_followTimer, &QTimer::timeout, this, &FrameReader::sendFollowUp);
}


void FrameReader::setHandle(QIODevice *handle)
{
  // Drop the previous port's connections first: without this they pile up on
  // every reconnect (socketNotifierSLOT would run once per connect), and a
  // still-open old port could fire readyRead after m_port was set to null.
  if (m_port)
    disconnect(m_port, nullptr, this, nullptr);

  m_port = handle;
  m_followTimer->stop();

  m_readValue = false;
  m_sendRequest = true;
  m_lateFrame = {};
  m_ticksLeft = 0;
  m_gapFrame.clear();
  if (m_gapTimer)
    m_gapTimer->stop();

  if (m_port)
  {
    connect(m_port, &QIODevice::readyRead, this, &FrameReader::socketNotifierSLOT);
    connect(m_port, &QIODevice::aboutToClose, this, &FrameReader::socketClose);
  }
}


void FrameReader::setDecoder(std::shared_ptr<DmmDecoder> decoder)
{
  m_decoder = decoder;
  m_followTimer->stop();
  m_lateFrame = {};
  if (m_pollTimer)
    m_pollTimer->setInterval(pollInterval() / ticksPerRequest());
  m_ticksLeft = 0;
  m_gapFrame.clear();
  if (m_gapTimer)
    m_gapTimer->stop();
}

void FrameReader::socketClose()
{
  m_followTimer->stop();
  m_lateFrame = {};
  m_id = 0;
  m_gapFrame.clear();
  if (m_gapTimer)
    m_gapTimer->stop();
}

void FrameReader::readByGap()
{
  const QByteArray bytes = m_port->readAll();
  if (bytes.isEmpty())
    return;
  if (!m_gapTimer)
  {
    m_gapTimer = new QTimer(this);
    m_gapTimer->setSingleShot(true);
    connect(m_gapTimer, &QTimer::timeout, this, &FrameReader::emitGapFrame);
  }
  for (const char byte : bytes)
  {
    if (m_gapFrame.isEmpty())
    {
      // the time of the frame's first byte: the pause only ends it
      m_gapT = Sample::now();
      m_gapWall = QDateTime::currentMSecsSinceEpoch();
    }
    m_gapFrame.append(byte);
    if (m_gapFrame.size() >= kMaxGapFrame)
      emitGapFrame();
  }
  if (m_gapFrame.isEmpty())
    m_gapTimer->stop();
  else
    m_gapTimer->start(m_decoder->frameGapMs());
}

void FrameReader::emitGapFrame()
{
  if (m_gapFrame.isEmpty())
    return;
  const QByteArray frame = m_gapFrame;
  m_gapFrame.clear();
  m_sendRequest = true;
  Q_EMIT readEvent(frame, m_id, m_gapT, m_gapWall);
  m_id = (m_id + 1) % m_framesPerReading;
}

void FrameReader::start()
{
  m_pollTimer = new QTimer(this);
  connect(m_pollTimer, &QTimer::timeout, this, &FrameReader::timer);
  m_pollTimer->start(pollInterval() / ticksPerRequest());
}

int FrameReader::pollInterval() const
{
  return m_decoder ? qMax(50, m_decoder->pollInterval()) : 1000;
}

int FrameReader::ticksPerRequest() const
{
  return (pollInterval() + 999) / 1000;
}

void FrameReader::timer()
{
  tick();
  if (!m_decoder || !m_port || !m_port->isOpen())
    return;
  if (const QByteArray own = m_decoder->ownFrame(); !own.isEmpty())
  {
    m_sendRequest = true;   // nothing to wait for
    emitFrame(own, Sample::now(), QDateTime::currentMSecsSinceEpoch());
  }
}

void FrameReader::tick()
{
  // an output off goes before all else, whatever answer is awaited; the
  // next question a tick later, some supplies need the time
  if (m_decoder && m_port && m_port->isOpen())
    if (const QByteArray urgent = m_decoder->urgentRequest(); !urgent.isEmpty())
    {
      m_port->write(urgent);
      return;
    }
  // a command settles: its question comes next, on its own timer
  if (!m_readValue || m_followTimer->isActive())
    return;
  // slower than once a second: at its own pace, not on MeterConnection's second
  if (const int ticks = ticksPerRequest(); ticks > 1)
  {
    if (--m_ticksLeft > 0 && !m_decoder->requestWaits())
      return;
    m_ticksLeft = ticks;
    m_sendRequest = true;
    sendReadRequest();
    return;
  }
  // a meter polled faster than once a second is asked again as soon as it
  // has answered (m_sendRequest). A request without a frame for an answer
  // (Keysight's CONF?) or a lost one: asked again after two ticks, or as
  // long as the decoder waits for an answer
  const bool fast = pollInterval() < 1000;
  if (fast && !m_sendRequest)
  {
    ++m_waitTicks;
    if (answerOverdue())
    {
      releaseLate();
      m_sendRequest = true;
    }
  }
  sendReadRequest();
  if (!fast)
    m_readValue = false;
}

void FrameReader::startRead()
{
  m_readValue = true;
  // polled faster, timer() knows how long an answer may take: asked here, the
  // next question would go while one is still on its way
  if (pollInterval() >= 1000)
    m_sendRequest = true;
}

bool FrameReader::answerOverdue() const
{
  // a frame kept (keepLate()): the one behind it comes as long after it as its
  // question went after the one before - the wait, a tick DecoderScpi skips
  // before it asks again, and what the ticks round up
  const int behind = m_lateFrame.count > 0 ? kLateTicks * pollInterval() : 0;
  return m_waitTicks >= 2 && m_waitTicks * pollInterval() >= m_decoder->answerWaitMs() + behind;
}

void FrameReader::emitFrame(const QByteArray &frame, qint64 t, qint64 wall)
{
  Q_EMIT readEvent(frame, m_id, t, wall);
  m_id = (m_id + 1) % m_framesPerReading;
}

bool FrameReader::keepLate(const QByteArray &frame, qint64 t, qint64 wall)
{
  // the port knows which question it answers: nothing to wait for
  if (const auto *device = dynamic_cast<const BufferedDevice *>(m_port); device && device->pairsAnswers())
    return false;
  const int late = m_decoder->lateAnswers();
  if (late <= 0 || pollInterval() >= 1000 || m_lateFrame.count >= late)
  {
    m_lateFrame = {};   // the ones before answered questions given up
    return false;
  }
  m_lateFrame = { frame, t, wall, m_lateFrame.count + 1 };
  m_sendRequest = false;
  m_waitTicks = 0;
  return true;
}

void FrameReader::releaseLate()
{
  // none came after it: it answers the last question
  if (const LateFrame frame = std::exchange(m_lateFrame, {}); frame.count > 0)
    emitFrame(frame.data, frame.t, frame.wall);
}


void FrameReader::socketNotifierSLOT()
{
  if (m_decoder != nullptr && m_decoder->frameGapMs() > 0)
  {
    readByGap();
    return;
  }

  int r;
  char byte;

  const int64_t packetLength = (m_decoder == nullptr) ? 0 : m_decoder->getPacketLength();
  // the time of this readyRead(), not of the adaption: frames read together
  // share it, and the event loop may have held the bytes before
  const qint64 t = Sample::now();
  const qint64 wall = QDateTime::currentMSecsSinceEpoch();

  while ((r = m_port->read( &byte, 1)) > 0)
  {
    m_fifo[m_length] = byte;

    if (m_decoder != nullptr && m_decoder->checkFormat(m_fifo,m_length))
    {
      // A fixed-length protocol takes the last packetLength bytes; a
      // variable-length one (packetLength 0, the Fluke QM lines) everything
      // since the previous frame - m_length restarts at 0 after each frame,
      // so the frame begins at index 0.
      const int64_t bytesToRead = packetLength > 0 ? packetLength : m_length + 1;
      m_length = (m_length - bytesToRead + 1 + FIFO_LENGTH) % FIFO_LENGTH;

      for (int i = 0; i < bytesToRead; ++i)
      {
        m_buffer[i] = m_fifo[m_length];
        m_length = (m_length + 1) % FIFO_LENGTH;
      }

      m_sendRequest = true;
      m_length = 0;

      if (const QByteArray frame(m_buffer, bytesToRead); !keepLate(frame, t, wall))
        emitFrame(frame, t, wall);

      if (m_port->bytesAvailable() < bytesToRead) {
        break;
      }
    }
    else if (packetLength == 0 && m_length + 1 >= FIFO_LENGTH)
      m_length = 0;   // no terminator within the buffer: not a frame, start over
    else
      m_length = (m_length + 1) % FIFO_LENGTH;
  }
  // an empty read is nothing to report here: MeterConnection's watchdog turns silence
  // into Timeout, the port devices report their own loss
}

void FrameReader::sendReadRequest()
{
  // asked only when it is sent: a decoder may count its requests
  if (m_decoder == nullptr || !m_sendRequest)
    return;
  const QByteArray request = m_decoder->pollRequest();
  if (request.isEmpty())
    return;
  m_port->write(request);
  m_sendRequest = false;
  m_waitTicks = 0;
  if (const int settle = m_decoder->followUpMs(); settle > 0)
    m_followTimer->start(settle);
}

void FrameReader::sendFollowUp()
{
  if (!m_decoder || !m_port || !m_port->isOpen())
    return;
  m_port->write(m_decoder->followUp());
  // the ticks count from the question, not from its command
  m_sendRequest = false;
  m_waitTicks = 0;
}
