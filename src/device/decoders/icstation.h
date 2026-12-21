// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>

#include <optional>

#include "device/relaydecoder.h"

/// The USB relay modules of ICStation (ICSE012A, ICSE013A, ICSE014A),
/// serial 9600 8N1 (libsigrok icstation-usbrelay).
///
/// - `50` who are you: one byte (AB, AD, AC) - only after power-on
/// - `51` start: from here on every byte is the state of all relays, one
///   bit each, 0 = on; the module answers nothing and there is no way back
///
/// Hence what this decoder does differently from the others:
///
/// - **No read back:** readsBack() is false; the state told is the one sent.
/// - **Nothing sent on connecting:** the state is not known until the first
///   command, and a `50` or `51` to a module that runs already would switch
///   relays. Only the user knows whether it was powered on since: a relay
///   goes on only after start().
/// - **start(true)** asks `50` first; no answer means the module runs
///   already, and the state goes at once.
/// - **Off always goes:** a module not started yet has all relays off, one
///   that runs obeys.
/// - The first command sets all relays, the others off.
class DecoderIcstation : public RelayDecoder
{
  Q_OBJECT
public:
  explicit DecoderIcstation(FrameFormat::DataFormat df);

  size_t getPacketLength() override { return 1; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int  pollInterval() const override { return 250; }
  QByteArray urgentRequest() const override;
  QByteArray ownFrame() const override;
  void setModel(const QString &model) override;
  void connectionClosed() override;

  QList<int> outputBits() const override;
  void queueRelay(int bit, bool on) override;
  void queueOff(int bit, bool dropWrites) override;
  bool readsBack() const override { return false; }
  bool needsStart() const override;
  void start(bool poweredOn) override;

private:
  struct Model
  {
    const char *name;
    quint8      id;
    int         relays;
  };
  static const QList<Model> &models();
  enum class Step { Unknown, AskId, AwaitId, SendStart, Running };
  /// The byte that sets all relays as wanted, taken as sent.
  QByteArray stateByte() const;

  Model m_model;
  mutable QMutex m_mutex;
  mutable Step   m_step = Step::Unknown;
  quint8         m_want = 0;               ///< one bit per relay, 1 = on
  mutable bool   m_changed = false;        ///< m_want to be sent
  mutable bool   m_urgent = false;         ///< ... at once
  mutable std::optional<quint8> m_sent;    ///< none: not known
};
