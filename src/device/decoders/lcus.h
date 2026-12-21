// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQueue>

#include <optional>

#include "device/relaydecoder.h"

/// LC Tech LCUS-1/2/4/8 relay modules (USB, a CH340 inside; many clones):
/// serial 9600 8N1, four bytes each way, the last the sum of the others:
///
/// - `A0 n 00` / `A0 n 01` relay n (from 1) off / on, no answer
/// - `A0 n 05` how is it: `A0 n 00|01` comes back
///
/// The relays are asked one after the other; a relay just switched next.
/// A reading comes when all were asked. A module that never answers the
/// question (the oldest ones only take commands) shows as "no data".
class DecoderLcus : public RelayDecoder
{
  Q_OBJECT
public:
  explicit DecoderLcus(FrameFormat::DataFormat df) : RelayDecoder(df) { m_name = "LcusRelay"; }

  size_t getPacketLength() override { return kLength; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int  pollInterval() const override { return 60; }
  int  answerWaitMs() const override { return 240; }
  int  followUpMs() const override;
  QByteArray followUp() const override;
  void setModel(const QString &model) override;
  QByteArray urgentRequest() const override;
  void connectionClosed() override;

  QList<int> outputBits() const override;
  void queueRelay(int bit, bool on) override;
  void queueOff(int bit, bool dropWrites) override;

  enum Command : quint8 { Off = 0x00, On = 0x01, Ask = 0x05 };
  /// The four bytes of @p command to output @p bit (from 0).
  static QByteArray request(int bit, Command command);

private:
  static constexpr int kLength = 4;
  struct Write
  {
    int  bit;
    bool on;
  };
  QByteArray askOf(int bit) const;
  /// @p bit was switched: what was asked before says nothing of it any more.
  void switched(int bit) const;

  int m_relays = 2;
  quint32 m_states = 0;               ///< as answered
  quint32 m_known = 0;                ///< answered at all
  mutable QMutex m_mutex;
  mutable QQueue<Write> m_writes;
  mutable quint32 m_off = 0;          ///< to go off at once
  mutable quint32 m_first = 0;        ///< switched, to be asked next
  mutable quint32 m_stale = 0;        ///< switched while its answer was on the way
  mutable int m_asked = -1;           ///< the output asked, its answer to come
  mutable int m_follow = -1;          ///< just switched: followUp() asks it
  mutable int m_next = 0;             ///< asked in turn
};
