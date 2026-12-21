// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/modbusrelay.h"

#include <chrono>
#include <utility>

#include "device/modbus/modbus.h"

namespace
{
constexpr quint16 kNameRegister = 0x7D0;
// Eletechsup
constexpr quint16 kRelayRegister = 0x80;
constexpr quint16 kInputRegister = 0x90;
constexpr quint16 kModelRegister = 0xF7;
constexpr int     kModelBase = 1000;       ///< 1004 is the 10IOA04

qint64 now()
{
  using namespace std::chrono;   // not the time of day: that may jump
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// from TestController's descriptions of the modules, not tried on hardware
// yet; values: the relays, then the digital inputs. MA01 (RS-485)
// and MA02 (RS-232) are the same but for the line
const bool kRegistered = []
{
  DmmDecoder::addConfig({"Ebyte", "ME31-XXAX0060 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "ME31-XAAX0440 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Ebyte", "ME31-AXAX4040 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Ebyte", "ME31-AAAX2240 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "ME31-AAAX4220 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "MA01-XXCX0080 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Ebyte", "MA02-XXCX0080 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Ebyte", "MA01-AXCX4040 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Ebyte", "MA02-AXCX4040 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Ebyte", "MA01-XACX0440 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Ebyte", "MA02-XACX0440 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Ebyte", "MA01-AACX2240 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "MA02-AACX2240 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "MA01-AXCX4020 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "MA02-AXCX4020 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Ebyte", "MA01-XACX0420 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"Ebyte", "MA02-XACX0420 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"Ebyte", "MA01-AACX2220 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Ebyte", "MA02-AACX2220 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Eletechsup", "10IOA01 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"Eletechsup", "10IOA02 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"Eletechsup", "10IOA04 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Eletechsup", "10IOA08 *", "", 9600, FrameFormat::ModbusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 16});
  return true;
}();
}   // namespace

const QList<DecoderModbusRelay::Model> &DecoderModbusRelay::models()
{
  static const QList<Model> list = {
    { "ME31-XXAX0060", 6, 0, 10, 1, false },
    { "ME31-XAAX0440", 4, 0, 10, 1, false },
    { "ME31-AXAX4040", 4, 4, 10, 1, false },
    { "ME31-AAAX2240", 4, 2, 10, 1, false },
    { "ME31-AAAX4220", 2, 4, 10, 1, false },
    { "XXCX0080", 8, 0, 7, 32, false },
    { "AXCX4040", 4, 4, 7, 32, false },
    { "XACX0440", 4, 0, 7, 32, false },
    { "AACX2240", 4, 2, 7, 32, false },
    { "AXCX4020", 2, 4, 7, 32, false },
    { "XACX0420", 2, 0, 7, 32, false },
    { "AACX2220", 2, 2, 7, 32, false },
    { "10IOA01", 1, 1, 1, 1, true },
    { "10IOA02", 2, 2, 1, 1, true },
    { "10IOA04", 4, 4, 1, 1, true },
    { "10IOA08", 8, 8, 1, 1, true },
  };
  return list;
}

const DecoderModbusRelay::Model *DecoderModbusRelay::modelNamed(const QString &name)
{
  for (const Model &m : models())
    if (name.contains(QLatin1String(m.code), Qt::CaseInsensitive))
      return &m;
  return nullptr;
}

int DecoderModbusRelay::defaultAddress(const QString &model)
{
  const Model *m = modelNamed(model);
  return m ? m->address : 0;
}

DecoderModbusRelay::DecoderModbusRelay(FrameFormat::DataFormat df) : RelayDecoder(df), m_model(&models().first())
{
  m_name = "ModbusRelay";
}

void DecoderModbusRelay::setModel(const QString &model)
{
  const QMutexLocker lock(&m_mutex);
  if (const Model *m = modelNamed(model))
    m_model = m;
}

quint32 DecoderModbusRelay::moreBits() const
{
  // one of the same kind only: the others' relays are switched otherwise
  if (!m_real || m_real->registers != m_model->registers || m_real->relays <= m_model->relays)
    return 0;
  return ((1u << m_real->relays) - 1) & ~allBits();
}

int DecoderModbusRelay::relayCount() const
{
  return moreBits() ? m_real->relays : m_model->relays;
}

void DecoderModbusRelay::setAddress(int address)
{
  const QMutexLocker lock(&m_mutex);
  m_address = address;
}

QList<int> DecoderModbusRelay::outputBits() const
{
  QList<int> bits;
  for (int bit = 0; bit < m_model->relays; ++bit)
    bits << bit;
  return bits;
}

bool DecoderModbusRelay::checkFormat(const char *data, size_t idx)
{
  Q_UNUSED(data);
  Q_UNUSED(idx);
  return true;   // cut by the pause, checked by the CRC
}

void DecoderModbusRelay::queueRelay(int bit, bool on)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([bit](const Write &w) { return w.bit == bit; });
  m_writes.enqueue({ bit, on });
  if (on)
  {
    m_off &= ~(1u << bit);   // an off sent again would undo it
    m_dropped = 0;
    m_everything = false;
  }
}

