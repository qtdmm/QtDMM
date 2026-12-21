// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QMutex>
#include <QQueue>

#include <optional>

#include "device/relaydecoder.h"

namespace Modbus
{
struct Response;
}

/// Relay modules that speak Modbus: Ebyte ME31 (RS-485, some on the network
/// too) and MA01/MA02 (RS-485/RS-232), Eletechsup 10IOA01/02/04/08 (RS-485),
/// docs/protocols/spec/modbus_relay.yaml.
///
/// Ebyte:
/// - the relays are the coils from 0: read with FC 01, one switched with
///   FC 05, all off with FC 15
/// - the digital inputs are the discrete inputs from 0 (FC 02)
/// - the model as text in the holding registers from 0x7D0
///
/// Eletechsup: one holding register each (FC 03), a bit per relay (0x80) or
/// input (0x90), the model's number in 0xF7. A write (FC 06) sets all relays,
/// so they are read right before it, and bits beyond the model's stay.
///
/// RTU frames; ModbusTcpDevice turns them into TCP frames. The line is half
/// duplex, so one question is open at a time; an off waits for its answer,
/// but not long (kOvertakeMs). What was given up may still be answered: the
/// next read of the relays then confirms nothing. Without any answers the offs
/// still go round all relays: the module may only be unable to answer.
///
/// All relays off means the module's: when it says it is a model with more
/// than the chosen one, those go off too and must be read back off.
class DecoderModbusRelay : public RelayDecoder
{
  Q_OBJECT
public:
  /// A module: the model code in its name, its relays and digital inputs,
  /// the registers of its name, the address it is sold with.
  struct Model
  {
    const char *code;
    int relays;
    int inputs;
    int nameRegisters;
    int address;
    bool registers;   ///< relays and inputs as bits of a register (Eletechsup)
  };
  static const QList<Model> &models();
  /// The model whose code is in @p name ("Ebyte ME31-XXAX0060 *"); nullptr when none.
  static const Model *modelNamed(const QString &name);
  /// The Modbus address @p model is sold with; 0 when it has none to choose.
  static int defaultAddress(const QString &model);

  explicit DecoderModbusRelay(FrameFormat::DataFormat df);

  size_t getPacketLength() override { return 0; }
  int  frameGapMs() const override { return 30; }
  bool checkFormat(const char *data, size_t idx) override;
  std::optional<DmmResponse> decode(const QByteArray &data, int id) override;
  QByteArray pollRequest() const override;
  int  pollInterval() const override { return 100; }
  int  answerWaitMs() const override { return kAnswerMs; }
  void setModel(const QString &model) override;
  QByteArray urgentRequest() const override;
  void connectionClosed() override;

  /// The module's Modbus address, 1 to 247; 0: the one it is sold with.
  void setAddress(int address);

  QList<int> outputBits() const override;
  void queueRelay(int bit, bool on) override;
  /// Several offs waiting go as one command when no other relay is on.
  void queueOff(int bit, bool dropWrites) override;

  static constexpr int kAnswerMs = 1000;     ///< how long an answer may take
  static constexpr int kOvertakeMs = 150;    ///< after which an off no longer waits for it

private:
  enum class Asked { Relays, Inputs, Name, Switch, AllOff, Register };
  struct Request
  {
    Asked      asked = Asked::Relays;
    int        bit = -1;      ///< Switch: the relay
    QByteArray pdu;
    qint64     at = 0;        ///< ms when sent
    quint32    bits = 0;      ///< AllOff, Register: the relays switched
  };
  struct Write
  {
    int  bit;
    bool on;
  };
  quint32 allBits() const { return (1u << m_model->relays) - 1; }
  /// The relays the module has beyond the chosen model's, by the name it gave.
  quint32 moreBits() const;
  /// The relays read: the module's, when it has more than the chosen model.
  int relayCount() const;
  /// Whether the open question still has time to be answered, @p ms at most.
  bool waiting(int ms) const;
  /// Sends @p r in place of one still open. Returns its frame.
  QByteArray ask(Request r) const;
  Request switchRequest(int bit, bool on) const;
  Request readRelays() const;
  Request readInputs() const;
  Request readName() const;
  /// The write of all relays: @p on and @p off changed, the others as they are.
  Request registerRequest(quint32 on, quint32 off) const;
  /// urgentRequest() of a module with registers.
  QByteArray urgentRegister() const;
  /// Whether the answer to @p asked could be taken for one to the relays.
  bool looksLikeRelays(Asked asked) const { return asked == Asked::Relays || (m_model->registers && (asked == Asked::Inputs || asked == Asked::Name)); }
  /// The @p count bits of @p answer, or the register it holds.
  quint32 bitsOf(const Modbus::Response &answer, int count) const;
  QString otherModel() const;
  /// The answer to the open question, or nothing when @p answer is another's.
  std::optional<Request> take(const Modbus::Response &answer);
  /// An error answer to @p r.
  std::optional<DmmResponse> refused(const Request &r, const Modbus::Response &answer);
  std::optional<DmmResponse> relaysRead(const Modbus::Response &answer);
  void nameRead(const Modbus::Response &answer);
  DmmResponse reading() const;

  const Model *m_model;
  mutable QMutex m_mutex;
  int m_address = 0;
  mutable std::optional<Request> m_asked;   ///< sent, not answered yet
  mutable QQueue<Write> m_writes;
  mutable quint32 m_off = 0;         ///< to go off at once
  mutable quint32 m_offTold = 0;     ///< sent off, the relays not read since
  mutable quint32 m_sentOn = 0;      ///< sent on, the relays not read since
  mutable quint32 m_allOffTried = 0; ///< FC 15 sent for these, until read back off
  mutable bool m_oneByOne = false;   ///< no answers: this round one by one, the next with FC 15
  quint32 m_dropped = 0;             ///< asked off by an "all off"
  bool    m_everything = false;      ///< that was every relay: moreBits() go off too
  bool    m_moreTold = false;        ///< they were sent off: one read as on is stuck
  mutable bool m_readDue = false;    ///< something was switched: the relays are read next
  mutable int  m_late = 0;           ///< reads given up whose answers may still come (looksLikeRelays())
  mutable bool m_nameAsked = false;
  bool    m_readRefused = false;     ///< not the relays of this model: who is it?
  mutable bool m_inputsNext = false;
  bool    m_noInputs = false;        ///< the module refused to read them
  QString m_other;                   ///< it says it is this model, not the one chosen
  const Model *m_real = nullptr;     ///< that one
  quint32 m_relays = 0;              ///< as read, also bits the model does not have
  mutable bool m_fresh = false;      ///< read just now, nothing sent since
  bool    m_relaysKnown = false;
  quint32 m_inputs = 0;
  bool    m_inputsKnown = false;
};
