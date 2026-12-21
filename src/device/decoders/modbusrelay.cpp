// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/modbusrelay.h"

#include <chrono>
#include <utility>

#include "device/modbus/modbus.h"

namespace
{
constexpr quint16 kNameRegister = 0x7D0;

qint64 now()
{
  using namespace std::chrono;   // not the time of day: that may jump
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// from TestController's descriptions of the Ebyte modules, not tried on
// hardware yet; values: the relays, then the digital inputs. MA01 (RS-485)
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
  return true;
}();
}   // namespace

const QList<DecoderModbusRelay::Model> &DecoderModbusRelay::models()
{
  static const QList<Model> list = {
    { "ME31-XXAX0060", 6, 0, 10, 1 },
    { "ME31-XAAX0440", 4, 0, 10, 1 },
    { "ME31-AXAX4040", 4, 4, 10, 1 },
    { "ME31-AAAX2240", 4, 2, 10, 1 },
    { "ME31-AAAX4220", 2, 4, 10, 1 },
    { "XXCX0080", 8, 0, 7, 32 },
    { "AXCX4040", 4, 4, 7, 32 },
    { "XACX0440", 4, 0, 7, 32 },
    { "AACX2240", 4, 2, 7, 32 },
    { "AXCX4020", 2, 4, 7, 32 },
    { "XACX0420", 2, 0, 7, 32 },
    { "AACX2220", 2, 2, 7, 32 },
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
}

void DecoderModbusRelay::queueOff(int bit, bool dropWrites)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([dropWrites, bit](const Write &w) { return dropWrites || w.bit == bit; });
  m_off |= 1u << bit;
}

bool DecoderModbusRelay::waiting(int ms) const
{
  return m_asked && now() - m_asked->at < ms;
}

QByteArray DecoderModbusRelay::ask(Request r) const
{
  if (m_asked && m_asked->asked == Asked::Relays)
    m_late = qMin(m_late + 1, 2);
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
  return { Asked::Relays, -1, Modbus::readRequest(Modbus::ReadCoils, 0, quint16(m_model->relays)) };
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
  const quint32 wanted = m_off;
  // at once when nothing else is on or may be; not again for one that did
  // not go off by it
  const bool othersOff = m_relaysKnown && !((m_relays | m_sentOn) & ~wanted);
  if (((wanted & (wanted - 1)) && (othersOff || wanted == allBits())) && !(m_allOffTried & wanted))
  {
    m_off = 0;
    m_offTold |= wanted;
    m_allOffTried = wanted;
    m_readDue = true;
    return ask({ Asked::AllOff, -1, Modbus::writeCoils(0, QList<bool>(m_model->relays, false)), 0, wanted });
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
    return ask({ Asked::Name, -1, Modbus::readRequest(Modbus::ReadHoldingRegisters, kNameRegister, quint16(m_model->nameRegisters)) });
  }
  m_inputsNext = !m_inputsNext && m_model->inputs > 0 && !m_noInputs;
  if (m_inputsNext)
    return ask({ Asked::Inputs, -1, Modbus::readRequest(Modbus::ReadDiscreteInputs, 0, quint16(m_model->inputs)) });
  return ask(readRelays());
}

void DecoderModbusRelay::connectionClosed()
{
  // a relay asked before must not switch when the module is back
  const QMutexLocker lock(&m_mutex);
  m_asked.reset();
  m_writes.clear();
  m_off = m_offTold = m_sentOn = m_allOffTried = 0;
  m_readDue = false;
  m_late = 0;
  m_nameAsked = false;
  m_readRefused = false;
  m_inputsNext = false;
  m_noInputs = false;
  m_other.clear();
  m_relaysKnown = false;
  m_inputsKnown = false;
}

std::optional<DecoderModbusRelay::Request> DecoderModbusRelay::take(const Modbus::Response &answer)
{
  if (!m_asked || answer.unit != (m_address > 0 ? m_address : m_model->address))
    return std::nullopt;
  const QByteArray &pdu = m_asked->pdu;
  const bool fits = answer.function == quint8(pdu[0])
                    && (!answer.ok() || (m_asked->asked == Asked::Switch || m_asked->asked == Asked::AllOff
                                           ? answer.data == pdu.mid(1, 4)   // the echo
                                           : answer.data.size() + 4 == Modbus::rtuResponseLength(pdu)));
  if (!fits)
  {
    if (answer.function == Modbus::ReadCoils && m_late > 0)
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
  switch (asked->asked)
  {
    case Asked::Relays:
      return relaysRead(*answer);
    case Asked::Inputs:
    {
      const QMutexLocker lock(&m_mutex);
      const QList<bool> bits = Modbus::bits(*answer, m_model->inputs);
      m_inputs = 0;
      for (int k = 0; k < bits.size(); ++k)
        m_inputs |= quint32(bits[k]) << k;
      m_inputsKnown = true;
      break;
    }
    case Asked::Name:
      nameRead(*answer);
      break;
    case Asked::Switch:   // the next read of the relays confirms it
    case Asked::AllOff:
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
      why = tr("this module is an %1: choose its model in the device's settings").arg(m_other);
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
  {
    const QMutexLocker lock(&m_mutex);
    if (m_late > 0)
    {
      // may be the answer to a read given up: the next one counts
      --m_late;
      m_readDue = true;
      return std::nullopt;
    }
    const QList<bool> bits = Modbus::bits(answer, m_model->relays);
    for (int k = 0; k < bits.size(); ++k)
      states |= quint32(bits[k]) << k;
    m_relays = states;
    m_relaysKnown = true;
    m_offTold = 0;
    m_sentOn = 0;
    if (!(states & m_allOffTried))
      m_allOffTried = 0;   // it worked
    open = m_off;
    for (const Write &w : std::as_const(m_writes))
      open |= 1u << w.bit;
  }
  Q_EMIT relayStates(states, ~open);
  m_repeated = false;
  return reading();
}

void DecoderModbusRelay::nameRead(const Modbus::Response &answer)
{
  QString name = QString::fromLatin1(answer.data.mid(1));
  if (const qsizetype end = name.indexOf(QChar(0)); end >= 0)
    name.truncate(end);
  name = name.trimmed();
  if (name.isEmpty())
    return;
  {
    const QMutexLocker lock(&m_mutex);
    if (const Model *m = modelNamed(name); m && m != m_model)
      m_other = name;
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
