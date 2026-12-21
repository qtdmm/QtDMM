// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtGlobal>

#include <atomic>

/// How far a file is that another thread writes, and the wish to cancel it.
///
/// The work is a row of parts of unknown length: part() begins the next one
/// and says how much of what is still to do it is, step() how far it is.
/// Those who work call step() now and then and stop when it says false;
/// what they made until then is thrown away. A null pointer is no progress
/// to tell and no cancel, see the static step() and part().
class FileProgress
{
public:
  /// From any thread.
  void cancel() { m_cancelled.store(true, std::memory_order_relaxed); }
  bool cancelled() const { return m_cancelled.load(std::memory_order_relaxed); }
  /// 0 to 100, from any thread; never less than before.
  int  percent() const { return m_percent.load(std::memory_order_relaxed); }

  /// The next part takes @p share (0 to 1) of the rest; the last one 1.
  static void part(FileProgress *p, double share)
  {
    if (!p)
      return;
    p->m_from = p->m_to;
    p->m_to = p->m_from + share * (1 - p->m_from);
  }
  /// @p done of @p total of the part; false: cancelled, stop.
  static bool step(FileProgress *p, qint64 done, qint64 total)
  {
    if (!p)
      return true;
    const double at = p->m_from + (p->m_to - p->m_from) * (total > 0 ? double(done) / double(total) : 1);
    // by value, not qMax/qBound: their references to temporaries made MSVC
    // 14.52 (Release) read through a garbage pointer here
    const int now = at <= 0 ? 0 : at >= 1 ? 100 : int(at * 100);
    if (now > p->percent())
      p->m_percent.store(now, std::memory_order_relaxed);
    return !p->cancelled();
  }
  /// step() in a loop over rows, looked at every 1024th.
  static bool row(FileProgress *p, qint64 done, qint64 total) { return !p || (done & 1023) != 0 || step(p, done, total); }

private:
  std::atomic<bool> m_cancelled{ false };
  std::atomic<int>  m_percent{ 0 };
  double m_from = 0;   ///< the part, of the whole; only the working thread's
  double m_to = 0;
};
