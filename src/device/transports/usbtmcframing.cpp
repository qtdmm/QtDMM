// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/transports/usbtmcframing.h"

#include <QtEndian>

namespace
{
// MsgID, USBTMC table 2
constexpr uint8_t kDevDepMsgOut = 1;
constexpr uint8_t kRequestDevDepMsgIn = 2;
constexpr uint8_t kDevDepMsgIn = 2;
// bmTransferAttributes bit 0
constexpr uint8_t kEom = 0x01;

qsizetype padded(qsizetype n)
{
  return (n + 3) & ~qsizetype(3);
}
}   // namespace

QByteArray UsbTmcFraming::header(uint8_t msgId, uint32_t size, uint8_t attributes)
{
  m_tag = m_tag == 255 ? 1 : uint8_t(m_tag + 1);
  QByteArray h(kHeader, '\0');
  h[0] = char(msgId);
  h[1] = char(m_tag);
  h[2] = char(uint8_t(~m_tag));
  qToLittleEndian<uint32_t>(size, h.data() + 4);
  h[8] = char(attributes);
  return h;
}

QByteArray UsbTmcFraming::message(QByteArrayView data)
{
  QByteArray out = header(kDevDepMsgOut, uint32_t(data.size()), kEom);
  out += data;
  out.resize(kHeader + padded(data.size()), '\0');
  return out;
}

QByteArray UsbTmcFraming::request(uint32_t maxBytes)
{
  if (!m_more)
    m_answer.clear();
  m_more = false;
  m_left = -1;
  QByteArray out = header(kRequestDevDepMsgIn, maxBytes, 0);
  m_requested = m_tag;
  return out;
}

UsbTmcFraming::In UsbTmcFraming::take(QByteArrayView bytes)
{
  if (m_left < 0)
  {
    // the start of a transfer: its header
    if (bytes.size() < kHeader || uint8_t(bytes[0]) != kDevDepMsgIn || uint8_t(bytes[1]) != uint8_t(~uint8_t(bytes[2])))
      return In::Bad;
    if (uint8_t(bytes[1]) != m_requested)
      return In::WrongTag;
    m_left = qFromLittleEndian<uint32_t>(bytes.data() + 4);
    m_eom = (uint8_t(bytes[8]) & kEom) != 0;
    bytes = bytes.sliced(kHeader);
  }
  // the data; what comes after it in the transfer is padding
  const qsizetype take = qMin<qsizetype>(bytes.size(), qsizetype(m_left));
  m_answer.append(bytes.first(take));
  m_left -= take;
  if (m_left > 0)
    return In::Incomplete;
  m_left = -1;
  m_requested = 0;
  m_more = !m_eom;
  return m_eom ? In::Done : In::More;
}

void UsbTmcFraming::reset()
{
  m_requested = 0;
  m_more = false;
  m_left = -1;
  m_answer.clear();
}
