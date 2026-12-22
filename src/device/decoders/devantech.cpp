// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/devantech.h"

#include <algorithm>
#include <chrono>
#include <functional>

#include "core/sampletypes.h"

namespace
{
// the models (libsigrok devantech-eth008 api.c), not tried on hardware yet;
// values: the outputs, then the inputs, at most kMaxValues
const bool kRegistered = []
{
  DmmDecoder::addConfig({"Devantech", "ETH002 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"Devantech", "ETH008 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Devantech", "ETH484 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 16});
  DmmDecoder::addConfig({"Devantech", "ETH8020 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 16});
  DmmDecoder::addConfig({"Devantech", "ETH1610 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 16});
  DmmDecoder::addConfig({"Devantech", "WIFI002 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"Devantech", "WIFI008 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  DmmDecoder::addConfig({"Devantech", "WIFI484 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 16});
  DmmDecoder::addConfig({"Devantech", "WIFI8020 *", "", 0, FrameFormat::DevantechEth, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 16});
  return true;
}();

enum Command : quint8
{
  ModuleInfo = 0x10,
  Active = 0x20,
  Inactive = 0x21,
  SetOutputs = 0x23,
  GetOutputs = 0x24,
  GetInputs = 0x25,
  AnalogInput = 0x32,
  Password = 0x79,
  UnlockTime = 0x7A,
};
constexpr int kNoPassword = 255;
constexpr qint64 kLoginEveryMs = 20000;   ///< the card locks again after 30 s idle
constexpr qint64 kLateMs = 500;           ///< an answer later than this: nothing else is asked
constexpr qint64 kOffAgainMs = 1000;      ///< an off sent: not again before its read

qint64 now()
{
  using namespace std::chrono;   // not the time of day: that may jump
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
}   // namespace

QList<int> DecoderDevantech::Model::outputBits() const
{
  QList<int> bits;
  for (int b = 0; b < outputs; ++b)
    if (!(missing & (1u << b)))
      bits << b;
  return bits;
}

const QList<DecoderDevantech::Model> &DecoderDevantech::models()
{
  static const QList<Model> list = {
    { 18, "ETH002", 2, 0, 0, 1, 0, 0 },
    { 19, "ETH008", 8, 0, 0, 1, 0, 0 },
    { 20, "ETH484", 16, 8, 4, 2, 2, 0x00f0 },
    { 21, "ETH8020", 20, 8, 8, 3, 4, 0 },
    { 22, "WIFI484", 16, 8, 4, 2, 2, 0x00f0 },
    { 24, "WIFI8020", 20, 8, 8, 3, 4, 0 },
    { 26, "WIFI002", 2, 0, 0, 1, 0, 0 },
    { 28, "WIFI008", 8, 0, 0, 1, 0, 0 },
    { 52, "ETH1610", 10, 16, 16, 2, 2, 0 },
  };
  return list;
}

const DecoderDevantech::Model *DecoderDevantech::modelNamed(const QString &name)
{
  // "Devantech ETH008 *", "ETH008 *" or "ETH008"
  QString n = name.trimmed();
  if (n.endsWith(QLatin1String(" *")))
    n.chop(2);
  n = n.section(' ', -1);
  for (const Model &m : models())
    if (n.compare(QLatin1String(m.name), Qt::CaseInsensitive) == 0)
      return &m;
  return nullptr;
}

const DecoderDevantech::Model *DecoderDevantech::modelOf(int id)
{
  for (const Model &m : models())
    if (m.id == id)
      return &m;
  return nullptr;
}

DecoderDevantech::DecoderDevantech(FrameFormat::DataFormat df) : RelayDecoder(df)
{
  setModel(QString());
}

void DecoderDevantech::setModel(const QString &model)
{
  const Model *m = modelNamed(model);
  QMutexLocker lock(&m_mutex);
  m_model = m ? m : modelOf(19);   // the ETH008 when not told
  m_chosen = m_model;
  m_analog = QList<int>(m_model->analogInputs, -1);
}

void DecoderDevantech::setPassword(const QString &password)
{
  QMutexLocker lock(&m_mutex);
  m_password = password;
  m_refused = false;
}

bool DecoderDevantech::checkFormat(const char *data, size_t idx)
{
  Q_UNUSED(data);
  Q_UNUSED(idx);
  return true;   // cut by the pause, any bytes
}

QByteArray DecoderDevantech::relayRequest(int bit, bool on)
{
  // relay n (from 1) for good: no pulse time
  QByteArray request;
  request.append(char(on ? Active : Inactive)).append(char(bit + 1)).append(char(0));
  return request;
}

QByteArray DecoderDevantech::allOffRequest(const Model &model)
{
  // one bit per output, as many bytes as the outputs are read in
  return QByteArray(1, char(SetOutputs)) + QByteArray(model.outputBytes, char(0));
}

void DecoderDevantech::queueRelay(int bit, bool on)
{
  QMutexLocker lock(&m_mutex);
  m_writes.removeIf([bit](const Request &r) { return r.bit == bit; });
  m_writes.enqueue({ Asked::Relay, bit, relayRequest(bit, on) });
}

void DecoderDevantech::queueOff(int bit, bool dropWrites)
{
  QMutexLocker lock(&m_mutex);
  m_writes.removeIf([dropWrites, bit](const Request &r) { return dropWrites || r.bit == bit; });
  // one waiting keeps its place, and one sent within a second is not sent
  // again: the offs repeated until confirmed (OffKeeper) must leave room
  // for the read that confirms them
  const bool waiting = std::any_of(m_urgent.cbegin(), m_urgent.cend(), [bit](const Request &r) { return r.bit == bit; });
  // the emergency off of a larger card whose extra relays are on goes at
  // once, with the command for all (R31-04)
  m_emergency = m_emergency || (dropWrites && extrasOn());
  if (!waiting && (now() - m_offSent.value(bit, -kOffAgainMs) >= kOffAgainMs || m_emergency))
    m_urgent.enqueue({ Asked::Relay, bit, relayRequest(bit, false) });
}

QByteArray DecoderDevantech::urgentRequest() const
{
  QMutexLocker lock(&m_mutex);
  // after an off the read that confirms it, then the next off
  if (m_urgent.isEmpty() || m_readDue)
    return QByteArray();
  // an off goes before everything, also before a login it may need: a
  // card with a password refuses it then, and the off stays wanted
  Request off;
  if (const std::optional<Request> all = allOffAtOnce())
  {
    off = *all;
    for (const Request &r : std::as_const(m_urgent))
      m_offSent[r.bit] = now();
    m_urgent.clear();
    m_allOffTried = off.bits;
    m_emergency = false;
  }
  else
  {
    off = m_urgent.dequeue();
    m_offSent[off.bit] = now();
  }
  m_readDue = true;
  return ask(off);
}

std::optional<DecoderDevantech::Request> DecoderDevantech::allOffAtOnce() const
{
  // one off only: the command for it, but the one for all while relays
  // only the card has are on (R31-04)
  if (m_urgent.size() < 2 && !m_emergency)
    return std::nullopt;
  quint32 wanted = 0;
  for (const Request &r : std::as_const(m_urgent))
    wanted |= 1u << r.bit;
  // refused or without effect the last time: one by one, that says which
  if (m_allOffTried & wanted)
    return std::nullopt;
  // one left on (exempted) stays on: the others one by one then.
  // The relays only a larger card has (R31-02) have no channel and go off
  // with the others: allOffRequest() is for the card's own model.
  for (int bit : m_chosen->outputBits())
    if (const quint32 b = 1u << bit; !(wanted & b) && (!m_outputsKnown || ((m_outputs | m_sentOn) & b)))
      return std::nullopt;
  return Request { Asked::Relay, -1, allOffRequest(*m_model), 0, wanted | extraBits() };
}

bool DecoderDevantech::extrasOn() const
{
  const quint32 extra = extraBits();
  return extra && (!m_outputsKnown || ((m_outputs | m_sentOn) & extra));
}

quint32 DecoderDevantech::extraBits() const
{
  quint32 extra = 0;
  for (int bit : m_model->outputBits())
    if (!m_chosen->outputBits().contains(bit))
      extra |= 1u << bit;
  return extra;
}

void DecoderDevantech::connectionClosed()
{
  // a relay asked before must not switch when the card is back
  QMutexLocker lock(&m_mutex);
  m_writes.clear();
  m_urgent.clear();
  m_asked.clear();
  m_offSent.clear();
  m_allOffTried = 0;
  m_emergency = false;
  m_sentOn = 0;
  m_unfit = false;
  m_readDue = false;
  m_identified = false;
  m_unlockKnown = false;
  m_locked = false;
  m_loginAt = -1;
  m_outputsKnown = false;
}

DecoderDevantech::Request DecoderDevantech::next() const
{
  // who it is first, then whether it wants a password
  if (!m_identified)
    return { Asked::Info, -1, QByteArray(1, char(ModuleInfo)) };
  if (!m_unlockKnown)
    return { Asked::Unlock, -1, QByteArray(1, char(UnlockTime)) };
  if (m_locked && !m_password.isEmpty() && !m_refused && (m_loginAt < 0 || now() - m_loginAt > kLoginEveryMs))
    return { Asked::Login, -1, QByteArray(1, char(Password)) + m_password.toLatin1() };
  if (m_readDue)
  {
    m_readDue = false;
    return { Asked::Outputs, -1, QByteArray(1, char(GetOutputs)) };
  }
  if (!m_writes.isEmpty())
    return m_writes.dequeue();
  // the outputs every other poll, the inputs in between
  const int inputs = (m_model->digitalInputs > 0 ? 1 : 0) + m_model->analogInputs;
  const int turn = inputs > 0 ? m_turn++ % (2 * inputs) : 0;
  if (turn % 2 == 0)
    return { Asked::Outputs, -1, QByteArray(1, char(GetOutputs)) };
  int which = turn / 2;
  if (m_model->digitalInputs > 0)
  {
    if (which == 0)
      return { Asked::Inputs, -1, QByteArray(1, char(GetInputs)) };
    --which;
  }
  QByteArray analog;
  analog.append(char(AnalogInput)).append(char(which + 1));
  return { Asked::Analog, which, analog };
}

QByteArray DecoderDevantech::ask(Request r) const
{
  r.at = now();
  if (r.asked == Asked::Relay && r.bit >= 0 && quint8(r.bytes.at(0)) == Active)
    m_sentOn |= 1u << r.bit;
  m_asked.enqueue(r);
  return r.bytes;
}

QByteArray DecoderDevantech::pollRequest() const
{
  QMutexLocker lock(&m_mutex);
  // an answer on its way, or none to be trusted: the questions do not pile up
  if (m_unfit || (!m_asked.isEmpty() && now() - m_asked.head().at > kLateMs))
    return QByteArray();
  return ask(next());
}

bool DecoderDevantech::outOfStep() const
{
  QMutexLocker lock(&m_mutex);
  return m_unfit || (!m_asked.isEmpty() && now() - m_asked.head().at > kGiveUpMs);
}

int DecoderDevantech::answerLength(Asked asked) const
{
  switch (asked)
  {
    case Asked::Info:    return 3;
    case Asked::Outputs: return m_model->outputBytes;
    case Asked::Inputs:  return m_model->inputBytes;
    case Asked::Analog:  return 2;
    case Asked::Unlock:
    case Asked::Login:
    case Asked::Relay:   return 1;
    case Asked::None:    break;
  }
  return 0;
}

DmmDecoder::DmmResponse DecoderDevantech::reading() const
{
  DmmResponse r;
  r.channels.clear();
  int id = 0;
  for (int bit : m_model->outputBits())
  {
    DmmChannel c;
    c.id = id++;
    c.dval = (m_outputs >> bit) & 1;
    c.val = QString::number(int(c.dval));
    c.special = QStringLiteral("DC");
    c.name = tr("Relay %1").arg(bit + 1);
    r.channels << c;
  }
  for (int k = 0; k < m_model->digitalInputs; ++k)
  {
    DmmChannel c;
    c.id = id++;
    c.dval = (m_inputs >> k) & 1;
    c.val = QString::number(int(c.dval));
    c.special = QStringLiteral("DC");
    c.name = tr("Input %1").arg(k + 1);
    r.channels << c;
  }
  for (int k = 0; k < m_model->analogInputs; ++k)
  {
    DmmChannel c;
    c.id = id++;
    // raw ADC counts: the full scale differs by model and firmware
    c.dval = m_analog.value(k, -1) < 0 ? 0 : m_analog[k];
    c.val = m_analog.value(k, -1) < 0 ? QString() : QString::number(m_analog[k]);
    c.special = QStringLiteral("DC");
    c.name = tr("Analog %1").arg(k + 1);
    r.channels << c;
  }
  r.channels = r.channels.mid(0, kMaxValues);   // the outputs first
  if (m_model != m_chosen)
  {
    QStringList on;
    for (int bit = 0; bit < 32; ++bit)
      if (m_outputsKnown && (extraBits() & m_outputs & (1u << bit)))
        on << tr("Relay %1").arg(bit + 1);
    r.error = on.isEmpty()
      ? tr("this card is an %1: choose its model in the device's settings").arg(QLatin1String(m_model->name))
      : tr("still on: %1. This card is an %2, not the model chosen").arg(on.join(QLatin1String(", ")), QLatin1String(m_model->name));
  }
  return r;
}

std::optional<DmmDecoder::DmmResponse> DecoderDevantech::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  m_repeated = false;
  // the answers in the frame, to the questions in turn
  QList<std::pair<Request, QByteArray>> answers;
  {
    QMutexLocker lock(&m_mutex);
    if (m_unfit)
      return std::nullopt;   // until the new connection
    int pos = 0;
    while (pos < data.size() && !m_asked.isEmpty())
    {
      const int length = answerLength(m_asked.head().asked);
      if (length <= 0 || pos + length > data.size())
        break;
      answers << std::pair { m_asked.dequeue(), data.mid(pos, length) };
      pos += length;
    }
    if (pos != data.size())
    {
      // does not fit what was asked: whose the next ones are nobody knows
      m_unfit = true;
      return std::nullopt;
    }
  }
  bool outputs = false;
  for (const auto &[request, answer] : answers)
    outputs = take(request, answer) || outputs;
  if (!outputs)
  {
    // "done" to a relay, what card it is, the login: an answer as asked for,
    // only without a reading
    m_repeated = true;
    return std::nullopt;
  }
  QMutexLocker lock(&m_mutex);
  return reading();
}

bool DecoderDevantech::take(const Request &asked, const QByteArray &data)
{
  auto byte = [&data](int i) { return int(quint8(data.at(i))); };
  switch (asked.asked)
  {
    case Asked::None:
      return false;
    case Asked::Info:
    {
      {
        QMutexLocker lock(&m_mutex);
        m_identified = true;
        if (const Model *m = modelOf(byte(0)))
        {
          m_model = m;   // the card says what it is, whatever was chosen
          m_analog = QList<int>(m->analogInputs, -1);
        }
      }
      const Model *card = modelOf(byte(0));
      Q_EMIT identified(tr("%1, hardware %2, firmware %3")
                          .arg(card ? QLatin1String(card->name) : tr("unknown card %1").arg(byte(0)))
                          .arg(byte(1)).arg(byte(2)));
      return false;
    }
    case Asked::Unlock:
    {
      QMutexLocker lock(&m_mutex);
      m_unlockKnown = true;
      m_locked = byte(0) != kNoPassword;
      return false;
    }
    case Asked::Login:
    {
      QMutexLocker lock(&m_mutex);
      m_loginAt = now();
      m_refused = byte(0) != 1;
      return false;
    }
    case Asked::Relay:
    {
      if (byte(0) != 0)
      {
        bool refused = false;
        bool noPassword = false;
        {
          QMutexLocker lock(&m_mutex);
          refused = m_refused;
          noPassword = m_locked && m_password.isEmpty();
        }
        const QString why = refused      ? tr("the card refused the password; it is set in the device's settings")
                            : noPassword ? tr("the card wants its TCP/IP password; enter it in the device's settings")
                                         : tr("the card refused it");
        if (asked.bit >= 0)
          Q_EMIT relayRefused(asked.bit, why);
        else   // all off: those it was sent for
          for (int bit : m_model->outputBits())
            if (asked.bits & (1u << bit))
              Q_EMIT relayRefused(bit, why);
      }
      return false;   // done: the next read of the outputs confirms it
    }
    case Asked::Outputs:
    {
      quint32 bits = 0;
      quint32 open = 0;   // asked for, not answered before this read
      {
        QMutexLocker lock(&m_mutex);
        for (const QQueue<Request> &queue : { std::cref(m_asked), std::cref(m_urgent), std::cref(m_writes) })
          for (const Request &r : queue)
            if (r.asked == Asked::Relay)
              open |= r.bit >= 0 ? 1u << r.bit : r.bits;
        for (int i = 0; i < data.size(); ++i)
          bits |= quint32(byte(i)) << (8 * i);   // little endian
        bits &= ~m_model->missing;
        m_outputs = bits;
        m_outputsKnown = true;
        // an on whose answer is still to come was not in this read
        m_sentOn = 0;
        for (const Request &r : std::as_const(m_asked))
          if (r.asked == Asked::Relay && r.bit >= 0 && quint8(r.bytes.at(0)) == Active)
            m_sentOn |= 1u << r.bit;
        if (!(bits & m_allOffTried))
          m_allOffTried = 0;   // it worked
      }
      Q_EMIT relayStates(bits, ~open);
      return true;
    }
    case Asked::Inputs:
    {
      QMutexLocker lock(&m_mutex);
      quint32 bits = 0;
      for (int i = 0; i < data.size(); ++i)
        bits = bits << 8 | quint32(byte(i));   // big endian
      m_inputs = bits;
      return false;
    }
    case Asked::Analog:
    {
      QMutexLocker lock(&m_mutex);
      if (asked.bit >= 0 && asked.bit < m_analog.size())
        m_analog[asked.bit] = byte(0) << 8 | byte(1);
      return false;
    }
  }
  return false;
}