void DecoderModbusRelay::queueOff(int bit, bool dropWrites)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([dropWrites, bit](const Write &w) { return dropWrites || w.bit == bit; });
  m_off |= 1u << bit;
  if (dropWrites)
    m_dropped |= 1u << bit;
  if (m_dropped == allBits())
  {
    m_dropped = 0;
    m_everything = true;
  }
  if (m_everything)
    m_off |= moreBits();
}

bool DecoderModbusRelay::waiting(int ms) const
{
  return m_asked && now() - m_asked->at < ms;
}

QByteArray DecoderModbusRelay::ask(Request r) const
{
  if (m_asked && looksLikeRelays(m_asked->asked))
    m_late = qMin(m_late + 1, 2);
  m_fresh = false;
  r.at = now();
  m_asked = r;
  return Modbus::rtuFrame(quint8(m_address > 0 ? m_address : m_model->address), r.pdu);
}

DecoderModbusRelay::Request DecoderModbusRelay::switchRequest(int bit, bool on) const
{
  m_readDue = true;
  if (on)
  {
    m_sentOn |= 1u << bit;
    m_offTold &= ~(1u << bit);
  }
  else
    m_offTold |= 1u << bit;
  return { Asked::Switch, bit, Modbus::writeCoil(quint16(bit), on) };
}

DecoderModbusRelay::Request DecoderModbusRelay::readRelays() const
{
  return { Asked::Relays, -1, m_model->registers ? Modbus::readRequest(Modbus::ReadHoldingRegisters, kRelayRegister, 1)
                                                 : Modbus::readRequest(Modbus::ReadCoils, 0, quint16(relayCount())) };
}

DecoderModbusRelay::Request DecoderModbusRelay::readInputs() const
{
  return { Asked::Inputs, -1, m_model->registers ? Modbus::readRequest(Modbus::ReadHoldingRegisters, kInputRegister, 1)
                                                 : Modbus::readRequest(Modbus::ReadDiscreteInputs, 0, quint16(m_model->inputs)) };
}

DecoderModbusRelay::Request DecoderModbusRelay::readName() const
{
  return { Asked::Name, -1, Modbus::readRequest(Modbus::ReadHoldingRegisters, m_model->registers ? kModelRegister : kNameRegister,
                                                quint16(m_model->nameRegisters)) };
}

DecoderModbusRelay::Request DecoderModbusRelay::registerRequest(quint32 on, quint32 off) const
{
  // as read, and what was sent since
  const quint32 now = (m_relays | m_sentOn) & ~m_offTold;
  m_readDue = true;
  m_sentOn |= on;
  m_offTold = (m_offTold & ~on) | off;
  return { Asked::Register, -1, Modbus::writeRegister(kRelayRegister, quint16((now & ~off) | on)), 0, on | off };
}

