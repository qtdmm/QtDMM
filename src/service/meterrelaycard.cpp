// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/meterrelaycard.h"

#include "device/meterconnection.h"
#include "service/devicelink.h"

MeterRelayCard::MeterRelayCard(MeterConnection *connection, QObject *parent)
  : RelayCard(parent), m_connection(connection)
{
  m_bits = connection->relayOutputs();
  channelsChanged();
  connect(connection, &MeterConnection::relayStates, this, &MeterRelayCard::gotStates);
  connect(connection, &MeterConnection::relayRefused, this, [this](int bit, const QString &why)
  {
    const int ch = int(m_bits.indexOf(bit));
    if (ch >= 0)
      failRelay(ch, why);
  });
  connect(connection, &MeterConnection::relayCardIdentified, this, [this](const QString &identity) { m_identity = identity; });
  // a relay waits for the next read, at most two polls away
  m_link = new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, 0, this);
}

QString MeterRelayCard::ownName(int ch) const
{
  return ch >= 0 && ch < int(m_bits.size()) ? QStringLiteral("R%1").arg(m_bits[ch] + 1) : RelayCard::ownName(ch);
}

bool MeterRelayCard::readsBack() const
{
  return m_connection->relaysReadBack();
}

quint32 MeterRelayCard::readFirst(int ch) const
{
  Q_UNUSED(ch);
  return readsBack() ? kReadOutput : 0;
}

bool MeterRelayCard::needsStart() const
{
  return m_connection->relaysNeedStart();
}

void MeterRelayCard::start(bool poweredOn)
{
  m_connection->startRelays(poweredOn);
}

void MeterRelayCard::sendRelay(int ch, bool on)
{
  if (on && needsStart())
  {
    // an alarm, a script, SCPI: nobody there to ask
    failRelay(ch, tr("the card is not started yet: switch a relay on its front first"));
    return;
  }
  m_link->sent();
  if (ch < 0 || ch >= int(m_bits.size()) || !m_connection->queueRelay(m_bits[ch], on))
    failRelay(ch, tr("Not connected"));
}

void MeterRelayCard::sendRelayOff(int ch, bool dropOthers)
{
  m_link->sent();
  if (ch >= 0 && ch < int(m_bits.size()))
    m_connection->queueRelayOff(m_bits[ch], dropOthers);
}

void MeterRelayCard::gotStates(quint32 bits, quint32 settled, bool offHeld)
{
  holdOffs(offHeld);
  for (int ch = 0; ch < int(m_bits.size()); ++ch)
    if ((settled >> m_bits[ch]) & 1)
      confirmRelay(ch, (bits >> m_bits[ch]) & 1);
}
