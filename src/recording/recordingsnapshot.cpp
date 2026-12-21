// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/recordingsnapshot.h"

#include <QJsonArray>

#include <cmath>

#include "core/sampletypes.h"
#include "recording/fileprogress.h"

QVector<GridPoint> RecordingSnapshot::gridOf(const RecordingSeries &series, int tenths, qint64 start) const
{
  QVector<GridPoint> out;
  const int n = series.count();
  // a loaded file on this grid: its rows are the steps already (each one the
  // mean over the step before it), holding them on would shift them by one
  if (loadedGrid > 0 && loadedGrid == tenths)
  {
    out.reserve(n);
    for (int i = 0; i < n; ++i)
    {
      const RawPoint &p = series.at(i);
      out.append({ p.t, p.value, p.quality, p.flags & (SampleFlag::Limit | SampleFlag::State) });
    }
    return out;
  }

  const qint64 step = qint64(qMax(1, tenths)) * 100;
  const qint64 end = duration;
  const qint64 kFirst = (qMax<qint64>(0, origin - start) + step - 1) / step;
  const qint64 kLast = (end - start) / step;
  if (end < start || kLast < kFirst)
    return out;
  out.reserve(int(qMin<qint64>(kLast - kFirst + 1, 10000000)));

  // the worse of two qualities: an overload says more than a fault, a fault
  // more than no number shown, that more than a gap
  auto worse = [](Quality a, Quality b)
  {
    for (Quality q : { Quality::Overload, Quality::Fault, Quality::NoValue, Quality::Stale })
      if (a == q || b == q)
        return q;
    return Quality::Valid;
  };
  // the value at the moment t: the last reading before it (one that comes
  // at t counts from t on), the first one at the start
  auto before = [&](qint64 t)
  {
    const int j = series.lowerBound(t);
    return j > 0 ? j - 1 : j < n && series.at(j).t == t ? j : -1;
  };

  for (qint64 k = kFirst; k <= kLast; ++k)
  {
    GridPoint g;
    g.t = start + k * step;
    if (k == 0)
    {
      // the first step is the value at the start, none before the first reading
      const int j = before(start);
      g.value = j < 0 ? qQNaN() : series.at(j).value;
      g.quality = j < 0 ? Quality::Stale : series.at(j).quality;
      g.limit = j < 0 ? 0 : series.at(j).flags & (SampleFlag::Limit | SampleFlag::State);
    }
    else
    {
      // the mean over (t - step, t], each value weighted with how long it held
      const qint64 a = g.t - step, b = g.t;
      double sum = 0, held = 0;
      Quality q = Quality::Valid;
      double overload = qQNaN();   // the last one in the step, with its sign
      int j = series.holding(a);
      if (j < 0)
      {
        q = Quality::Stale;   // before the first reading: no value
        j = 0;
      }
      for (; j < n && series.at(j).t < b; ++j)
      {
        const RawPoint &p = series.at(j);
        const qint64 until = j + 1 < n ? series.at(j + 1).t : qMax(end, p.t);
        const qint64 from = qMax(p.t, a), to = qMin(until, b);
        if (to <= from)
          continue;
        g.limit |= p.flags & (SampleFlag::Limit | SampleFlag::State);   // a FAIL in the step is not hidden by a PASS
        if (p.gap())
        {
          q = worse(q, p.quality == Quality::Valid ? Quality::Stale : p.quality);
          if (p.quality == Quality::Overload)
            overload = p.value;
        }
        else
        {
          sum += p.value * double(to - from);
          held += double(to - from);
        }
      }
      g.value = held > 0 ? sum / held : q == Quality::Overload ? overload : qQNaN();
      // no value without a reason: the main value went stale
      g.quality = held > 0 || q != Quality::Valid ? q : Quality::Stale;
    }
    out.append(g);
  }
  return out;
}

namespace
{
// what the file says of a point: a number, OL or -OL (the NaN's sign), or a gap
CellState cellState(double value, Quality quality)
{
  if (std::isfinite(value))
    return CellState::Ok;
  if (quality == Quality::Overload)
    return std::signbit(value) ? CellState::NegativeOverload : CellState::Overload;
  if (quality == Quality::NoValue)
    return CellState::NoValue;
  if (quality == Quality::Fault)
    return CellState::Fault;
  return CellState::Gap;
}
}