QByteArray DecoderModbusRelay::urgentRegister() const
{
  const quint32 off = m_off;
  if ((off != allBits() || moreBits()) && !m_everything)
  {
    // the others stay: read first how they are, unless the module does not
    // answer in time
    if (!m_relaysKnown)
      return QByteArray();   // the poll reads them
    if (!m_fresh && !m_asked)
      return ask(readRelays());
  }
  m_off = 0;
  return ask(registerRequest(0, off));
}

quint32 DecoderModbusRelay::bitsOf(const Modbus::Response &answer, int count) const
{
  if (m_model->registers)
    return Modbus::registers(answer).value(0);
  quint32 out = 0;
  const QList<bool> bits = Modbus::bits(answer, count);
  for (int k = 0; k < bits.size(); ++k)
    out |= quint32(bits[k]) << k;
  return out;
}

QString DecoderModbusRelay::otherModel() const
{
  return tr("this module is an %1: choose its model in the device's settings").arg(m_other);
}

QByteArray DecoderModbusRelay::urgentRequest() const
{
  const QMutexLocker lock(&m_mutex);
  if (!m_off)
    return QByteArray();
  // an off sent before goes again only after the read that may confirm it
  const quint32 first = m_off & ~m_offTold;
  if (!first && m_readDue)
    return QByteArray();
  // half duplex: sent into the module's answer it would be lost
  if (waiting(first ? kOvertakeMs : kAnswerMs))
    return QByteArray();
  if (m_model->registers)
    return urgentRegister();
  const quint32 wanted = m_off;
  if (!first && m_asked && m_asked->asked == Asked::Relays)
  {
    // the module does not say what became of them: it may switch all the
    // same, so each goes again, in turn at once and one by one
    m_offTold &= ~wanted;
    if (m_oneByOne)
      m_allOffTried = 0;
    m_oneByOne = !m_oneByOne;
  }
  // at once when nothing else is on or may be; not again for one that did
  // not go off by it
  const bool othersOff = m_relaysKnown && !((m_relays | m_sentOn) & ~wanted);
  if (((wanted & (wanted - 1)) && (othersOff || (wanted & allBits()) == allBits())) && !(m_allOffTried & wanted))
  {
    m_off = 0;
    m_offTold |= wanted;
    m_allOffTried = wanted;
    m_readDue = true;
    return ask({ Asked::AllOff, -1, Modbus::writeCoils(0, QList<bool>(wanted & moreBits() ? relayCount() : m_model->relays, false)), 0, wanted });
  }
  const quint32 from = first ? first : wanted;
  int bit = 0;
  while (!(from & (1u << bit)))
    ++bit;
  m_off &= ~(1u << bit);
  return ask(switchRequest(bit, false));
}

QByteArray DecoderModbusRelay::pollRequest() const
{
  const QMutexLocker lock(&m_mutex);
  if (waiting(kAnswerMs))
    return QByteArray();
  if (!m_writes.isEmpty() && m_model->registers)
  {
    if (!m_fresh)
      return ask(readRelays());
    quint32 on = 0;
    quint32 off = 0;
    for (const Write &w : std::exchange(m_writes, {}))
      (w.on ? on : off) |= 1u << w.bit;
    return ask(registerRequest(on, off));
  }
  if (!m_writes.isEmpty())
  {
    const Write w = m_writes.dequeue();
    return ask(switchRequest(w.bit, w.on));
  }
  if (m_readDue || (!m_relaysKnown && !m_readRefused))
  {
    m_readDue = false;
    return ask(readRelays());
  }
  if (!m_nameAsked)
  {
    m_nameAsked = true;   // once: a module without it goes on without
    return ask(readName());
  }
  m_inputsNext = !m_inputsNext && m_model->inputs > 0 && !m_noInputs;
  if (m_inputsNext)
    return ask(readInputs());
  return ask(readRelays());
}

