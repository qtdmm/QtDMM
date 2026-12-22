// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RecordingExport: a recording written in a thread of its own - the same
// file as written directly, the event loop free meanwhile, what comes
// during it neither in the file nor counted as saved, a failure said, one
// at a time, its stores gone or the exporter deleted while it runs.

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QPushButton>
#include <QToolButton>

#include <algorithm>
#include <cmath>
#include <memory>

#include "core/devicelibrary.h"
#include "core/outputregistry.h"
#include "recording/recordingexport.h"
#include "logic/simrelaynode.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "ui/dialogs/exportwaitdlg.h"
#include "ui/instancewidget.h"
#include "testutil.h"

namespace
{
QByteArray bytes(const QString &path)
{
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

Reading reading(double value, qint64 t, int id = 0)
{
  Reading r;
  r.id = id;
  r.value = value;
  r.text = QString::number(value);   // none: a display that is off
  r.t = t;
  r.msecs = t;
  r.baseUnit = id ? "A" : "V";
  r.port.quantity = id ? Quantity::Current : Quantity::Voltage;
  return r;
}

/// A store on a clock of its own, recording.
struct Bench
{
  explicit Bench(int readings, qint64 start = 1000) : now(start)
  {
    store.setClock([this] { return now; }, [this] { return QDateTime::fromMSecsSinceEpoch(1790000000000LL + now); });
    store.setSampleTime(1);
    store.setUnit("V");
    store.start();
    more(readings);
  }
  void more(int readings)
  {
    for (int i = 0; i < readings; ++i)
    {
      now += 50;
      store.setReading(reading(std::sin(++count * 0.01), now));
      store.setReading(reading(count * 0.001, now, 1));
    }
  }
  RecordingExport::Job job(const QString &path, bool raw = true)
  {
    RecordingExport::Job j;
    j.snapshot = store.snapshot(raw, { 0 }, {}, "Sim A");
    j.path = path;
    j.add(&store);
    return j;
  }
  qint64 now;
  int count = 0;
  RecordingStore store;
};
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  QTemporaryDir dir;
  const auto file = [&dir](const char *name) { return dir.filePath(name); };

  // the same as written directly, with every reading and on the grid
  {
    Bench a(300), b(200, 3000);
    b.store.stop();
    a.store.addNote(2000, "here", "");
    a.store.stop();
    const QList<RecordingStore::Foreign> foreign{ { &b.store, 0, "Sim B" }, { &b.store, 1, "Sim B" } };
    for (const bool raw : { true, false })
    {
      const QString direct = file(raw ? "direct.csv" : "directgrid.csv"), background = file(raw ? "thread.csv" : "threadgrid.csv");
      RecordingExport::Job job;
      job.snapshot = a.store.snapshot(raw, { 0 }, foreign, "Sim A");
      job.path = background;
      job.add(&a.store);
      check(a.store.dirty() == raw, "saved by the direct export before only");
      RecordingExport exporter;
      int calls = 0;
      bool good = false;
      check(exporter.start(job, [&](bool ok, const QString &) { ++calls; good = ok; }) && exporter.running(), "started");
      check(calls == 0, "not written before the event loop runs");
      check(waitFor([&] { return !exporter.running(); }, 20000) && calls == 1 && good, "written, said once");
      check(!a.store.dirty(), "saved");
      check(a.store.write(direct, nullptr, raw, { 0 }, foreign, "Sim A"), "written directly");
      check(!bytes(direct).isEmpty() && bytes(direct) == bytes(background), QString("the same file, raw %1").arg(raw));
      // Sim B began 2 s later: its first value comes in the row at 2 s (a
      // step of the grid later, which is the mean before it)
      const Recording rec = a.store.toRecording(raw, { 0 }, foreign, "Sim A");
      const RecordingColumn other = rec.extra.value(1);
      check(rec.extra.size() == 3, "a value of its own, two of Sim B");
      const int row = int(other.states.indexOf(CellState::Ok));
      check(row > 0 && other.device == "Sim B" && qAbs(rec.timeAt(row) - 2000) <= (raw ? 0 : 100),
            QString("Sim B at its time: from %1 ms on").arg(row < 0 ? -1 : rec.timeAt(row)));
      check(bytes(background).contains("Sim B: value") && bytes(background).contains("here"), "with the other meter and the note");
    }
  }

  // recording on while it is written: neither in the file nor saved
  {
    Bench a(400);
    const QString direct = file("before.csv"), background = file("during.csv");
    RecordingExport::Job job = a.job(background);
    a.store.write(direct, nullptr, true, { 0 }, {}, "Sim A");
    a.more(1);
    RecordingExport exporter;
    exporter.start(job, {});
    a.more(100);
    check(waitFor([&] { return !exporter.running(); }, 20000) && bytes(background) == bytes(direct), "as it was at the start");
    check(a.store.dirty(), "what came since is not saved");
    // stopped, exported, begun anew: the new one is not saved either
    a.store.stop();
    exporter.start(a.job(file("old.csv")), {});
    a.store.start();
    a.more(3);
    check(waitFor([&] { return !exporter.running(); }, 20000) && a.store.dirty(), "a new recording is not the one written");
  }

  // the event loop goes on while a large one is written; one at a time
  {
    Bench a(60000);
    a.store.stop();
    RecordingExport exporter;
    int refused = 0;
    qint64 longest = 0;
    int ticks = 0;
    QElapsedTimer gap;
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &tick, [&]
    {
      longest = qMax(longest, gap.restart());
      ++ticks;
    });
    tick.start(5);
    gap.start();
    QElapsedTimer whole;
    whole.start();
    check(exporter.start(a.job(file("large.qtdmm-rec")), {}), "large: started");
    const qint64 starting = whole.elapsed();
    if (!exporter.start(a.job(file("second.csv")), [&refused](bool, const QString &) { ++refused; }))
      ++refused;
    check(waitFor([&] { return !exporter.running(); }, 60000), "large: written");
    const qint64 took = whole.elapsed();
    check(ticks > 3 && longest < qMax<qint64>(100, took / 2) && starting < qMax<qint64>(50, took / 4),
          QString("the event loop goes on: %1 ms in all, %2 ms to start, %3 ms the longest pause").arg(took).arg(starting).arg(longest));
    check(refused == 1 && !QFile::exists(file("second.csv")), "a second one is refused meanwhile");
    bool next = false;
    exporter.start(a.job(file("third.csv")), [&](bool ok, const QString &)
    {
      check(ok && !exporter.running(), "done: the next may start from here");
      exporter.start(a.job(file("fourth.csv")), [&next](bool good, const QString &) { next = good; });
    });
    check(waitFor([&] { return next; }, 60000) && QFile::exists(file("fourth.csv")), "started from done");
  }