Recording RecordingSnapshot::toRecording(FileProgress *progress) const
{
  Recording rec;
  rec.meta = meta;
  rec.sampleTimeTenths = sampleTime;
  rec.unit = unit;
  rec.device = device;
  // another meter's series on this time, as if they were this one's
  QList<RecordingSeries> others;
  rec.extra.resize(more.size());
  for (int c = 0; c < more.size(); ++c)
  {
    const RecordingSeries &s = more[c].series;
    rec.extra[c].id = s.id;
    rec.extra[c].unit = s.unit;
    rec.extra[c].device = more[c].device;
    if (!more[c].foreign)
    {
      others << s;
      continue;
    }
    RecordingSeries copy;
    copy.reserve(s.count());
    for (int i = 0; i < s.count(); ++i)
    {
      RawPoint p = s.at(i);
      p.t = qMax<qint64>(0, p.t + more[c].offset);
      copy.append(p);
    }
    others << copy;
  }
  // what the columns do not keep, for a QtDMM recording: from @p shift on, the file's start
  auto addMarks = [this, &rec](qint64 shift)
  {
    QJsonArray shifted;
    for (const Mark &m : marks)
    {
      QJsonObject o = m.json;
      o["t"] = double(qMax<qint64>(0, m.t - shift));
      shifted.append(o);
    }
    if (!shifted.isEmpty())
      rec.meta["marks"] = shifted;
  };
  if (raw)
  {
    // from the reading that holds at the origin on, a row at every reading
    // of any of the values; each value holds until its next one
    const int n = series.count();
    const int first = qMax(0, series.holding(origin));
    qint64 t0 = first < n ? series.at(first).t : 0;
    // several meters on one time base: from the first reading of any of them,
    // the main value may come later (R26-10)
    if (holdOrigin)
      for (const RecordingSeries &s : std::as_const(others))
        if (const int j = qMax(0, s.holding(origin)); j < s.count())
          t0 = qMin(t0, s.at(j).t);
    rec.start = startTime.addMSecs(t0);
    if (n == 0)
      return rec;
    QVector<qint64> times;
    times.reserve(n - first);
    for (int i = first; i < n; ++i)
      times << series.at(i).t;
    for (const RecordingSeries &s : std::as_const(others))
    {
      QVector<qint64> merged;
      merged.reserve(times.size() + s.count());
      int i = 0, j = qMax(0, s.lowerBound(t0));
      while (i < times.size() || j < s.count())
      {
        const qint64 t = j >= s.count() || (i < times.size() && times[i] <= s.at(j).t) ? times[i] : s.at(j).t;
        merged << t;
        while (i < times.size() && times[i] == t)
          ++i;
        while (j < s.count() && s.at(j).t == t)
          ++j;
      }
      times = merged;
    }
    rec.values.reserve(times.size());
    rec.states.reserve(times.size());
    rec.times.reserve(times.size());
    for (qint64 t : std::as_const(times))
    {
      if (!FileProgress::row(progress, rec.values.size(), times.size()))
        return rec;
      // the last of the readings at this time
      const int at = series.holding(t);
      if (at < 0 && t < series.first().t)
      {
        // before its first reading: a gap, as on the grid
        rec.values << qQNaN();
        rec.states << cellState(qQNaN(), Quality::Stale);
        rec.limits << 0u;
      }
      else
      {
        const RawPoint &p = series.at(qMax(0, at));
        rec.values << p.value;
        rec.states << cellState(p.value, p.quality);
        rec.limits << (p.flags & (SampleFlag::Limit | SampleFlag::State));
      }
      rec.times << t - t0;
      for (int c = 0; c < others.size(); ++c)
      {
        const int j = others[c].holding(t);
        rec.extra[c].values << (j < 0 ? qQNaN() : others[c].at(j).value);
        rec.extra[c].states << (j < 0 ? CellState::None : cellState(others[c].at(j).value, others[c].at(j).quality));
        rec.extra[c].limits << (j < 0 ? 0u : others[c].at(j).flags & (SampleFlag::Limit | SampleFlag::State));
      }
    }
    addMarks(t0);
    return rec;
  }
  const bool asLoaded = loadedGrid > 0 && loadedGrid == sampleTime;
  // from the first reading of any of them on, as with every reading, unless
  // a mark is before it; what is kept from a later origin on has its steps
  qint64 start = 0;
  if (!asLoaded && origin == 0 && !series.isEmpty())
  {
    start = series.first().t;
    if (holdOrigin)
      for (const RecordingSeries &s : std::as_const(others))
        start = qMin(start, s.first().t);
    for (const Mark &m : marks)
      start = qBound<qint64>(0, m.t, start);
  }
  const QVector<GridPoint> steps = gridOf(series, sampleTime, start);
  const qint64 shift = steps.isEmpty() ? 0 : steps.first().t;
  rec.start = startTime.addMSecs(shift);
  rec.values.reserve(steps.size());
  rec.states.reserve(steps.size());
  for (const GridPoint &g : steps)
  {
    rec.values << g.value;
    rec.states << cellState(g.value, g.quality);
    rec.limits << g.limit;
  }
  // the other values on the same steps; a step before one began (all of it
  // before its first reading) has none, nor has a row a loaded file had
  // without it (gridOf() gives its rows as they were)
  for (int c = 0; c < others.size(); ++c)
  {
    const RecordingSeries &s = others[c];
    if (!FileProgress::step(progress, c + 1, others.size() + 1))
      return rec;
    const QVector<GridPoint> own = gridOf(s, sampleTime, start);
    RecordingColumn &col = rec.extra[c];
    col.values.reserve(steps.size());
    col.states.reserve(steps.size());
    int j = 0;
    for (const GridPoint &g : steps)
    {
      while (j < own.size() && own[j].t < g.t)
        ++j;
      // the step ends at g.t: one that ends when the value comes has none
      // of it (but the first, the value at the start)
      const bool begun = asLoaded || s.first().t < g.t || s.first().t == start;
      const bool there = begun && j < own.size() && own[j].t == g.t;
      col.values << (there ? own[j].value : qQNaN());
      col.states << (there ? cellState(own[j].value, own[j].quality) : CellState::None);
      col.limits << (there ? own[j].limit : 0u);
    }
  }
  addMarks(shift);
  return rec;
}
