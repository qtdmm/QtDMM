// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/outputregistry.h"

#include "core/outputdevice.h"

#include <QTimer>

OutputRegistry::OutputRegistry() : m_late(new QTimer(this))
{
  m_late->setSingleShot(true);
  m_late->setInterval(kConfirmMs);
  connect(m_late, &QTimer::timeout, this, &OutputRegistry::allOffLate);
}

OutputRegistry &OutputRegistry::instance()
{
  static OutputRegistry registry;
  return registry;
}

void OutputRegistry::add(OutputDevice *device)
{
  if (!device || m_devices.contains(device))
    return;
  m_devices << device;
  connect(device, &QObject::destroyed, this, &OutputRegistry::forget);
  connect(device, &OutputDevice::offPendingChanged, this, &OutputRegistry::check);
  connect(device, &OutputDevice::onRequested, this, [this, device]
  {
    m_allOff = false;
    m_stopping.remove(device);
    Q_EMIT switchedOn();
  });
  Q_EMIT changed();
}

void OutputRegistry::remove(QObject *device)
{
  if (device)
    disconnect(device, nullptr, this, nullptr);
  forget(device);
}

void OutputRegistry::forget(QObject *device)
{
  // a destroyed device's QPointer is null already: those go too
  if (m_devices.removeIf([device](const QPointer<OutputDevice> &p) { return !p || p == device; }) == 0)
    return;
  // closed while it is awaited: nobody can say any more that all are off,
  // the others are waited for all the same (R26-15)
  m_stopping.remove(device);
  if (m_unconfirmed.remove(device))
    m_allOff = false;
  check();
  Q_EMIT changed();
}

int OutputRegistry::count() const
{
  int n = 0;
  for (const auto &p : m_devices)
    n += !p.isNull();
  return n;
}

QList<QObject *> OutputRegistry::offPending() const
{
  QList<QObject *> out;
  for (const auto &p : m_devices)
    if (p && p->offPending())
      out << p.data();
  return out;
}

QList<QObject *> OutputRegistry::unconfirming() const
{
  QList<QObject *> list;
  for (const auto &p : m_devices)
    if (p && !p->confirmsOff())
      list << p;
  return list;
}

void OutputRegistry::check()
{
  if (m_asked > 0)
  {
    const QList<QObject *> pending = offPending();
    m_unconfirmed = QSet<const QObject *>(pending.cbegin(), pending.cend());
    if (pending.isEmpty())
    {
      m_late->stop();
      const int asked = std::exchange(m_asked, 0);
      if (m_allOff)
        Q_EMIT allOffConfirmed(asked);
    }
  }
  for (const auto &p : QList<QPointer<OutputDevice>>(m_devices))
    if (p && !p->offPending() && m_stopping.remove(p))
      Q_EMIT stopConfirmed(p);
  if (m_asked == 0 && m_stopping.isEmpty())
    m_late->stop();
  Q_EMIT offPendingChanged();
}

void OutputRegistry::stop(OutputDevice *device)
{
  if (!device)
    return;
  m_stopping.remove(device);
  device->allOff(true);
  if (!m_devices.contains(device))
    return;
  m_stopping.insert(device);
  m_late->start();
  check();   // a simulated one has answered
}

int OutputRegistry::allOff()
{
  int n = 0;
  m_stopping.clear();   // said for all of them
  m_asked = 0;   // check() waits until all are asked
  for (const auto &p : m_devices)
    if (p)
    {
      p->allOff(true);   // the emergency off: also what stays with All off
      ++n;
    }
  if (n > 0)
  {
    m_asked = n;
    m_allOff = true;
    m_late->start();
    check();   // the simulated ones have answered
  }
  return n;
}
