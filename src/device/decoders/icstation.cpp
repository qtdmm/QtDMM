// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/icstation.h"

#include <utility>

namespace
{
// libsigrok icstation-usbrelay (api.c), not tried on hardware yet
const bool kRegistered = []
{
  DmmDecoder::addConfig({"ICStation", "ICSE012A *", "", 9600, FrameFormat::IcstationRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"ICStation", "ICSE013A *", "", 9600, FrameFormat::IcstationRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"ICStation", "ICSE014A *", "", 9600, FrameFormat::IcstationRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  return true;
}();

constexpr char kWho = 0x50;
constexpr char kStart = 0x51;
// ownFrame(): the state sent, or none yet; two bytes, the module's id is one
constexpr char kSent = 'S';
constexpr char kNone = 'N';
}   // namespace

const QList<DecoderIcstation::Model> &DecoderIcstation::models()
{
  static const QList<Model> list = { { "ICSE012A", 0xAB, 4 }, { "ICSE013A", 0xAD, 2 }, { "ICSE014A", 0xAC, 8 } };
  return list;
}

DecoderIcstation::DecoderIcstation(FrameFormat::DataFormat df) : RelayDecoder(df), m_model(models().first())
{
  m_name = "IcstationRelay";
}

void DecoderIcstation::setModel(const QString &model)
{
  const QMutexLocker lock(&m_mutex);
  for (const Model &m : models())
    if (model.contains(QLatin1String(m.name), Qt::CaseInsensitive))
      m_model = m;
}

QList<int> DecoderIcstation::outputBits() const
{
  QList<int> bits;
  for (int bit = 0; bit < m_model.relays; ++bit)
    bits << bit;
  return bits;
}

QByteArray DecoderIcstation::stateByte() const
{
  m_changed = false;
  m_urgent = false;
  m_sent = m_want;
  const quint8 mask = quint8((1u << m_model.relays) - 1);
  return QByteArray(1, char(~m_want & mask));   // 0 = on
}

void DecoderIcstation::queueRelay(int bit, bool on)
{
  const QMutexLocker lock(&m_mutex);
  m_want = quint8(on ? m_want | (1u << bit) : m_want & ~(1u << bit));
  m_changed = true;
}

void DecoderIcstation::queueOff(int bit, bool dropWrites)
{
  const QMutexLocker lock(&m_mutex);
  if (dropWrites)
    m_want &= m_sent.value_or(0);   // an on not sent yet goes; an off before stays
  m_want &= quint8(~(1u << bit));
  m_urgent = true;
}

bool DecoderIcstation::needsStart() const
{
  const QMutexLocker lock(&m_mutex);
  return m_step == Step::Unknown;
}

void DecoderIcstation::start(bool poweredOn)
{
  const QMutexLocker lock(&m_mutex);
  if (m_step == Step::Unknown)
    m_step = poweredOn ? Step::AskId : Step::Running;
}

void DecoderIcstation::connectionClosed()
{
  const QMutexLocker lock(&m_mutex);
  m_step = Step::Unknown;   // it may be powered off meanwhile
  m_want = 0;
  m_changed = false;
  m_urgent = false;
  m_sent.reset();
}

QByteArray DecoderIcstation::urgentRequest() const
{
  const QMutexLocker lock(&m_mutex);
  return m_urgent ? stateByte() : QByteArray();
}

QByteArray DecoderIcstation::pollRequest() const
{
  const QMutexLocker lock(&m_mutex);
  switch (m_step)
  {
    case Step::Unknown:
      return QByteArray();
    case Step::AskId:
      m_step = Step::AwaitId;
      return QByteArray(1, kWho);
    case Step::AwaitId:
      // asked again without an answer: it runs already and took the
      // question for a state, so the right one at once
      m_step = Step::Running;
      return stateByte();
    case Step::SendStart:
      m_step = Step::Running;
      m_changed = true;   // the state a wait later
      return QByteArray(1, kStart);
    case Step::Running:
      break;
  }
  return m_changed ? stateByte() : QByteArray();
}

QByteArray DecoderIcstation::ownFrame() const
{
  const QMutexLocker lock(&m_mutex);
  // not while it is started: the next step waits for the answer or the time
  if (m_step == Step::AwaitId || m_step == Step::SendStart || (m_step == Step::Running && m_changed))
    return QByteArray();
  QByteArray frame;
  frame.append(m_sent ? kSent : kNone).append(char(m_sent.value_or(0)));
  return frame;
}

bool DecoderIcstation::checkFormat(const char *data, size_t idx)
{
  Q_UNUSED(data);
  Q_UNUSED(idx);
  const QMutexLocker lock(&m_mutex);
  return m_step == Step::AwaitId;   // it sends nothing else
}

std::optional<DmmDecoder::DmmResponse> DecoderIcstation::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  m_repeated = data.size() == 1;   // the module's id: no reading, but no error
  if (m_repeated)
  {
    const quint8 who = quint8(data[0]);
    const Model *module = nullptr;
    for (const Model &m : models())
      if (m.id == who)
        module = &m;
    quint8 want = 0;
    {
      const QMutexLocker lock(&m_mutex);
      if (m_step != Step::AwaitId)
        return std::nullopt;
      const bool right = module && who == m_model.id;
      m_step = right ? Step::SendStart : Step::Unknown;
      if (!right)
        want = std::exchange(m_want, quint8(0));
    }
    if (module)
      Q_EMIT identified(QString::fromLatin1(module->name));
    for (int bit = 0; bit < m_model.relays; ++bit)
      if (want & (1u << bit))
        Q_EMIT relayRefused(bit, module ? tr("this module is an %1: choose its model in the device's settings").arg(QLatin1String(module->name))
                                        : tr("no relay module of ICStation answers here"));
    return std::nullopt;
  }
  if (data.size() != 2 || (data[0] != kSent && data[0] != kNone))
    return std::nullopt;
  const bool known = data[0] == kSent;
  const quint32 bits = quint8(data[1]);
  if (known)
    Q_EMIT relayStates(bits, ~0u);   // the state sent last
  DmmResponse r;
  r.channels.clear();
  for (int bit = 0; bit < m_model.relays; ++bit)
  {
    DmmChannel c;
    c.id = bit;
    c.noValue = !known;
    c.dval = (bits >> bit) & 1;
    c.val = known ? QString::number(int(c.dval)) : QStringLiteral("--");
    c.special = QStringLiteral("DC");
    c.name = tr("Relay %1").arg(bit + 1);
    r.channels << c;
  }
  return r;
}