  // cancelled: no file, or the old one; nothing saved, no error said
  for (const char *name : { "cancel.csv", "cancel.qtdmm-rec", "cancel.xlsx", "cancel.ods", "cancel.labplot.csv" })
  {
    static Bench a(60000);
    if (a.store.state() == RecordingStore::Record)
      a.store.stop();
    QFile old(file(name));
    check(old.open(QIODevice::WriteOnly) && old.write("old") == 3, "an old file");
    old.close();
    for (const int from : { 0, 20, 60 })
    {
      qInfo() << name << "cancelled from" << from;
      RecordingExport exporter;
      bool good = true;
      QString why = "none";
      QList<int> seen;
      QObject::connect(&exporter, &RecordingExport::progressed, &exporter, [&seen](int percent) { seen << percent; });
      exporter.start(a.job(file(name)), [&](bool ok, const QString &error) { good = ok; why = error; });
      QElapsedTimer soon;
      while (exporter.running() && exporter.percent() < from)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
      const int at = exporter.percent();
      soon.start();
      exporter.cancel();
      check(waitFor([&] { return !exporter.running(); }, 20000) && !good && why.isEmpty(),
            QString("%1 cancelled at %2 %: said so, no error \"%3\"").arg(name).arg(at).arg(why));
      check(at >= from && at < 100, QString("%1: %2 % reached: %3").arg(name).arg(from).arg(at));
      check(bytes(file(name)) == "old" && a.store.dirty(), QString("%1 cancelled: the old file stays, not saved").arg(name));
      check(std::is_sorted(seen.cbegin(), seen.cend()), "the percent only go up");
    }
    check(QDir(dir.path()).entryList({ QString(name) + "?*" }).isEmpty(), "nothing left beside it");
  }

  // the percent up to the end
  {
    Bench a(60000);
    a.store.stop();
    for (const char *name : { "all.csv", "all.qtdmm-rec", "all.xlsx" })
    {
      RecordingExport exporter;
      QElapsedTimer took;
      took.start();
      exporter.start(a.job(file(name)), {});
      QSet<int> seen;
      int said = 0;
      QObject::connect(&exporter, &RecordingExport::progressed, &exporter, [&said] { ++said; });
      check(waitFor([&] { seen << exporter.percent(); return !exporter.running(); }, 60000) && seen.size() > 5
              && *std::max_element(seen.cbegin(), seen.cend()) >= 80,
            QString("%1: %2 steps").arg(name).arg(seen.size()));
      // progressed() looks every 100 ms: a job done sooner (a fast runner,
      // FreeBSD CI) may not say it at all
      check(said > 0 || took.elapsed() < 300, QString("%1: said %2 times in %3 ms").arg(name).arg(said).arg(took.elapsed()));
    }
  }

