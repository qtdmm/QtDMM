// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/lcus.h"

namespace
{
// from TestController's description (LC Tech LCUS-x), not tried on hardware yet
const bool kRegistered = []
{
  DmmDecoder::addConfig({"LC Tech", "LCUS-1 *", "", 9600, FrameFormat::LcusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 1});
  DmmDecoder::addConfig({"LC Tech", "LCUS-2 *", "", 9600, FrameFormat::LcusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"LC Tech", "LCUS-4 *", "", 9600, FrameFormat::LcusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"LC Tech", "LCUS-8 *", "", 9600, FrameFormat::LcusRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  return true;
}();

constexpr quint8 kHead = 0xA0;
constexpr int kMaxRelays = 8;
}   // namespace

QByteArray DecoderLcus::request(int bit, Command command)
{
  QByteArray r;
  r.append(char(kHead)).append(char(bit + 1)).append(char(command));
  r.append(char(kHead + bit + 1 + command));
  return r;
}

void DecoderLcus::setModel(const QString &model)
{
  const int relays = relaysOf(model);
  const QMutexLocker lock(&m_mutex);
  m_relays = relays > 0 ? relays : 2;
}

QList<int> DecoderLcus::outputBits() const
{
  QList<int> bits;
  for (int bit = 0; bit < m_relays; ++bit)
    bits << bit;
  return bits;
}

void DecoderLcus::queueRelay(int bit, bool on)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([bit](const Write &w) { return w.bit == bit; });
  m_writes.enqueue({ bit, on });
}

void DecoderLcus::queueOff(int bit, bool dropWrites)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([dropWrites, bit](const Write &w) { return dropWrites || w.bit == bit; });
  m_off |= 1u << bit;
}

void DecoderLcus::switched(int bit) const
{
  m_first |= 1u << bit;
  if (m_asked == bit)
    m_stale |= 1u << bit;
}

QByteArray DecoderLcus::urgentRequest() const
{
  // one a tick: whether the module takes several in a row is not known
  const QMutexLocker lock(&m_mutex);
  for (int bit = 0; bit < m_relays; ++bit)
    if (m_off & (1u << bit))
    {
      m_off &= ~(1u << bit);
      switched(bit);
      return request(bit, Off);
    }
  return QByteArray();
}

QByteArray DecoderLcus::pollRequest() const
{
  const QMutexLocker lock(&m_mutex);
  if (!m_writes.isEmpty())
  {
    const Write w = m_writes.dequeue();
    switched(w.bit);
    m_follow = w.bit;
    return request(w.bit, w.on ? On : Off);
  }
  m_follow = -1;
  int bit = m_next;
  for (int b = 0; b < m_relays; ++b)
    if (m_first & (1u << b))
    {
      bit = b;
      break;
    }
  if (bit == m_next)
    m_next = (m_next + 1) % m_relays;
  return askOf(bit);
}

QByteArray DecoderLcus::askOf(int bit) const
{
  m_first &= ~(1u << bit);
  m_asked = bit;
  return request(bit, Ask);
}

int DecoderLcus::followUpMs() const
{
  // the module works a command off before it takes the next
  const QMutexLocker lock(&m_mutex);
  return m_follow >= 0 ? 60 : 0;
}

QByteArray DecoderLcus::followUp() const
{
  const QMutexLocker lock(&m_mutex);
  return m_follow >= 0 ? askOf(m_follow) : QByteArray();
}

void DecoderLcus::connectionClosed()
{
  // a relay asked before must not switch when the module is back
  const QMutexLocker lock(&m_mutex);
  m_writes.clear();
  m_off = m_first = m_stale = 0;
  m_known = 0;
  m_asked = -1;
  m_follow = -1;
  m_next = 0;
}

bool DecoderLcus::checkFormat(const char *data, size_t idx)
{
  if (ringByte(data, idx, 3) != kHead)
    return false;
  const quint8 n = ringByte(data, idx, 2);
  const quint8 state = ringByte(data, idx, 1);
  return n >= 1 && n <= kMaxRelays && state <= On && ringByte(data, idx, 0) == quint8(kHead + n + state);
}

std::optional<DmmDecoder::DmmResponse> DecoderLcus::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  m_repeated = false;
  if (data.size() != kLength)
    return std::nullopt;
  const int bit = quint8(data[1]) - 1;
  if (bit < 0)
    return std::nullopt;
  if (bit >= m_relays)
  {
    m_repeated = true;   // more relays than the model chosen has
    return std::nullopt;
  }
  const quint32 mask = 1u << bit;
  bool settled = false;
  {
    const QMutexLocker lock(&m_mutex);
    if (m_asked == bit)
      m_asked = -1;
    // switched or to be switched since it was asked: the next answer counts
    settled = !((m_stale | m_first | m_off) & mask);
    for (const Write &w : std::as_const(m_writes))
      settled = settled && w.bit != bit;
    m_stale &= ~mask;
  }
  if (settled)
  {
    m_states = data[2] ? m_states | mask : m_states & ~mask;
    m_known |= mask;
    Q_EMIT relayStates(m_states, mask);
  }
  // a reading once all were asked
  if (bit != m_relays - 1 || m_known != (1u << m_relays) - 1)
  {
    m_repeated = true;
    return std::nullopt;
  }
  DmmResponse r;
  r.channels.clear();
  for (int b = 0; b < m_relays; ++b)
  {
    DmmChannel c;
    c.id = b;
    c.dval = (m_states >> b) & 1;
    c.val = QString::number(int(c.dval));
    c.special = QStringLiteral("DC");
    c.name = tr("Relay %1").arg(b + 1);
    r.channels << c;
  }
  return r;
}
