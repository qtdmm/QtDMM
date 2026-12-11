// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A full disk: the old file stays and the writer says so, for every kind of
// file QtDMM writes (R27-02). A limit on the size of a file stands for the
// full disk: write() stores what fits and gives that number, as there.

#include <QtGlobal>

#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "core/safefile.h"
#include "core/workspacefile.h"
#include "recording/readingsmodel.h"
#include "recording/recordingfile.h"
#include "recording/recordingstore.h"
#include "recording/resulttable.h"
#include "testutil.h"
#include "ui/views/basketwidget.h"

namespace
{
QByteArray content(const QString &path)
{
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray noise(int size)
{
  QByteArray out;
  quint32 x = 1;
  while (out.size() < size)
    out += char((x = x * 1664525u + 1013904223u) >> 24);
  return out;
}
}

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  const QDir dir(tmp.path());
  const QString plain = dir.filePath("plain");
  QString why;
  check(SafeFile::write(plain, "old", &why) && content(plain) == "old" && why.isEmpty(), "a file written: " + why);
  check(SafeFile::write(plain, "new") && content(plain) == "new", "... replaced");
  check(!SafeFile::write(dir.filePath("none/x"), "x", &why) && !why.isEmpty(), "no such folder: " + why);

#ifdef Q_OS_UNIX
  // more than fits, also packed
  Recording rec;
  rec.start = QDateTime(QDate(2026, 12, 11), QTime(8, 0));
  rec.unit = "V";
  const QByteArray random = noise(40000);
  for (int i = 0; i < 20000; ++i)
  {
    rec.values << (uchar(random[i]) * 256 + uchar(random[i + 20000])) / 1000.0;
    rec.states << CellState::Ok;
  }
  WorkspaceFile bench;
  bench.name = "Bench";
  bench.thumbnail = noise(60000);
  ResultTable table;
  table.setColumns({ "U[V]" });
  for (int i = 0; i < 10000; ++i)
    table.addRow({ rec.values[i] });
  RecordingStore store;
  store.setReadingCapacity(5000);
  QList<LoggedReading> rows;
  for (int i = 0; i < 5000; ++i)
  {
    LoggedReading r;
    r.when = rec.start.toMSecsSinceEpoch() + i;
    r.value = 1.2345;
    r.text = "1.2345";
    rows << r;
  }
  store.logRows(rows);
  ReadingsModel model;
  model.setStore(&store);
  const QString project = dir.filePath("project");
  QDir().mkpath(project);
  SafeFile::write(project + "/data.bin", noise(60000));

  struct Kind
  {
    QString name;
    std::function<bool(const QString &, QString *)> write;
  };
  const QList<Kind> kinds{
    { "plain.bin", [&](const QString &p, QString *e) { return SafeFile::write(p, random, e); } },
    { "r.csv", [&](const QString &p, QString *e) { return RecordingFile::writeAny(rec, p, e); } },
    { "r.qtdmm-rec", [&](const QString &p, QString *e) { return RecordingFile::writeAny(rec, p, e); } },
    { "r.labplot.csv", [&](const QString &p, QString *e) { return RecordingFile::writeAny(rec, p, e); } },
    { "r.xlsx", [&](const QString &p, QString *e) { return RecordingFile::writeAny(rec, p, e); } },
    { "r.ods", [&](const QString &p, QString *e) { return RecordingFile::writeAny(rec, p, e); } },
    { "bench.qtdmm", [&](const QString &p, QString *e) { return bench.write(p, e); } },
    { "table.csv", [&](const QString &p, QString *e) { return table.save(p, e); } },
    { "readings.csv", [&](const QString &p, QString *e) { return model.write(p, e); } },
    { "p.qtdmm-project", [&](const QString &p, QString *e) { return BasketWidget::exportProject(project, p, e); } },
  };
  for (const Kind &k : kinds)
  {
    why.clear();
    const QString path = dir.filePath(k.name);
    check(k.write(path, &why) && QFileInfo(path).size() > 20000, k.name + ": fits: " + why);
    SafeFile::write(path, "the old file");
  }
  std::signal(SIGXFSZ, SIG_IGN);
  rlimit limit{};
  getrlimit(RLIMIT_FSIZE, &limit);
  const rlimit before = limit;
  limit.rlim_cur = 12000;
  setrlimit(RLIMIT_FSIZE, &limit);
  QStringList wrong;
  for (const Kind &k : kinds)
  {
    why.clear();
    const bool said = k.write(dir.filePath(k.name), &why);
    if (said || why.isEmpty() || content(dir.filePath(k.name)) != "the old file")
      wrong << QString("%1 (%2, \"%3\", %4 bytes)").arg(k.name, said ? "written" : "refused", why).arg(QFileInfo(dir.filePath(k.name)).size());
  }
  setrlimit(RLIMIT_FSIZE, &before);
  check(wrong.isEmpty(), "a full disk: the old file stays, and it is said: " + wrong.join("; "));
#endif

  if (failed == 0)
    qInfo() << "All tests of writing files passed.";
  return failed == 0 ? 0 : 1;
}
