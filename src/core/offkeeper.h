// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QSet>

#include <functional>

class QTimer;

/// Outputs to switch off, until the device says they are off: a command to
/// a real supply can get lost (the device pauses, the cable is out). A
/// PowerSupply or FunctionGenerator wants() a channel off and tells with
/// confirmed() what it read back; in between the command goes again every
/// kRetryMs, also after the device was away. Only an output asked on again
/// ends the wish (forget()).
class OffKeeper : public QObject
{
  Q_OBJECT
public:
  static constexpr int kRetryMs = 700;

  /// @p send sends "off" for a channel; @p first with the first try, which
  /// may drop what waits for the device, a repetition not.
  OffKeeper(std::function<void(int ch, bool first)> send, QObject *parent);

  void    want(int ch);
  /// The device read back channel @p ch as off.
  void    confirmed(int ch) { forget(ch); }
  /// Asked on again, or no channel any more.
  void    forget(int ch);
  bool    pending() const { return !m_wanted.isEmpty(); }
  bool    pending(int ch) const { return m_wanted.contains(ch); }
  QList<int> channels() const { return m_wanted.values(); }

Q_SIGNALS:
  /// pending() changed.
  void    pendingChanged();

private:
  std::function<void(int, bool)> m_send;
  QSet<int> m_wanted;
  QTimer   *m_retry;
};
