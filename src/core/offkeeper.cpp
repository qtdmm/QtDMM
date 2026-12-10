// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/offkeeper.h"

#include <QTimer>

OffKeeper::OffKeeper(std::function<void(int, bool)> send, QObject *parent)
  : QObject(parent), m_send(std::move(send)), m_retry(new QTimer(this))
{
  m_retry->setInterval(kRetryMs);
  connect(m_retry, &QTimer::timeout, this, [this]
  {
    // a copy: an answer at once (the simulation) takes the channel out
    const QSet<int> again = m_wanted;
    for (int ch : again)
      if (m_wanted.contains(ch))
        m_send(ch, false);
  });
}

void OffKeeper::want(int ch)
{
  const bool was = pending();
  m_wanted.insert(ch);
  m_retry->start();
  if (!was)
    Q_EMIT pendingChanged();
  m_send(ch, true);
}

void OffKeeper::forget(int ch)
{
  if (!m_wanted.remove(ch) || pending())
    return;
  m_retry->stop();
  Q_EMIT pendingChanged();
}
