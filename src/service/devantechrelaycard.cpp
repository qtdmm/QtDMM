// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/devantechrelaycard.h"

#include "device/decoders/devantech.h"
#include "device/meterconnection.h"
#include "service/devicelink.h"

DevantechRelayCard::DevantechRelayCard(MeterConnection *connection, const QString &model, QObject *parent)
  : RelayCard(parent), m_connection(connection)
{
  const DecoderDevantech::Model *m = DecoderDevantech::modelNamed(model);
  m_bits = (m ? m : DecoderDevantech::modelOf(19))->outputBits();
  channelsChanged();
  connect(connection, &MeterConnection::relayStates, this, &DevantechRelayCard::gotStates);
  connect(connection, &MeterConnection::relayRefused, this, [this](int bit, const QString &why)
  {
    const int ch = int(m_bits.indexOf(bit));
    if (ch >= 0)
      failRelay(ch, why);
  });
  connect(connection, &MeterConnection::relayCardIdentified, this, [this](int id, int hardware, int firmware)
  {
    const DecoderDevantech::Model *card = DecoderDevantech::modelOf(id);
    m_identity = tr("%1, hardware %2, firmware %3")
                   .arg(card ? QLatin1String(card->name) : tr("unknown card %1").arg(id))
                   .arg(hardware)
                   .arg(firmware);
  });
  // a relay waits for the next read, at most two polls away
  m_link = new DeviceLink(connection, [this](bool on) { setConnected(on); }, 0, this);
}

QString DevantechRelayCard::ownName(int ch) const
{
  return ch >= 0 && ch < int(m_bits.size()) ? QStringLiteral("R%1").arg(m_bits[ch] + 1) : RelayCard::ownName(ch);
}

void DevantechRelayCard::sendRelay(int ch, bool on)
{
  m_link->sent();
  if (ch < 0 || ch >= int(m_bits.size()) || !m_connection->queueRelay(m_bits[ch], on))
    failRelay(ch, tr("Not connected"));
}

void DevantechRelayCard::sendRelayOff(int ch, bool dropOthers)
{
  m_link->sent();
  if (ch >= 0 && ch < int(m_bits.size()))
    m_connection->queueRelayOff(m_bits[ch], dropOthers);
}

void DevantechRelayCard::gotStates(quint32 bits)
{
  for (int ch = 0; ch < int(m_bits.size()); ++ch)
    confirmRelay(ch, (bits >> m_bits[ch]) & 1);
}