void DecoderModbusRelay::connectionClosed()
{
  // a relay asked before must not switch when the module is back
  const QMutexLocker lock(&m_mutex);
  m_asked.reset();
  m_writes.clear();
  m_off = m_offTold = m_sentOn = m_allOffTried = m_dropped = 0;
  m_everything = false;
  m_moreTold = false;
  m_oneByOne = false;
  m_readDue = false;
  m_late = 0;
  m_fresh = false;
  m_nameAsked = false;
  m_readRefused = false;
  m_inputsNext = false;
  m_noInputs = false;
  m_other.clear();
  m_real = nullptr;
  m_relaysKnown = false;
  m_inputsKnown = false;
}

std::optional<DecoderModbusRelay::Request> DecoderModbusRelay::take(const Modbus::Response &answer)
{
  if (!m_asked || answer.unit != (m_address > 0 ? m_address : m_model->address))
    return std::nullopt;
  const QByteArray &pdu = m_asked->pdu;
  const bool fits = answer.function == quint8(pdu[0])
                    && (!answer.ok() || (m_asked->asked == Asked::Switch || m_asked->asked == Asked::AllOff || m_asked->asked == Asked::Register
                                           ? answer.data == pdu.mid(1, 4)   // the echo
                                           : answer.data.size() + 4 == Modbus::rtuResponseLength(pdu)));
  if (!fits)
  {
    if (answer.function == (m_model->registers ? Modbus::ReadHoldingRegisters : Modbus::ReadCoils) && m_late > 0)
      --m_late;   // the one given up
    return std::nullopt;
  }
  return std::exchange(m_asked, std::nullopt);
}

std::optional<DmmDecoder::DmmResponse> DecoderModbusRelay::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  m_repeated = false;
  const auto answer = Modbus::parseRtu(data);
  if (!answer)
    return std::nullopt;
  std::optional<Request> asked;
  {
    const QMutexLocker lock(&m_mutex);
    asked = take(*answer);
  }
  m_repeated = true;   // no reading, but no error: another's answer, a relay switched
  if (!asked)
    return std::nullopt;
  if (!answer->ok())
    return refused(*asked, *answer);
  if (const QMutexLocker lock(&m_mutex); m_late > 0 && looksLikeRelays(asked->asked))
  {
    // may be the answer to a read given up: the next one counts
    --m_late;
    m_readDue = m_readDue || asked->asked == Asked::Relays;
    m_nameAsked = m_nameAsked && asked->asked != Asked::Name;
    return std::nullopt;
  }
  switch (asked->asked)
  {
    case Asked::Relays:
      return relaysRead(*answer);
    case Asked::Inputs:
    {
      const QMutexLocker lock(&m_mutex);
      m_inputs = bitsOf(*answer, m_model->inputs);
      m_inputsKnown = true;
      break;
    }
    case Asked::Name:
      nameRead(*answer);
      break;
    case Asked::Switch:   // the next read of the relays confirms it
    case Asked::AllOff:
    case Asked::Register:
      break;
  }
  return std::nullopt;
}

std::optional<DmmDecoder::DmmResponse> DecoderModbusRelay::refused(const Request &r, const Modbus::Response &answer)
{
  QString why = Modbus::exceptionText(answer.exception);
  {
    const QMutexLocker lock(&m_mutex);
    if (!m_other.isEmpty())
      why = otherModel();
    if (r.asked == Asked::Inputs)
      m_noInputs = true;
    if (r.asked == Asked::Relays)
      m_readRefused = true;
    // not all at once then: one by one, that says which
    if (r.asked == Asked::AllOff)
    {
      m_off |= r.bits;
      m_offTold &= ~r.bits;
    }
  }
  if (r.asked == Asked::Switch)
    Q_EMIT relayRefused(r.bit, why);
  if (r.asked == Asked::Register)
    for (int bit : outputBits())
      if (r.bits & (1u << bit))
        Q_EMIT relayRefused(bit, why);
  if (r.asked != Asked::Relays)
    return std::nullopt;
  m_repeated = false;
  DmmResponse error = reading();
  error.error = why;
  return error;
}