  // the dialog that waits: cancel, and the emergency off while outputs are open
  {
    Bench a(60000);
    a.store.stop();
    RecordingExport exporter;
    bool good = true;
    ExportWaitDialog dialog(&exporter);
    dialog.show();
    check(!dialog.emergencyStopKey()->isVisible(), "no outputs, no E-Stop");
    SimRelayNode node;
    OutputRegistry::instance().add(node.relayCard());
    check(dialog.emergencyStopKey()->isVisible(), "a relay card opened: E-Stop");
    int stops = 0;
    QObject::connect(&dialog, &ExportWaitDialog::emergencyOff, &dialog, [&stops] { ++stops; });
    dialog.emergencyStopKey()->click();
    QTest::keyClick(&dialog, Qt::Key_Escape);
    QTest::keyClick(&dialog, Qt::Key_Return);
    dialog.close();
    check(stops == 1 && dialog.isVisible() && dialog.cancelKey()->isEnabled(), "E-Stop pressed; Esc, Enter and X do nothing");
    // only now: a fast machine is done before a dialog has shown
    exporter.start(a.job(file("waited.csv")), [&good](bool ok, const QString &) { good = ok; });
    dialog.cancelKey()->click();
    check(!dialog.cancelKey()->isEnabled() && waitFor([&] { return !exporter.running(); }, 20000) && !good
            && !QFile::exists(file("waited.csv")), "cancelled from the dialog");
    OutputRegistry::instance().remove(node.relayCard());
  }

  // it fails: said why, nothing saved, no file
  {
    Bench a(10);
    a.store.stop();
    RecordingExport exporter;
    QString why;
    bool good = true;
    exporter.start(a.job(file("no/such/folder.csv")), [&](bool ok, const QString &error) { good = ok; why = error; });
    check(waitFor([&] { return !exporter.running(); }, 20000) && !good && !why.isEmpty() && a.store.dirty(), "a failure: " + why);
  }

  // the meter closed meanwhile; the exporter deleted meanwhile
  {
    auto a = std::make_unique<Bench>(20000);
    a->store.stop();
    RecordingExport exporter;
    bool good = false;
    exporter.start(a->job(file("closed.csv")), [&good](bool ok, const QString &) { good = ok; });
    a.reset();
    check(waitFor([&] { return !exporter.running(); }, 20000) && good && bytes(file("closed.csv")).count('\n') == 20001,
          "the store gone: written all the same");
    Bench b(20000);
    bool called = false;
    auto gone = std::make_unique<RecordingExport>();
    gone->start(b.job(file("deleted.csv")), [&called](bool, const QString &) { called = true; });
    gone.reset();
    check(bytes(file("deleted.csv")).count('\n') == 20001 && !called, "the exporter deleted: the file is whole, done not called");
  }

  // the window asks what is not saved while a client saves it
  // (QTDMM:RECord:SAVE): it waits for that, and does not ask for nothing
  {
    DeviceLibrary lib(dir.path());
    const QString id = lib.add("Sim A", { { "DMM/model", "QtDMM Simulated meter" }, { "Port settings/device", "calc V/DC 1" } });
    DeviceSession session;
    session.setConfigDir(dir.path());
    InstanceWidget window("win", dir.path(), &session);
    MeterController *ctl = session.open(id);
    if (!ctl)
      return 1;
    ctl->connectMeter(false);
    ctl->setSaveDir(dir.path());
    RecordingStore *store = ctl->recorder();
    store->start();
    const qint64 now = Sample::now();
    for (int i = 0; i < 20000; ++i)
      store->setReading(reading(i, now + i));
    store->stop();
    check(window.unsavedRecordings().size() == 1, "one recording not saved");
    QString answer = "none";
    ctl->saveRecording("client.xlsx", true, [&answer](const QString &error) { answer = error; });
    check(session.savingRecording() && window.unsavedRecordings().isEmpty() && answer.isEmpty()
            && QFile::exists(file("client.xlsx")) && !session.savingRecording(),
          "the window waits for a client's save: " + answer);
  }

  if (failed == 0)
    qInfo() << "All recording export tests passed.";
  return failed == 0 ? 0 : 1;
}
