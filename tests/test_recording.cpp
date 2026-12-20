// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RecordingFile: the recorder's CSV formats without any widget. Reads the
// fixtures under tests/data/graph, checks the derived sample time, unit
// scaling (µ and the older ASCII u), the legacy tab format, round trips and
// the error paths.

#include <ctime>
#include <QtCore>
#include <QJsonArray>
#include <QJsonObject>

#include "recording/labplotproject.h"
#include "recording/recordingfile.h"
#include "recording/zipfile.h"
#include "core/sampletypes.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  if (argc != 2)
  {
    qCritical() << "usage: test_recording <tests/data/graph>";
    return 1;
  }
  const QString dataDir = QString::fromLocal8Bit(argv[1]);
  QTemporaryDir tmp;

  // --- 1. every fixture reads, with a plausible sample time ---
  for (const char *name : {"legacy.txt", "legacy_nan.txt", "new_dpoint.csv", "new_komma_ms.csv", "new_larger.csv"})
  {
    QString err;
    const auto rec = RecordingFile::read(dataDir + "/" + name, &err);
    check(rec.has_value(), QString("%1 reads (%2)").arg(name, err));
    if (rec)
    {
      check(!rec->values.isEmpty() && rec->start.isValid(), QString("%1: values and start").arg(name));
      check(rec->sampleTimeTenths >= 1, QString("%1: sample time >= 1").arg(name));
      check(!rec->unit.isEmpty(), QString("%1: has a unit").arg(name));
    }
  }

  // --- 2. new_larger.csv: 272 rows over ~54 s -> 2 tenths, start from the first row ---
  {
    const auto rec = RecordingFile::read(dataDir + "/new_larger.csv");
    check(rec && rec->sampleTimeTenths == 2, QString("sample time 0.2 s (got %1)").arg(rec ? rec->sampleTimeTenths : -1));
    check(rec && rec->start == QDateTime(QDate(2025, 8, 11), QTime(10, 25, 22, 289)), "start = first timestamp");
    check(rec && qFuzzyCompare(rec->values[0], 0.0327), "first value");
  }

  // --- 3. legacy: one row per second -> 10 tenths, nan -> 0 ---
  {
    const auto rec = RecordingFile::read(dataDir + "/legacy.txt");
    check(rec && rec->sampleTimeTenths == 10, "legacy: 1 s sample time");
    const auto nan = RecordingFile::read(dataDir + "/legacy_nan.txt");
    check(nan.has_value(), "legacy with nan reads");
    if (nan)
    {
      // old QtDMM wrote an overload as nan: it is a gap again, not a 0
      check(std::count_if(nan->values.cbegin(), nan->values.cend(), [](double v) { return std::isnan(v); }) == 17,
            "nan stays a gap");
      check(nan->values.size() == 47 && nan->values[6] == 0.011452, "the values around the gaps stay");
    }
  }

  // --- 4. units: values come back in the base unit, µ and u alike; a
  //        different prefix in a later row is scaled ---
  auto writeCsv = [&](const QString &name, const QString &body)
  {
    const QString path = tmp.path() + "/" + name;
    QFile f(path);
    check(f.open(QIODevice::WriteOnly | QIODevice::Text), "temp file opens for writing");
    QTextStream(&f) << "timestamp;time (s);value;unit\n" << body;
    return path;
  };
  for (const QString &micro : {QString::fromUtf8("µ"), QString("u")})
  {
    const auto rec = RecordingFile::read(writeCsv("micro.csv",
      "2026-01-01T00:00:00,000;0;2.5;" + micro + "A\n2026-01-01T00:00:01,000;1;1.5;mA\n2026-01-01T00:00:02,000;2;3;A\n"));
    check(rec && rec->unit == "A", "micro: unit A");
    check(rec && qFuzzyCompare(rec->values[0], 2.5e-6), "micro " + micro + ": 2.5e-6 A");
    check(rec && qFuzzyCompare(rec->values[1], 1.5e-3), "milli row scaled");
    check(rec && qFuzzyCompare(rec->values[2], 3.0), "base row unscaled");
  }

  // --- 5. write -> read round trip, and the written text itself ---
  {
    Recording rec;
    rec.start = QDateTime(QDate(2026, 9, 21), QTime(14, 3, 5, 250));
    rec.sampleTimeTenths = 5;
    rec.unit = "V";
    rec.values = {0.0327, 1234.5, 2.5e-6, -0.5};
    const QString path = tmp.path() + "/out.csv";
    QString err;
    check(RecordingFile::write(rec, path, &err), "write succeeds: " + err);
    QFile f(path);
    check(f.open(QIODevice::ReadOnly | QIODevice::Text), "written file opens");   // Text: the file has \r\n on Windows
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
    check(lines.size() == 5 && lines[0] == "timestamp;time (s);value;unit;status", "header and four rows");
    check(lines.size() > 2 && lines[2].startsWith("2026-09-21T14:03:05,750;0.5;"), "second row 0.5 s later: " + (lines.size() > 2 ? lines[2] : ""));
    check(lines.size() > 2 && lines[2].endsWith(";kV;ok"), "1234.5 V written with the k prefix: " + (lines.size() > 2 ? lines[2] : ""));
    check(lines.size() > 3 && lines[3].endsWith(QString::fromUtf8(";µV;ok")), "2.5e-6 V written as µV");
    const auto back = RecordingFile::read(path, &err);
    check(back.has_value(), "round trip reads: " + err);
    if (back)
    {
      check(back->start == rec.start && back->sampleTimeTenths == 5 && back->unit == "V", "round trip: start, sample time, unit");
      check(back->values.size() == 4, "round trip: four values");
      for (int i = 0; i < qMin(4, back->values.size()); ++i)
        check(std::fabs(back->values[i] - rec.values[i]) <= 1e-6 * std::fabs(rec.values[i]) + 1e-12,
              QString("round trip value %1: %2 vs %3").arg(i).arg(back->values[i]).arg(rec.values[i]));
    }
  }

  // --- 5b. the status: OL, -OL and a gap apart, an old file without it
  //          reads nan as a gap; a status that does not fit is no file ---
  {
    const QString path = tmp.path() + "/status.csv";
    QFile f(path);
    check(f.open(QIODevice::WriteOnly | QIODevice::Text), "status file opens");
    QTextStream(&f) << "timestamp;time (s);value;unit;status;value 2;unit 2;status 2\n"
                       "2026-01-01T00:00:00,000;0;1;V;ok;;;\n"
                       "2026-01-01T00:00:01,000;1;nan;V;OL;25;A;ok\n"
                       "2026-01-01T00:00:02,000;2;nan;V;-OL;nan;A;gap\n"
                       "2026-01-01T00:00:03,000;3;nan;V;gap;1.5;mA;ok\n";
    f.close();
    QString err;
    const auto rec = RecordingFile::read(path, &err);
    check(rec && rec->values.size() == 4, "status: reads: " + err);
    if (rec)
    {
      check(rec->stateAt(0) == CellState::Ok && rec->stateAt(1) == CellState::Overload
              && rec->stateAt(2) == CellState::NegativeOverload && rec->stateAt(3) == CellState::Gap,
            "status: ok, OL, -OL, gap");
      check(std::signbit(rec->values[2]) && !std::signbit(rec->values[1]), "status: the NaN of -OL is negative");
      check(rec->extra.size() == 1 && rec->extra[0].unit == "A" && rec->extra[0].states.size() == 4
              && rec->extra[0].states[0] == CellState::None && rec->extra[0].states[2] == CellState::Gap,
            "status: value 2 with its unit, empty in the first row");
      // another unit in a later row of the column: scaled as the main value is
      check(rec->extra.size() == 1 && rec->extra[0].values.value(3) == 1.5e-3, "status: a later prefix scaled");
      const QString out = tmp.path() + "/status_out.csv";
      check(RecordingFile::write(*rec, out, &err), "status: write: " + err);
      QFile o(out);
      check(o.open(QIODevice::ReadOnly | QIODevice::Text), "status: written file opens");
      const QStringList lines = QString::fromUtf8(o.readAll()).split('\n', Qt::SkipEmptyParts);
      check(lines.value(3).endsWith(QString::fromUtf8(";nan;V;-OL;nan;A;gap")) && lines.value(1).endsWith(";1;V;ok;;;"),
            "status: written again: " + lines.join(" | "));
    }
    // only value 3 exported, and a value with an exponent (R14-03, R14-07)
    const QString threePath = tmp.path() + "/three.csv";
    QFile t(threePath);
    check(t.open(QIODevice::WriteOnly | QIODevice::Text), "value 3 file opens");
    QTextStream(&t) << "timestamp;time (s);value;unit;status;value 3;unit 3;status 3\n"
                       "2026-01-01T00:00:00,000;0;5.55111512313e-17;V;ok;2;A;ok\n";
    t.close();
    const auto three = RecordingFile::read(threePath, &err);
    check(three && three->extra.size() == 1 && three->extra[0].id == 2 && std::fabs(three->values.value(0)) < 1e-15,
          "value 3 keeps its number, an exponent reads: " + err);
    if (three)
    {
      const QString out = tmp.path() + "/three_out.csv";
      check(RecordingFile::write(*three, out, &err), "value 3: write: " + err);
      QFile o(out);
      check(o.open(QIODevice::ReadOnly | QIODevice::Text) && QString::fromUtf8(o.readLine()).trimmed().endsWith(";value 3;unit 3;status 3"),
            "value 3: the header says value 3");
    }
    // the limit test's columns at the end: the main value and value 3
    {
      const QString text = "timestamp;time (s);value;unit;status;value 3;unit 3;status 3;limit;limit 3\n"
                           "2026-01-01T00:00:00,000;0;5;V;ok;2;A;ok;PASS;FAIL LO\n"
                           "2026-01-01T00:00:01,000;1;6;V;ok;;;;FAIL HI;\n";
      const QString limitPath = tmp.path() + "/limit.csv";
      QFile lf(limitPath);
      check(lf.open(QIODevice::WriteOnly | QIODevice::Text), "limit file opens");
      QTextStream(&lf) << text;
      lf.close();
      const auto lim = RecordingFile::read(limitPath, &err);
      check(lim && lim->extra.size() == 1 && lim->extra[0].id == 2 && lim->limits.size() == 2
            && lim->limits[0] == SampleFlag::LimitPass && lim->limits[1] == SampleFlag::LimitHigh
            && lim->extra[0].limits.value(0) == SampleFlag::LimitLow && lim->extra[0].limits.value(1) == 0,
            "limit: the verdicts read, by value: " + err);
      if (lim)
      {
        const QString out = tmp.path() + "/limit_out.csv";
        check(RecordingFile::write(*lim, out, &err), "limit: write: " + err);
        QFile o(out);
        check(o.open(QIODevice::ReadOnly | QIODevice::Text) && QString::fromUtf8(o.readAll()) == text.section('\n', 0, 0) + '\n'
              + "2026-01-01T00:00:00,000;0;5;V;ok;2;A;ok;PASS;FAIL LO\n2026-01-01T00:00:01,000;1;6;V;ok;;;;FAIL HI;\n",
              "limit: written as read");
      }
      Recording none;
      none.values = { 1.0 };
      none.unit = "V";
      none.start = QDateTime(QDate(2026, 1, 1), QTime(0, 0));
      none.limits = { 0u };
      const QString out = tmp.path() + "/nolimit.csv";
      QFile o(out);
      check(RecordingFile::write(none, out, &err) && o.open(QIODevice::ReadOnly | QIODevice::Text)
            && QString::fromUtf8(o.readLine()).trimmed() == "timestamp;time (s);value;unit;status",
            "limit: no verdict, no column");
    }
    const auto old = RecordingFile::read(writeCsv("old.csv", "2026-01-01T00:00:00,000;0;nan;V\n2026-01-01T00:00:01,000;1;2;V\n"), &err);
    check(old && old->stateAt(0) == CellState::Gap && old->stateAt(1) == CellState::Ok && old->extra.isEmpty(),
          "status: an old file, nan a gap");
    for (const char *bad : { "2026-01-01T00:00:00,000;0;1;V;OL\n", "2026-01-01T00:00:00,000;0;nan;V;ok\n",
                             "2026-01-01T00:00:00,000;0;1;V;maybe\n", "2026-01-01T00:00:00,000;0;;;\n" })
    {
      const QString p = tmp.path() + "/bad_status.csv";
      QFile b(p);
      check(b.open(QIODevice::WriteOnly | QIODevice::Text), "bad status file opens");
      QTextStream(&b) << "timestamp;time (s);value;unit;status\n" << bad;
      b.close();
      check(!RecordingFile::read(p, &err), QString("status: rejected: %1").arg(bad));
    }
  }

  // --- 6. errors: missing file, header only, garbage, nothing to write ---
  {
    QString err;
    check(!RecordingFile::read(tmp.path() + "/nope.csv", &err) && !err.isEmpty(), "missing file is an error");
    check(!RecordingFile::read(writeCsv("empty.csv", ""), &err) && err.contains("header"), "header only: " + err);
    check(!RecordingFile::read(writeCsv("bad.csv", "this is not a recording\n"), &err) && !err.isEmpty(), "garbage rejected");
    check(!RecordingFile::write(Recording(), tmp.path() + "/none.csv", &err) && !err.isEmpty(), "empty recording is not written");
    // nowhere to write: an error, not "written" (R19-05)
    Recording one;
    one.start = QDateTime::currentDateTime();
    one.sampleTimeTenths = 10;
    one.unit = "V";
    one.values << 1.0;
    one.states << CellState::Ok;
    err.clear();
    check(!RecordingFile::write(one, tmp.path() + "/no/such/dir/x.csv", &err) && !err.isEmpty(), "CSV: no folder, an error");
    err.clear();
    check(!RecordingFile::writeAny(one, tmp.path() + "/no/such/dir/x.qtdmm-rec", &err) && !err.isEmpty(),
          ".qtdmm-rec: no folder, an error");
#ifdef Q_OS_LINUX
    err.clear();
    check(!RecordingFile::write(one, "/dev/full", &err) && !err.isEmpty(), "CSV to /dev/full: an error");
#endif
  }

  // --- 6. writeAny: a spreadsheet by suffix, the CSV otherwise ---
  {
    Recording rec;
    rec.start = QDateTime(QDate(2026, 9, 21), QTime(14, 3, 5, 250));
    rec.sampleTimeTenths = 5;
    rec.unit = "V";
    rec.values = {1.0, 2.0, 3.0};
    QString err;
    check(RecordingFile::writeAny(rec, tmp.filePath("a.xlsx"), &err), "xlsx via writeAny: " + err);
    check(RecordingFile::writeAny(rec, tmp.filePath("a.ods"), &err), "ods via writeAny: " + err);
    check(RecordingFile::writeAny(rec, tmp.filePath("a.csv"), &err), "csv via writeAny: " + err);
    check(QFileInfo(tmp.filePath("a.xlsx")).size() > 1000 && QFile(tmp.filePath("a.xlsx")).open(QIODevice::ReadOnly), "xlsx exists");
    QFile z(tmp.filePath("a.xlsx"));
    check(z.open(QIODevice::ReadOnly), "xlsx opens");
    check(z.read(2) == "PK", "xlsx is a zip");
    QFile c(tmp.filePath("a.csv"));
    check(c.open(QIODevice::ReadOnly | QIODevice::Text), "csv opens");
    check(QString::fromUtf8(c.readLine()).startsWith("timestamp;"), "csv is the csv");
    Recording empty;
    check(!RecordingFile::writeAny(empty, tmp.filePath("e.ods"), &err) && !err.isEmpty(), "empty refuses");
  }

  // --- QtDMM recording: the CSV in a ZIP with meta.json, read back the same ---
  {
    auto rec = RecordingFile::read(dataDir + "/new_larger.csv");
    check(rec.has_value(), "fixture for the QtDMM recording");
    if (rec)
    {
      rec->meta["marks"] = QJsonArray{ QJsonObject{ { "t", 1500.0 }, { "color", "#ffff0000" }, { "name", "Trigger" } } };
      const QString path = tmp.filePath("probe.qtdmm-rec");
      QString err;
      check(RecordingFile::writeAny(*rec, path, &err), "QtDMM recording written: " + err);
      QFile file(path);
      check(file.open(QIODevice::ReadOnly) && file.read(4) == QByteArray("PK\x03\x04", 4), "a ZIP");
      file.close();
      // the same as the plain CSV of it
      check(RecordingFile::write(*rec, tmp.filePath("probe.csv")), "the CSV of it");
      const auto plain = RecordingFile::read(tmp.filePath("probe.csv"));
      const auto back = RecordingFile::read(path, &err);
      check(back && plain && back->values == plain->values && back->start == plain->start && back->unit == plain->unit
              && back->times == plain->times,
            "values, times, start and unit as from the CSV: " + err);
      check(back && back->meta.value("format").toInt() == 1
              && back->meta.value("marks").toArray().first().toObject().value("name").toString() == "Trigger",
            "meta.json comes back with the marks");
      check(back && back->meta.value("start").toString() == rec->start.toString(Qt::ISODateWithMs)
              && back->meta.value("end").toString()
                   == rec->start.addMSecs(rec->timeAt(int(rec->values.size()) - 1)).toString(Qt::ISODateWithMs)
              && back->meta.value("sample-time").toDouble() == rec->sampleTimeTenths / 10.0,
            "meta.json has start, end and sample time");
      // a ZIP without the CSV is no recording
      ZipWriter zip;
      zip.add("other.txt", "x", false);
      QFile bad(tmp.filePath("bad.qtdmm-rec"));
      check(bad.open(QIODevice::WriteOnly) && bad.write(zip.finish()) > 0, "bad file written");
      bad.close();
      check(!RecordingFile::read(bad.fileName(), &err) && !err.isEmpty(), "a ZIP without recording.csv: an error");

      ZipWriter largeEntry;
      largeEntry.add("recording.csv", QByteArray(128, 'x'), false);
      check(!zipEntry(largeEntry.finish(), QStringLiteral("recording.csv"), 127),
            "ZIP entry above the caller's limit is refused");

      // for LabPlot: numbers only, units in the header, no number empty
      Recording lp;
      lp.start = rec->start;
      lp.unit = "V";
      lp.device = "Sim A";
      lp.values = { 1.5, qQNaN(), 0.002 };
      lp.states = { CellState::Ok, CellState::Overload, CellState::Ok };
      RecordingColumn other;
      other.device = "Sim B";
      other.unit = "A";
      other.values = { qQNaN(), 0.25, 0.5 };
      other.states = { CellState::None, CellState::Ok, CellState::Ok };
      lp.extra << other;
      const QString lpPath = tmp.filePath("probe.labplot.csv");
      check(RecordingFile::writeAny(lp, lpPath, &err), "LabPlot CSV written: " + err);
      QFile lpFile(lpPath);
      check(lpFile.open(QIODevice::ReadOnly | QIODevice::Text), "LabPlot CSV there");
      const QString text = QString::fromUtf8(lpFile.readAll());
      lpFile.close();
      check(text == "time[s];Sim A: value [V];Sim B: value [A]\n0;1.5;\n0.1;;0.25\n0.2;0.002;0.5\n",
            "LabPlot CSV: " + text);

      // a LabPlot project: the same columns, a plot per unit, a legend where two share one
      RecordingColumn third;
      third.device = "Sim/C";   // a slash would split LabPlot's path
      third.unit = "V";
      third.values = { 1.0, 2.0, 3.0 };
      third.states = { CellState::Ok, CellState::Ok, CellState::Ok };
      lp.extra << third;
      const QString lmlPath = tmp.filePath("probe.lml");
      check(RecordingFile::writeAny(lp, lmlPath, &err), "LabPlot project written: " + err);
      QFile lml(lmlPath);
      check(lml.open(QIODevice::ReadOnly), "LabPlot project there");
      QXmlStreamReader xml(&lml);
      QStringList columns, curves, plots, ranges;
      QHash<QString, QVector<double>> numbers;
      int legends = 0;
      QString projectName, current, column;
      while (!xml.atEnd())
      {
        xml.readNext();
        if (xml.isCharacters() && !column.isEmpty() && !xml.isWhitespace())
        {
          const QByteArray raw = QByteArray::fromBase64(xml.text().toLatin1());
          QVector<double> v(raw.size() / 8);
          for (int i = 0; i < v.size(); ++i)
            v[i] = qFromLittleEndian<double>(raw.constData() + i * 8);
          numbers[column] = v;
        }
        if (xml.isEndElement() && xml.name() == u"column")
          column.clear();
        if (!xml.isStartElement())
          continue;
        const QXmlStreamAttributes a = xml.attributes();
        if (xml.name() == u"project")
          projectName = a.value("name").toString();
        else if (xml.name() == u"column")
        {
          column = a.value("name").toString();
          columns << column + "/" + a.value("designation").toString();
        }
        else if (xml.name() == u"cartesianPlot")
          plots << a.value("name").toString();
        else if (xml.name() == u"cartesianPlotLegend")
          ++legends;
        else if (xml.name() == u"yRange")
          ranges << a.value("start").toString() + ".." + a.value("end").toString();
        else if (xml.name() == u"general" && a.hasAttribute("yColumn"))
          curves << a.value("yColumn").toString();
        else if (xml.name() == u"current")
          current = a.value("path").toString();
      }
      check(!xml.hasError(), "LabPlot project: well-formed XML " + xml.errorString());
      check(projectName == "probe" && current == "probe/Graph",
            "LabPlot project named like the file, graph in front: " + current);
      check(columns == QStringList({ "time[s]/1", "Sim A: value [V]/2", "Sim B: value [A]/2", "Sim-C: value [V]/2" }),
            "LabPlot project: columns " + columns.join(", "));
      const QVector<double> simA = numbers.value("Sim A: value [V]");
      check(numbers.value("time[s]") == QVector<double>({ 0, 0.1, 0.2 }) && simA.size() == 3 && std::isnan(simA[1])
              && simA[2] == 0.002,
            "LabPlot project: the numbers, NaN where none");
      check(plots == QStringList({ "V", "A" }) && legends == 1,
            "LabPlot project: a plot per unit, legend where two share: " + plots.join(", "));
      const QStringList onColumns{ "probe/Data/Sim A: value [V]", "probe/Data/Sim-C: value [V]",
                                   "probe/Data/Sim B: value [A]" };
      check(curves == onColumns,
            "LabPlot project: curves on the columns " + curves.join(", "));
      check(ranges == QStringList({ "0..3", "0.25..0.5" }),
            "LabPlot project: y ranges rounded out " + ranges.join(", "));
      using LabPlotProject::niceRange;
      check(niceRange(0.2, 0.3) == std::pair(0.2, 0.3) && niceRange(4.7, 5.1) == std::pair(4.7, 5.1)
              && niceRange(0, 99.5) == std::pair(0.0, 100.0) && niceRange(5, 5) == std::pair(4.4, 5.6)
              && niceRange(qQNaN(), qQNaN()) == std::pair(0.0, 1.0),
            "nice ranges");
    }
  }

  // units read back as they were, large and small, as CSV and packed (R27-04, R27-07)
  {
    QTemporaryDir tmp;
    QStringList wrong;
    const QList<QPair<QString, QString>> units{ { "V", "V" }, { "km/h", "km/h" }, { "mph", "mph" }, { "knots", "knots" },
                                                { "m/s", "m/s" }, { "in", "in" }, { "ft/min", "ft/min" }, { "%RH", "%RH" },
                                                { "a;b", "a,b" }, { "1\"", QString("1") + QChar(0x2033) } };
    for (const auto &[unit, readBack] : units)
      for (const QString &name : { QStringLiteral("u.csv"), QStringLiteral("u.qtdmm-rec") })
      {
        Recording rec;
        rec.start = QDateTime(QDate(2026, 12, 11), QTime(8, 0));
        rec.unit = unit;
        rec.values = { 0, 0.5, 5, 2000 };
        rec.times = { 0, 1000, 2000, 3000 };
        rec.states = { CellState::Ok, CellState::Ok, CellState::Ok, CellState::Ok };
        rec.meta["marks"] = QJsonArray{ QJsonObject{ { "t", 2000 }, { "name", "n" }, { "note", "x" }, { "kind", "note" } } };
        QString why;
        const QString path = tmp.filePath(name);
        const bool written = RecordingFile::writeAny(rec, path, &why);
        const std::optional<Recording> back = written ? RecordingFile::read(path, &why) : std::nullopt;
        bool same = back && back->unit == readBack && back->values.size() == 4;
        for (int i = 0; same && i < 4; ++i)
          same = qAbs(back->values[i] - rec.values[i]) < 1e-9;
        same = same && back->meta.value("marks").toArray().at(0).toObject().value("t").toInt() == 2000;
        if (!same)
          wrong << QString("%1 in %2: %3 %4").arg(unit, name, back ? back->unit : QStringLiteral("not read"), why);
      }
    check(wrong.isEmpty(), "units read back: " + wrong.join("; "));
  }

  // the end of summer time: the time of day goes back an hour, the recording goes on (R27-05)
  {
    QTemporaryDir tmp;
    const QString path = tmp.filePath("dst.csv");
    auto file = [&](const QByteArray &rows)
    {
      QFile f(path);
      return f.open(QIODevice::WriteOnly) && f.write("timestamp;time (s);value;unit;status;mark;note\n" + rows) > 0;
    };
    QString why;
    check(file("2027-10-31T02:00:00,000;0;1;V;ok;;\n2027-10-31T02:59:00,000;3540;2;V;ok;;\n"
               "2027-10-31T02:01:00,000;3660;3;V;ok;n;x\n"), "clock change: the file");
    std::optional<Recording> back = RecordingFile::read(path, &why);
    check(back && back->times == QVector<qint64>({ 0, 3540000, 3660000 })
            && back->meta.value("marks").toArray().at(0).toObject().value("t").toInt() == 3660000,
          "clock change: the rows go on, the mark at its row " + why);
    // a column that does not fit the timestamps: those count
    check(file("2027-06-30T02:00:00,000;0;1;V;ok;;\n2027-06-30T02:00:10,000;10;2;V;ok;;\n"
               "2027-06-30T02:00:20,000;10;3;V;ok;;\n"), "other times: the file");
    back = RecordingFile::read(path, &why);
    check(back && back->times == QVector<qint64>({ 0, 10000, 20000 }), "other times: the timestamps count " + why);
  }

  // the time zone asked once a minute when reading and writing: each row as if
  // asked for itself, across both clock changes, in zones with half-hour and
  // half-hour-off changes too
  {
    const QByteArray oldTz = qgetenv("TZ");
    QTemporaryDir tmp;
    const QString path = tmp.filePath("zones.csv");
    struct Span { const char *zone; qint64 from; };   // a clock change, UTC ms
    const Span spans[] = { { "Europe/Berlin", 1806195600000 },      // 2027-03-28 01:00 UTC
                           { "Europe/Berlin", 1824944400000 },      // 2027-10-31 01:00 UTC
                           { "Australia/Lord_Howe", 1806764400000 },// 2027-04-03 15:00 UTC, back 30 min
                           { "America/St_Johns", 1805002200000 },   // 2027-03-14 05:30 UTC
                           { "Asia/Kolkata", 1806195600000 } };
    for (const Span &span : spans)
    {
      qputenv("TZ", span.zone);
      tzset();
      // rows every 37.123 s from an hour before the change to an hour after
      QByteArray rows = "timestamp;elapsed;value;unit;status\n";
      QVector<qint64> at;
      for (qint64 t = span.from - 3600000; t < span.from + 3600000; t += 37123)
      {
        at << t;
        rows += QDateTime::fromMSecsSinceEpoch(t).toString("yyyy-MM-ddTHH:mm:ss,zzz").toLatin1() + ";0;1;V;ok\n";
      }
      QFile f(path);
      check(f.open(QIODevice::WriteOnly) && f.write(rows) > 0, QString("%1: the file").arg(span.zone));
      f.close();
      QString why;
      const std::optional<Recording> back = RecordingFile::read(path, &why);
      // the old way: each timestamp's own local time
      bool same = back.has_value() && back->times.size() == at.size();
      const QStringList lines = QString::fromLatin1(rows).split('\n');
      const QDateTime first = QDateTime::fromString(lines[1].section(';', 0, 0), "yyyy-MM-ddTHH:mm:ss,zzz");
      for (int i = 0; same && i < at.size(); ++i)
        same = back->times[i] == first.msecsTo(QDateTime::fromString(lines[i + 1].section(';', 0, 0), "yyyy-MM-ddTHH:mm:ss,zzz"));
      check(same && back->start == first, QString("%1 at %2: read as each row on its own %3").arg(span.zone).arg(span.from).arg(why));
      // and written: each row's own local time
      Recording rec;
      rec.start = QDateTime::fromMSecsSinceEpoch(at.first());
      rec.unit = "V";
      for (qint64 t : at)
      {
        rec.times << t - at.first();
        rec.values << 1.0;
      }
      check(RecordingFile::write(rec, path, &why), QString("%1: written %2").arg(span.zone, why));
      QFile in(path);
      same = in.open(QIODevice::ReadOnly);
      const QList<QByteArray> written = in.readAll().split('\n');
      for (int i = 0; same && i < at.size(); ++i)
        same = written.value(i + 1).split(';').value(0)
               == QDateTime::fromMSecsSinceEpoch(at[i]).toString("yyyy-MM-ddTHH:mm:ss,zzz").toLatin1();
      check(same, QString("%1 at %2: written as each row on its own").arg(span.zone).arg(span.from));
    }
    if (oldTz.isNull())
      qunsetenv("TZ");
    else
      qputenv("TZ", oldTz);
    tzset();
  }

  // --- the recording's note: "# note:" lines before the CSV header, in
  //     meta.json of a QtDMM recording, first rows of a spreadsheet ---
  {
    Recording rec;
    rec.start = QDateTime(QDate(2026, 12, 20), QTime(9, 0));
    rec.sampleTimeTenths = 10;
    rec.unit = "V";
    rec.values = { 1.0, 2.0 };
    rec.meta["note"] = QString("Battery discharge, cell #47\r\nsecond line; with \"quotes\"");
    QString err;
    check(RecordingFile::writeAny(rec, tmp.filePath("note.csv"), &err), "CSV with a note: " + err);
    QFile c(tmp.filePath("note.csv"));
    check(c.open(QIODevice::ReadOnly | QIODevice::Text), "the CSV with a note opens");
    check(c.readLine() == "# note: Battery discharge, cell #47\n" && c.readLine() == "# note: second line; with \"quotes\"\n"
            && c.readLine().startsWith("timestamp;"),
          "a line # note: for each line of it, then the header");
    c.close();
    const auto back = RecordingFile::read(tmp.filePath("note.csv"), &err);
    check(back && back->values == rec.values
            && back->meta.value("note").toString() == "Battery discharge, cell #47\nsecond line; with \"quotes\"",
          "the CSV: values and note read back: " + err);
    // another comment before the header is skipped; without one, nothing new
    QFile o(tmp.filePath("comment.csv"));
    check(o.open(QIODevice::WriteOnly)
            && o.write("# made by hand\ntimestamp;time (s);value;unit;status\n2026-12-20T09:00:00,000;0;1;V;ok\n") > 0,
          "a CSV with another comment");
    o.close();
    const auto other = RecordingFile::read(tmp.filePath("comment.csv"), &err);
    check(other && other->values.size() == 1 && !other->meta.contains("note"), "other comments: skipped, no note: " + err);
    rec.meta.remove("note");
    check(RecordingFile::writeAny(rec, tmp.filePath("plain.csv"), &err), "CSV without a note");
    QFile p(tmp.filePath("plain.csv"));
    check(p.open(QIODevice::ReadOnly) && p.readLine().startsWith("timestamp;"), "no note: the header first, as before");
    rec.meta["note"] = QString("In the archive");
    check(RecordingFile::writeAny(rec, tmp.filePath("note.qtdmm-rec"), &err), "QtDMM recording with a note: " + err);
    const auto archived = RecordingFile::read(tmp.filePath("note.qtdmm-rec"), &err);
    check(archived && archived->meta.value("note").toString() == "In the archive", "the QtDMM recording: the note in meta.json");
    // its CSV has none: meta.json keeps it
    QFile z(tmp.filePath("note.qtdmm-rec"));
    check(z.open(QIODevice::ReadOnly), "the archive opens");
    const std::optional<QByteArray> inner = zipEntry(z.readAll(), QStringLiteral("recording.csv"), 1 << 20);
    check(inner && inner->startsWith("timestamp;"), "the CSV in the archive without the note");
  }

  // --- the columns of an export (RecordingFile::Columns) ---
  {
    using Columns = RecordingFile::Columns;
    check(Columns().complete() && Columns().leftOut().isEmpty(), "columns: all at first");
    const Columns some = Columns::fromLeftOut("unit, status,nonsense");
    check(!some.unit && !some.status && some.timestamp && some.limits && some.leftOut() == "unit,status",
          "columns: left out by id, unknown ignored: " + some.leftOut());
    const Columns noTime = Columns::fromLeftOut("timestamp,time");
    check(!noTime.timestamp && noTime.time, "columns: never without a time");
    for (const QString &id : Columns::ids())
      check(Columns::fromLeftOut(id).leftOut() == id && !Columns::fromLeftOut(id).complete(), "columns: " + id + " there and back");

    Recording rec;
    rec.start = QDateTime(QDate(2026, 12, 20), QTime(10, 0));
    rec.sampleTimeTenths = 10;
    rec.unit = "V";
    rec.device = "Sim A";
    rec.values = { 0.0123, qQNaN() };
    rec.states = { CellState::Ok, CellState::Gap };
    RecordingColumn amps;
    amps.id = 1;
    amps.unit = "A";
    amps.values = { 2.0, 3.0 };
    amps.states = { CellState::Ok, CellState::Ok };
    rec.extra << amps;
    auto lines = [&](const QString &name, const Columns &columns)
    {
      QString err;
      const QString path = tmp.filePath(name);
      check(RecordingFile::writeAny(rec, path, &err, columns), name + " written: " + err);
      QFile f(path);
      return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)
                                                          : QStringList();
    };
    const QStringList all = lines("all.csv", Columns());
    QString err;
    check(RecordingFile::write(rec, tmp.filePath("plainall.csv"), &err), "the CSV as before");
    QFile before(tmp.filePath("plainall.csv"));
    check(before.open(QIODevice::ReadOnly | QIODevice::Text)
            && QString::fromUtf8(before.readAll()).split('\n', Qt::SkipEmptyParts) == all,
          "all columns: the CSV as before");
    check(RecordingFile::read(tmp.filePath("all.csv"), &err).has_value(), "all columns: Import reads it: " + err);

    const QStringList bare = lines("bare.csv", Columns::fromLeftOut("timestamp,unit,status"));
    check(bare.value(0) == "time (s);Sim A: value [V];value 2 [A]", "no unit: in the header, no timestamp: " + bare.value(0));
    check(bare.value(1) == "0;0.0123;2" && bare.value(2) == "1;;3", "values in their unit, a gap empty: " + bare.mid(1).join(" | "));
    check(!RecordingFile::read(tmp.filePath("bare.csv"), &err) && err.contains("left out"), "Import refuses it: " + err);

    const QStringList noStatus = lines("nostatus.csv", Columns::fromLeftOut("status"));
    check(noStatus.value(0) == "timestamp;time (s);Sim A: value;Sim A: unit;value 2;unit 2"
            && noStatus.value(2).endsWith(";1;;V;3;A"),
          "no status: value and unit, a gap without nan: " + noStatus.value(0) + " | " + noStatus.value(2));
    check(!RecordingFile::read(tmp.filePath("nostatus.csv"), &err) && err.contains("left out"), "Import refuses it too");

    // without limit, flags and marks: as one that had none, read back
    lines("nomarks.csv", Columns::fromLeftOut("limit,flags,marks"));
    check(RecordingFile::read(tmp.filePath("nomarks.csv"), &err).has_value(), "no limit, flags, marks: Import reads it: " + err);
    lines("notimestamp.csv", Columns::fromLeftOut("timestamp"));
    check(!RecordingFile::read(tmp.filePath("notimestamp.csv"), &err), "no timestamp: Import refuses it");
    lines("noseconds.csv", Columns::fromLeftOut("time"));
    check(!RecordingFile::read(tmp.filePath("noseconds.csv"), &err) && err.contains("left out"), "no time: Import refuses it");
    // a spreadsheet the same way
    check(RecordingFile::writeAny(rec, tmp.filePath("bare.xlsx"), &err, Columns::fromLeftOut("timestamp,unit,status")),
          "xlsx with columns left out: " + err);
    QFile x(tmp.filePath("bare.xlsx"));
    const std::optional<QByteArray> sheet = x.open(QIODevice::ReadOnly)
                                              ? zipEntry(x.readAll(), QStringLiteral("xl/worksheets/sheet1.xml"), 1 << 20)
                                              : std::nullopt;
    check(sheet && sheet->contains("<t>Sim A: value [V]</t>") && !sheet->contains("<t>timestamp</t>")
            && !sheet->contains("<t>ok</t>") && sheet->contains("<c r=\"C2\"><v>2</v>"),
          "xlsx: the same columns");
    // a QtDMM recording stays whole
    check(RecordingFile::writeAny(rec, tmp.filePath("whole.qtdmm-rec"), &err, Columns::fromLeftOut("unit,status"))
            && RecordingFile::read(tmp.filePath("whole.qtdmm-rec"), &err).has_value(),
          "a QtDMM recording: always all columns: " + err);
  }

  if (failed == 0)
    qInfo() << "All recording file tests passed.";
  else
    qWarning() << failed << "recording file test(s) failed.";
  return failed == 0 ? 0 : 1;
}
