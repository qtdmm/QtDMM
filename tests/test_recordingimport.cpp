// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RecordingImport: a recording read in a thread of its own - the same as
// read directly, the event loop free meanwhile, cancelled while it reads
// and while it makes the series, a file that is none, one at a time, the
// importer deleted while it runs.

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QSet>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <memory>

#include "recording/recordingimport.h"
#include "testutil.h"

namespace
{
using Loaded = std::shared_ptr<const RecordingStore::Loaded>;

/// @p rows of the meter "Sim A" with a value 2, and of "Sim B", which began later.
Recording recording(int rows)
{
  Recording r;
  r.start = QDateTime(QDate(2026, 12, 1), QTime(8, 0));
  r.unit = "V";
  r.device = "Sim A";
  r.extra.resize(2);
  r.extra[0].device = "Sim A";
  r.extra[0].id = 1;
  r.extra[0].unit = "A";
  r.extra[1].device = "Sim B";
  r.extra[1].unit = "Hz";
  for (int i = 0; i < rows; ++i)
  {
    r.times << qint64(i) * 70 + i % 3;   // off the grid
    const bool over = i % 100 == 99;
    r.values << (over ? qQNaN() : std::sin(i * 0.01));
    r.states << (over ? CellState::Overload : CellState::Ok);
    r.extra[0].values << i * 0.5;
    r.extra[0].states << CellState::Ok;
    r.extra[1].values << (i < 10 ? qQNaN() : i);
    r.extra[1].states << (i < 10 ? CellState::None : CellState::Ok);
  }
  r.meta["marks"] = QJsonArray{ QJsonObject{ { "t", 700 }, { "color", "#ff1e90ff" }, { "name", "here" }, { "kind", "note" } } };
  return r;
}

bool same(const RecordingSeries &a, const RecordingSeries &b)
{
  bool equal = a.count() == b.count() && a.id == b.id;
  for (int i = 0; equal && i < a.count(); ++i)
    equal = a.at(i).t == b.at(i).t && a.at(i).quality == b.at(i).quality && a.at(i).flags == b.at(i).flags
            && (a.at(i).value == b.at(i).value || (std::isnan(a.at(i).value) && std::isnan(b.at(i).value)));
  return equal;
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir dir;
  const auto file = [&dir](const char *name) { return dir.filePath(name); };
  QString error;

  for (const char *name : { "small.csv", "small.qtdmm-rec" })
  {
    check(RecordingFile::writeAny(recording(5000), file(name), &error), "written: " + error);
    const auto rec = RecordingFile::read(file(name), &error);
    check(rec.has_value(), "read directly: " + error);
    if (!rec)
      continue;
    RecordingStore direct;
    direct.load(RecordingFile::devicePart(*rec, rec->device));
    RecordingImport importer;
    Loaded got;
    int calls = 0;
    check(importer.start(file(name), [&](const Loaded &loaded, const QString &) { got = loaded; ++calls; }) && calls == 0, "started");
    check(!importer.start(file(name), [&calls](const Loaded &, const QString &) { calls += 100; }), "a second one is refused");
    check(waitFor([&] { return !importer.running(); }, 20000) && got && calls == 1, QString("%1: read, said once").arg(name));
    if (!got)
      continue;
    RecordingStore store;
    int loaded = 0;
    QObject::connect(&store, &RecordingStore::loaded, &store, [&loaded] { ++loaded; });
    store.load(*got);
    check(loaded == 1 && store.count() == 5000 && same(store.series(), direct.series()) && store.unit() == "V", QString("%1: the same values").arg(name));
    check(store.extraCount() == 1 && same(store.extra(0), direct.extra(0)) && store.extra(0).unit == "A", "value 2, not the other meter's");
    check(store.marks().size() == 1 && store.marks().first().name == "here" && store.startDateTime() == direct.startDateTime(), "the mark, the start");
    check(!store.dirty() && store.state() == RecordingStore::View && store.sampleTime() == direct.sampleTime(), "a file viewed");
  }

  // a large one: the event loop goes on, the percent go up; cancelled at any point
  for (const char *name : { "large.csv", "large.qtdmm-rec" })
  {
    RecordingFile::writeAny(recording(60000), file(name), &error);
    RecordingImport importer;
    qint64 longest = 0;
    QElapsedTimer gap, whole;
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &tick, [&] { longest = qMax(longest, gap.restart()); });
    tick.start(5);
    gap.start();
    whole.start();
    Loaded got;
    QSet<int> seen;
    int last = 0;
    bool falls = false;
    importer.start(file(name), [&got](const Loaded &loaded, const QString &) { got = loaded; });
    check(waitFor([&]
    {
      falls = falls || (importer.running() && importer.percent() < last);
      last = importer.percent();
      seen << last;
      return !importer.running();
    }, 60000) && got && got->series.count() == 60000, QString("%1: read").arg(name));
    check(longest < qMax<qint64>(100, whole.elapsed() / 2), QString("the event loop goes on: %1 of %2 ms").arg(longest).arg(whole.elapsed()));
    // the last look before the end may come well before 100 on a fast runner
    // (FreeBSD CI): half way is enough to say it went on
    check(seen.size() > 10 && !falls && *std::max_element(seen.cbegin(), seen.cend()) >= 50,
          QString("%1: %2 steps, %3 at most").arg(name).arg(seen.size()).arg(*std::max_element(seen.cbegin(), seen.cend())));
    for (const int from : { 0, 30, 94 })
    {
      qInfo() << name << "cancelled from" << from;
      QString why = "none";
      Loaded none = got;
      importer.start(file(name), [&](const Loaded &loaded, const QString &text) { none = loaded; why = text; });
      while (importer.running() && importer.percent() < from)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
      importer.cancel();
      check(waitFor([&] { return !importer.running(); }, 20000) && ((!none && why.isEmpty()) || (from > 90 && none)),
            QString("%1 cancelled from %2 % on: nothing, no error \"%3\"").arg(name).arg(from).arg(why));
    }
  }

  // no recording; deleted while it reads
  {
    QFile bad(file("bad.csv"));
    check(bad.open(QIODevice::WriteOnly) && bad.write("a;b;c\n1;2;3\n") > 0, "another CSV");
    bad.close();
    RecordingImport importer;
    QString why;
    Loaded got;
    importer.start(file("bad.csv"), [&](const Loaded &loaded, const QString &text) { got = loaded; why = text; });
    check(waitFor([&] { return !importer.running(); }, 20000) && !got && !why.isEmpty(), "no recording: " + why);
    bool called = false;
    auto gone = std::make_unique<RecordingImport>();
    gone->start(file("large.csv"), [&called](const Loaded &, const QString &) { called = true; });
    QElapsedTimer whole;
    whole.start();
    gone.reset();
    check(!called, QString("deleted while it reads: cancelled after %1 ms").arg(whole.elapsed()));
    // cancelled while the series are made
    FileProgress progress;
    progress.cancel();
    check(RecordingStore::prepared(recording(3000), &progress).series.count() == 0, "cancelled: no series");
  }

  if (failed == 0)
    qInfo() << "All recording import tests passed.";
  return failed == 0 ? 0 : 1;
}
