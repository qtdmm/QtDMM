// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/outputregistry.h"

#include "core/functiongenerator.h"
#include "core/powersupply.h"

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

void OutputRegistry::add(PowerSupply *supply)
{
  if (!supply || m_supplies.contains(supply))
    return;
  m_supplies << supply;
  connect(supply, &QObject::destroyed, this, &OutputRegistry::forget);
  connect(supply, &PowerSupply::offPendingChanged, this, &OutputRegistry::check);
  connect(supply, &PowerSupply::onRequested, this, [this] { m_allOff = false; });
  Q_EMIT changed();
}

void OutputRegistry::add(FunctionGenerator *generator)
{
  if (!generator || m_generators.contains(generator))
    return;
  m_generators << generator;
  connect(generator, &QObject::destroyed, this, &OutputRegistry::forget);
  connect(generator, &FunctionGenerator::offPendingChanged, this, &OutputRegistry::check);
  connect(generator, &FunctionGenerator::onRequested, this, [this] { m_allOff = false; });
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
  const qsizetype before = m_supplies.size() + m_generators.size();
  m_supplies.removeIf([device](const QPointer<PowerSupply> &p) { return !p || p == device; });
  m_generators.removeIf([device](const QPointer<FunctionGenerator> &p) { return !p || p == device; });
  if (m_supplies.size() + m_generators.size() == before)
    return;
  // closed while it is awaited: nobody can say any more that all are off,
  // the others are waited for all the same (R26-15)
  if (m_unconfirmed.remove(device))
    m_allOff = false;
  check();
  Q_EMIT changed();
}

int OutputRegistry::count() const
{
  int n = 0;
  for (const auto &p : m_supplies)
    n += !p.isNull();
  for (const auto &p : m_generators)
    n += !p.isNull();
  return n;
}

QList<QObject *> OutputRegistry::offPending() const
{
  QList<QObject *> out;
  for (const auto &p : m_supplies)
    if (p && p->offPending())
      out << p.data();
  for (const auto &p : m_generators)
    if (p && p->offPending())
      out << p.data();
  return out;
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
  Q_EMIT offPendingChanged();
}

int OutputRegistry::allOff()
{
  int n = 0;
  m_asked = 0;   // check() waits until all are asked
  for (const auto &p : m_supplies)
    if (p)
    {
      p->allOff();
      ++n;
    }
  for (const auto &p : m_generators)
    if (p)
    {
      p->allOff();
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
