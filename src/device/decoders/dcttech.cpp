// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/dcttech.h"

namespace
{
// the relay counts dcttech sells (libsigrok takes any number the USB
// product name ends with), not tried on hardware yet
const bool kRegistered = []
{
  DmmDecoder::addConfig({"dcttech", "USBRelay1 *", "", 0, FrameFormat::DcttechRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 1});
  DmmDecoder::addConfig({"dcttech", "USBRelay2 *", "", 0, FrameFormat::DcttechRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 2});
  DmmDecoder::addConfig({"dcttech", "USBRelay4 *", "", 0, FrameFormat::DcttechRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"dcttech", "USBRelay8 *", "", 0, FrameFormat::DcttechRelay, 8, 1, 1, 0, 0, 0, 0, 0, "", "", 8});
  return true;
}();

constexpr quint8 kOn = 0xff;
constexpr quint8 kOff = 0xfd;
constexpr int kSerialLength = 5;
constexpr int kStateIndex = 7;
constexpr int kMaxRelays = 8;   ///< one byte of state
}   // namespace

DecoderDcttech::DecoderDcttech(FrameFormat::DataFormat df) : RelayDecoder(df)
{
  m_name = "DcttechRelay";
}

int DecoderDcttech::relaysOf(const QString &name)
{
  QString n = name.trimmed();
  if (n.endsWith(QLatin1String(" *")))
    n.chop(2);
  qsizetype digits = n.size();
  while (digits > 0 && n[digits - 1].isDigit())
    --digits;
  const int relays = n.mid(digits).toInt();
  return relays <= kMaxRelays ? relays : 0;
}

void DecoderDcttech::setModel(const QString &model)
{
  const int relays = relaysOf(model);
  const QMutexLocker lock(&m_mutex);
  m_relays = relays > 0 ? relays : 2;
}

QList<int> DecoderDcttech::outputBits() const
{
  QList<int> bits;
  for (int bit = 0; bit < m_relays; ++bit)
    bits << bit;
  return bits;
}

QByteArray DecoderDcttech::relayRequest(int bit, bool on)
{
  QByteArray request(kReportSize, char(0));
  request[0] = char(on ? kOn : kOff);
  request[1] = char(bit + 1);
  return request;
}

void DecoderDcttech::queueRelay(int bit, bool on)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([bit](const Write &w) { return w.bit == bit; });
  m_writes.enqueue({ bit, on });
}

void DecoderDcttech::queueOff(int bit, bool dropWrites)
{
  const QMutexLocker lock(&m_mutex);
  m_writes.removeIf([dropWrites, bit](const Write &w) { return dropWrites || w.bit == bit; });
  m_off |= 1u << bit;
}

QByteArray DecoderDcttech::urgentRequest() const
{
  // the offs waiting in one request, each relay's own command: one that is
  // left on (exempted, hidden) stays on
  const QMutexLocker lock(&m_mutex);
  QByteArray request;
  for (int bit = 0; bit < kMaxRelays; ++bit)
    if (m_off & (1u << bit))
      request += relayRequest(bit, false);
  if (!request.isEmpty())
    m_open.enqueue(m_off);
  m_off = 0;
  return request;
}

QByteArray DecoderDcttech::pollRequest() const
{
  const QMutexLocker lock(&m_mutex);
  QByteArray request;
  quint32 outputs = 0;
  while (!m_writes.isEmpty())
  {
    const Write w = m_writes.dequeue();
    outputs |= 1u << w.bit;
    request += relayRequest(w.bit, w.on);
  }
  m_open.enqueue(outputs);
  return request.isEmpty() ? readRequest() : request;
}

void DecoderDcttech::connectionClosed()
{
  // a relay asked before must not switch when the card is back
  const QMutexLocker lock(&m_mutex);
  m_writes.clear();
  m_off = 0;
  m_open.clear();
}

bool DecoderDcttech::isState(QByteArrayView report)
{
  if (report.size() != kReportSize)
    return false;
  for (int i = 0; i < kSerialLength; ++i)
    if (report[i] < 0x20 || report[i] > 0x7e)
      return false;
  return true;
}

bool DecoderDcttech::checkFormat(const char *data, size_t idx)
{
  // HidRelayDevice hands over whole reports, nothing between them
  return idx % kReportSize == kReportSize - 1 && isState(QByteArrayView(data + idx + 1 - kReportSize, kReportSize));
}

std::optional<DmmDecoder::DmmResponse> DecoderDcttech::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  if (!isState(data))
    return std::nullopt;
  const QString serial = QString::fromLatin1(data.first(kSerialLength));
  if (serial != m_serial)
  {
    m_serial = serial;
    Q_EMIT identified(tr("USBRelay%1, serial number %2").arg(m_relays).arg(serial));
  }
  const quint32 bits = quint8(data[kStateIndex]) & ((1u << m_relays) - 1);
  quint32 open = 0;   // asked for, not answered before this state
  {
    // every request is answered, in turn (HidRelayDevice)
    const QMutexLocker lock(&m_mutex);
    if (!m_open.isEmpty())
      m_open.dequeue();
    open = m_off;
    for (quint32 outputs : std::as_const(m_open))
      open |= outputs;
    for (const Write &w : std::as_const(m_writes))
      open |= 1u << w.bit;
  }
  Q_EMIT relayStates(bits, ~open);
  DmmResponse r;
  r.channels.clear();
  for (int bit = 0; bit < m_relays; ++bit)
  {
    DmmChannel c;
    c.id = bit;
    c.dval = (bits >> bit) & 1;
    c.val = QString::number(int(c.dval));
    c.special = QStringLiteral("DC");
    c.name = tr("Relay %1").arg(bit + 1);
    r.channels << c;
  }
  return r;
}
