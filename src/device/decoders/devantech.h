// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QMutex>
#include <QQueue>

#include "device/dmmdecoder.h"

/// Devantech ETH/WIFI relay cards (ETH002, ETH008, ETH484, ETH8020,
/// WIFI002/008/484/8020, ETH1610): a binary protocol over TCP, port 17494
/// (Devantech's ETH008 technical page; libsigrok devantech-eth008 for the
/// other models; docs/protocols/spec/devantech_eth.yaml).
///
/// Every request is one packet and every answer comes in one, without a
/// frame around it. Frames are cut by the pause after them and read, by
/// the length each answer has, as the answers to what was asked, in turn
/// (an off sent while an answer is awaited, two answers in one frame); a
/// frame that does not fit, or questions older than a second, start anew:
///
/// - `10` module info: id (19 ETH008 ...), hardware, firmware version
/// - `7A` unlock time: 255 no password, 0 locked, else seconds left;
///   `79 <password>` logs in (1 ok, 2 wrong), again every 20 s
/// - `20 n 00` / `21 n 00` relay n on / off for good: 0 done, 1 failed
/// - `24` the outputs, one bit each (1 to 3 bytes, little endian)
/// - `25` the digital inputs (2 or 4 bytes, big endian), `32 n` analog
///   input n (2 bytes, big endian, raw: full scale differs by model)
///
/// The poll asks the outputs, then the inputs in turn; a relay request goes
/// first (queueRelay()), an off before everything (queueOff()). Values:
/// each output 1 or 0, then the digital and the analog inputs. What a relay
/// is doing comes with relayStates() after each read of the outputs; a
/// relay the card refused comes with relayRefused().
class DecoderDevantech : public DmmDecoder
{
  Q_OBJECT
public:
  static constexpr quint16 kPort = 17494;
  /// A card: its id in the module info, outputs and inputs (libsigrok api.c).
  struct Model
  {
    int         id;
    const char *name;
    int         outputs;        ///< output bits, those missing included
    int         digitalInputs;
    int         analogInputs;
    int         outputBytes;    ///< of the answer to 0x24
    int         inputBytes;     ///< of the answer to 0x25
    quint32     missing;        ///< output bits the card does not have
    /// The output bits it has, from bit 0 (ETH484: 1-4, 9-16).
    QList<int>  outputBits() const;
  };
  static const QList<Model> &models();
  /// The model of @p name ("Devantech ETH008 *" or "ETH008"); nullptr when none.
  static const Model *modelNamed(const QString &name);
  static const Model *modelOf(int id);

  explicit DecoderDevantech(FrameFormat::DataFormat df);

  size_t getPacketLength() override { return 1; }
  int  frameGapMs() const override { return 30; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int  pollInterval() const override { return 250; }
  void setModel(const QString &model) override;
  QByteArray urgentRequest() const override;
  void connectionClosed() override;
  /// An answer belongs to the oldest question open: over TCP it may come
  /// late, never out of turn. One still missing after kGiveUpMs, or bytes
  /// that fit no question: only a new connection makes sure.
  bool outOfStep() const override;
  static constexpr int kGiveUpMs = 5000;

  /// The password the card asks for (its TCP/IP password), empty: none.
  void setPassword(const QString &password);
  /// Output bit @p bit on or off, before the next poll; a newer request
  /// for the same bit replaces one not sent yet.
  void queueRelay(int bit, bool on);
  /// Output bit @p bit off at once, also while an answer is awaited;
  /// @p dropWrites: the requests still queued go. Several offs waiting go
  /// as one command when no other output is on.
  void queueOff(int bit, bool dropWrites);

  /// The request that switches output @p bit (from 0).
  static QByteArray relayRequest(int bit, bool on);
  /// The request that switches every output of @p model off.
  static QByteArray allOffRequest(const Model &model);

Q_SIGNALS:
  /// After each read of the outputs: one bit per output.
  void relayStates(quint32 bits);
  /// The card refused to switch output @p bit.
  void relayRefused(int bit, const QString &why);
  /// The module info: the card's id (Model::id), hardware and firmware.
  void identified(int id, int hardware, int firmware);

private:
  enum class Asked { None, Info, Unlock, Login, Relay, Outputs, Inputs, Analog };
  struct Request
  {
    Asked      asked = Asked::None;
    int        bit = -1;      ///< Relay: the output; Analog: the input, from 0
    QByteArray bytes;
    qint64     at = 0;        ///< ms when sent
    quint32    bits = 0;      ///< Relay, bit -1: all off, these outputs asked for
  };
  Request next() const;
  /// The offs waiting as one request for all outputs; none when another
  /// output is on or may be, or when that was tried without success.
  std::optional<Request> allOffAtOnce() const;
  /// Sends @p r: what the answers are read as. Returns its bytes.
  QByteArray ask(Request r) const;
  /// The bytes of the answer to @p asked.
  int answerLength(Asked asked) const;
  /// One answer @p data to @p r; true when it was the outputs.
  bool take(const Request &r, const QByteArray &data);
  DmmResponse reading() const;

  const Model *m_model = nullptr;
  mutable QMutex m_mutex;
  QString m_password;
  mutable QQueue<Request> m_writes;
  mutable QQueue<Request> m_urgent;
  mutable QHash<int, qint64> m_offSent;   ///< output bit: ms its last off went
  mutable quint32 m_allOffTried = 0;      ///< outputs all off was sent for, until read back off
  mutable quint32 m_sentOn = 0;           ///< outputs sent on, not read since
  mutable bool m_readDue = false;      ///< an off went: the outputs are read next
  mutable QQueue<Request> m_asked;    ///< sent, not answered yet, oldest first
  bool m_unfit = false;               ///< an answer that fits no question: outOfStep()
  mutable bool m_identified = false;  ///< 0x10 answered since the connection
  mutable bool m_unlockKnown = false; ///< 0x7A answered
  mutable bool m_locked = false;      ///< a password is needed
  mutable bool m_refused = false;     ///< the password was wrong
  mutable qint64 m_loginAt = -1;      ///< ms of the last login, -1 none
  mutable int  m_turn = 0;            ///< what the poll asks besides the outputs
  // the latest of each, for the reading
  quint32 m_outputs = 0;
  bool    m_outputsKnown = false;
  quint32 m_inputs = 0;
  QList<int> m_analog;
};