std::optional<DmmDecoder::DmmResponse> DecoderModbusRelay::relaysRead(const Modbus::Response &answer)
{
  quint32 states = 0;
  quint32 open = 0;
  bool held = false;
  quint32 leftOn = 0;
  {
    const QMutexLocker lock(&m_mutex);
    states = bitsOf(answer, relayCount());
    m_relays = states;
    m_relaysKnown = true;
    m_fresh = true;
    m_moreTold = m_moreTold || (m_offTold & moreBits());
    m_offTold = 0;
    m_sentOn = 0;
    if (!(states & m_allOffTried))
      m_allOffTried = 0;   // it worked
    m_oneByOne = false;
    // the emergency off is not confirmed while relays the chosen model does
    // not have are on, or the module was not asked yet what it is
    held = m_everything && ((states & moreBits()) || !m_nameAsked);
    if (m_everything && !held && !(states & allBits()))
    {
      m_everything = false;
      m_off &= ~moreBits();
    }
    m_moreTold = m_moreTold && m_everything;
    if (m_moreTold)
      leftOn = states & moreBits();
    open = m_off;
    for (const Write &w : std::as_const(m_writes))
      open |= 1u << w.bit;
  }
  Q_EMIT relayStates(states, ~open, held);
  m_repeated = false;
  DmmResponse r = reading();
  if (!m_other.isEmpty())
    r.error = otherModel();
  if (leftOn)
  {
    QStringList names;
    for (int bit = 0; bit < 32; ++bit)
      if (leftOn & (1u << bit))
        names << tr("Relay %1").arg(bit + 1);
    r.error = tr("still on: %1. This module is an %2, not the model chosen").arg(names.join(QLatin1String(", ")), m_other);
  }
  return r;
}

void DecoderModbusRelay::nameRead(const Modbus::Response &answer)
{
  QString name = QString::fromLatin1(answer.data.mid(1));
  if (m_model->registers)
  {
    const int relays = Modbus::registers(answer).value(0) - kModelBase;
    name = relays > 0 && relays < 100 ? QStringLiteral("10IOA%1").arg(relays, 2, 10, QLatin1Char('0')) : QString();
  }
  if (const qsizetype end = name.indexOf(QChar(0)); end >= 0)
    name.truncate(end);
  name = name.trimmed();
  if (name.isEmpty())
    return;
  {
    const QMutexLocker lock(&m_mutex);
    if (const Model *m = modelNamed(name); m && m != m_model)
    {
      m_other = name;
      m_real = m;
      if (m_everything)
        m_off |= moreBits();   // the emergency off came before
    }
  }
  Q_EMIT identified(name);
}

DmmDecoder::DmmResponse DecoderModbusRelay::reading() const
{
  DmmResponse r;
  r.channels.clear();
  auto add = [&r](const QString &name, bool known, bool on)
  {
    DmmChannel c;
    c.id = int(r.channels.size());
    c.noValue = !known;
    c.dval = known && on ? 1 : 0;
    c.val = known ? QString::number(int(c.dval)) : QStringLiteral("--");
    c.special = QStringLiteral("DC");
    c.name = name;
    r.channels << c;
  };
  for (int k = 0; k < m_model->relays; ++k)
    add(tr("Relay %1").arg(k + 1), m_relaysKnown, (m_relays >> k) & 1);
  for (int k = 0; k < m_model->inputs; ++k)
    add(tr("Input %1").arg(k + 1), m_inputsKnown, (m_inputs >> k) & 1);
  return r;
}
