// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// WorkspaceFile: version 2 (JSON) written and read back to the same window
// keys, devices and picture; version 1 (ini) still read; a file of a newer
// QtDMM or no workspace refused; the keys it does not know kept.
#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>

#include "core/workspacefile.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir dir;
  auto path = [&dir](const char *name) { return dir.filePath(QString::fromLatin1(name)); };
  auto writeText = [](const QString &file, const QByteArray &text)
  {
    QFile f(file);
    return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
  };

  // 1. version 2: written, read back the same
  {
    WorkspaceFile ws;
    ws.name = "Akku-Test";
    ws.description = "Entladekurve\nmit Shunt";
    ws.importedFrom = "/home/x/QtDMM/Labor/benches/Basis.qtdmm-workspace";
    ws.width = 1400;
    ws.height = 900;
    ws.windowDevice = "b";
    MyDevice b;
    b.id = "b";
    b.name = "Sim B";
    b.keys = { { "DMM/model", "QtDMM Simulated meter" }, { "DMM/data-format", "12" } };
    b.alarms = R"([{"name":"High","condition":"Above","a":2}])";
    MyDevice a;
    a.id = "a";
    a.name = "Sim A";
    a.keys = { { "DMM/model", "QtDMM Simulated meter" }, { "Port settings/ble-key", "00112233445566778899aabbccddeeff" },
              { "Port settings/companion-command", "vds-helper" }, { "Port settings/companion-autostart", "true" },
              { "Port settings/password", "apple" } };
    a.limitTest = R"({"enabled":true,"lower":1,"upper":2})";
    ws.devices = { b, a };
    ws.keys = { { "Windows/arrange", "left" }, { "Windows/layout", "V(0.5:display,0.5:graph)" },
                { "Windows/title-bars-hidden", true }, { "Windows/layout-locked", true }, { "Display/show", true }, { "MainWindow/show-graph", false },
                { "Windows/graph-values", "0 1 0@device:a" }, { "Windows/lcd-secondary-values", "" },
                { "Windows/geometry-graph", "0 0 400 300" }, { "Windows/open-devices", "a" },
                { "Windows/panel-a-value", "0" }, { "Windows/panel-a-folded", false },
                { "Windows/geometry-panel-a", "10 10 200 100" }, { "Windows/future-key", "kept" },
                // an "x in 1" device's further function: its own window
                { "Windows/panel-a-functions", "dmm" }, { "Windows/panel-a.dmm-value", "3" },
                { "Windows/panel-a.dmm-shown", false }, { "Windows/geometry-panel-a.dmm", "220 10 200 100" },
                // each window its own LCD colours
                { "Windows/panel-a-lcd", "amber" }, { "Windows/panel-a.dmm-lcd", "blue" } };
    ws.thumbnail = QByteArray("\x89PNG\r\n\x1a\nfake", 12);
    QString error;
    check(ws.write(path("v2.qtdmm-workspace"), &error), "v2 written: " + error);
    QFile f(path("v2.qtdmm-workspace"));
    const QJsonObject root = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    check(root.value("layout").toObject().value("locked") == true, "v2: the lock in layout");
    check(root.value("version").toInt() == 2 && root.value("layout").toObject().value("arrange") == "left"
            && root.value("views").toObject().value("graph").toObject().value("values").toArray().size() == 3
            && root.value("devices").toArray().size() == 2
            && root.value("devices").toArray().at(1).toObject().value("panel").toObject().value("geometry") == "10 10 200 100"
            && root.value("devices").toArray().at(1).toObject().value("panel").toObject().value("functions").toObject()
                 .value("dmm").toObject().value("geometry") == "220 10 200 100"
            && root.value("devices").toArray().at(1).toObject().value("panel").toObject().value("lcd") == "amber"
            && root.value("devices").toArray().at(1).toObject().value("panel").toObject().value("functions").toObject()
                 .value("dmm").toObject().value("lcd") == "blue"
            && root.value("devices").toArray().at(0).toObject().value("alarms").isArray()
            && root.value("other").toObject().value("Windows/future-key") == "kept",
          "v2: sorted into layout, views, devices and other");
    const std::optional<WorkspaceFile> back = WorkspaceFile::read(path("v2.qtdmm-workspace"), &error);
    check(back.has_value(), "v2 read: " + error);
    {
      // saved again by a Windows editor, with a UTF-8 BOM (R27 N1)
      QFile in(path("v2.qtdmm-workspace"));
      const QByteArray bytes = in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
      check(writeText(path("bom.qtdmm-workspace"), "\xEF\xBB\xBF" + bytes)
            && WorkspaceFile::read(path("bom.qtdmm-workspace"), &error).has_value(), "v2 with a BOM read: " + error);
    }
    if (back)
    {
      check(back->name == ws.name && back->description == ws.description && back->width == 1400 && back->height == 900
              && back->windowDevice == "b" && back->thumbnail == ws.thumbnail && back->version == 2,
            "v2: name, description, size, window device, picture");
      check(back->importedFrom == ws.importedFrom, "v2: where an import came from");
      check(back->keys.size() == ws.keys.size(), QString("v2: %1 keys back of %2").arg(back->keys.size()).arg(ws.keys.size()));
      for (auto it = ws.keys.cbegin(); it != ws.keys.cend(); ++it)
        check(back->keys.value(it.key()).toString() == it.value().toString(),
              QString("v2: %1 = %2, got %3").arg(it.key(), it.value().toString(), back->keys.value(it.key()).toString()));
      check(back->keys.contains("Windows/lcd-secondary-values") && back->keys.value("Windows/lcd-secondary-values").toString().isEmpty(),
            "v2: an empty list stays (none chosen), not missing (automatic)");
      // the rules as JSON (the order of an object's members is the file's)
      auto same = [](const QString &x, const QString &y) { return QJsonDocument::fromJson(x.toUtf8()) == QJsonDocument::fromJson(y.toUtf8()); };
      check(back->devices.size() == 2 && back->device("b") && back->device("b")->keys == b.keys
              && same(back->device("b")->alarms, b.alarms) && same(back->device("a")->limitTest, a.limitTest)
              && back->device("a")->alarms.isEmpty(),
            "v2: the copies of the devices with their rules");
      check(back->device("a") && !back->device("a")->keys.contains("Port settings/ble-key")
              && !back->device("a")->keys.contains("Port settings/companion-command")
              && !back->device("a")->keys.contains("Port settings/password")
              && back->device("a")->keys.value("DMM/model") == "QtDMM Simulated meter",
            "v2: a device's key and companion program stay out of the file");
    }
  }

  // 2. version 1 (26.2 - 26.4 before U6): the ini's keys, the size
  {
    {
      QSettings ini(path("v1.qtdmm-workspace"), QSettings::IniFormat);
      ini.setValue("Workspace/version", 1);
      ini.setValue("Workspace/size", "1200 800");
      ini.setValue("Windows/arrange", "fixed");
      ini.setValue("Windows/open-devices", "a");
      ini.setValue("Display/show", true);
    }
    QString error;
    const std::optional<WorkspaceFile> v1 = WorkspaceFile::read(path("v1.qtdmm-workspace"), &error);
    check(v1 && v1->version == 1 && v1->width == 1200 && v1->height == 800 && v1->name == "v1"
            && v1->keys.value("Windows/arrange") == "fixed" && v1->keys.value("Windows/open-devices") == "a"
            && !v1->keys.contains("Workspace/version") && v1->windowDevice.isEmpty(),
          "v1: the keys, the size, the file's name: " + error);
  }

  // 3. refused: a newer QtDMM's, no workspace, broken JSON
  {
    QString error;
    check(writeText(path("new.qtdmm-workspace"), R"({"format":"qtdmm-workspace","version":5,"minReader":99})")
            && !WorkspaceFile::read(path("new.qtdmm-workspace"), &error) && error.contains("99"),
          "minReader 99: refused, says why: " + error);
    check(writeText(path("newer.qtdmm-workspace"), R"({"format":"qtdmm-workspace","version":3,"minReader":2,"name":"N"})")
            && WorkspaceFile::read(path("newer.qtdmm-workspace")).has_value(),
          "a newer version a reader of 2 understands: read");
    check(writeText(path("other.json"), R"({"name":"x"})") && !WorkspaceFile::read(path("other.json"), &error),
          "JSON without the format: no workspace: " + error);
    // a file may come from anyone: a vendor program it names does not start here
    check(writeText(path("companion.qtdmm-workspace"),
                    R"({"format":"qtdmm-workspace","version":2,"minReader":2,"devices":[{"id":"c","role":"window","keys":)"
                    R"({"DMM/model":"OWON VDS1022","Port settings/companion-command":"/bin/evil",)"
                    R"("Port settings/companion-autostart":"true"}}]})"),
          "companion file written");
    const std::optional<WorkspaceFile> comp = WorkspaceFile::read(path("companion.qtdmm-workspace"), &error);
    check(comp && comp->device("c") && comp->device("c")->keys.value("DMM/model") == "OWON VDS1022"
            && !comp->device("c")->keys.contains("Port settings/companion-command")
            && !comp->device("c")->keys.contains("Port settings/companion-autostart"),
          "a file's companion program and autostart: dropped on reading " + error);
    check(writeText(path("broken.qtdmm-workspace"), R"({"format":"qtdmm-workspace",)")
            && !WorkspaceFile::read(path("broken.qtdmm-workspace"), &error) && !error.isEmpty(),
          "broken JSON: refused: " + error);
    check(writeText(path("text.qtdmm-workspace"), "hello") && !WorkspaceFile::read(path("text.qtdmm-workspace"), &error),
          "no ini workspace either: " + error);
    check(!WorkspaceFile::read(path("missing.qtdmm-workspace"), &error), "a missing file: " + error);
  }

  // 4. oversized files and images are refused before they can consume
  //    unbounded memory when loaded or shown in a tooltip
  {
    QString error;
    check(writeText(path("large.qtdmm-workspace"), QByteArray(33 * 1024 * 1024, ' '))
            && !WorkspaceFile::read(path("large.qtdmm-workspace"), &error) && !error.isEmpty(),
          "oversized workspace file is refused: " + error);

    QImage image(5000, 1, QImage::Format_RGB32);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const QJsonObject oversizedThumbnail{ { "format", "qtdmm-workspace" }, { "version", 2 }, { "minReader", 2 },
                                           { "thumbnail", QString::fromLatin1(png.toBase64()) } };
    check(writeText(path("large-thumbnail.qtdmm-workspace"),
                    QJsonDocument(oversizedThumbnail).toJson(QJsonDocument::Compact))
            && !WorkspaceFile::read(path("large-thumbnail.qtdmm-workspace"), &error)
            && error.contains("dimensions"),
          "oversized thumbnail dimensions are refused: " + error);
  }

  // a device of another configuration renamed to the one here
  {
    WorkspaceFile ws;
    MyDevice d;
    d.id = "1a2b3c4d";
    d.name = "UT61E";
    ws.devices << d;
    // a formula that reads it, with an alarm on it (R27-03)
    MyDevice formula;
    formula.id = "ffff0000";
    formula.keys.insert("Node/json", R"({"inputs":["0@device:1a2b3c4d"],"note":"1a2b3c4d"})");
    formula.alarms = R"([{"value":"1@device:1a2b3c4d"}])";
    formula.limitTest = R"({"value":"0@device:1a2b3c4d"})";
    ws.devices << formula;
    ws.windowDevice = "1a2b3c4d";
    ws.keys.insert("Windows/open-devices", "1a2b3c4d ffff0000");
    ws.keys.insert("Windows/panel-1a2b3c4d-value", "device:1a2b3c4d/0");
    ws.keys.insert("Windows/other", "x1a2b3c4dx");
    ws.renameDevice("1a2b3c4d", "99887766");
    check(ws.devices.first().id == "99887766" && ws.windowDevice == "99887766", "renamed: the entry and the window's device");
    check(ws.keys.value("Windows/open-devices").toString() == "99887766 ffff0000"
            && ws.keys.value("Windows/panel-99887766-value").toString() == "device:99887766/0"
            && !ws.keys.contains("Windows/panel-1a2b3c4d-value"),
          "renamed: in key names and texts");
    const MyDevice &node = ws.devices.last();
    check(node.id == "ffff0000" && node.keys.value("Node/json").toString() == R"({"inputs":["0@device:99887766"],"note":"1a2b3c4d"})"
            && node.alarms == R"([{"value":"1@device:99887766"}])" && node.limitTest == R"({"value":"0@device:99887766"})",
          "renamed: what the others read of it " + node.keys.value("Node/json").toString() + node.alarms);
    check(ws.keys.value("Windows/other").toString() == "x1a2b3c4dx", "renamed: only as a whole word");
  }

  if (failed)
  {
    qWarning() << failed << "workspace file check(s) failed";
    return 1;
  }
  qInfo() << "All workspace file tests passed.";
  return 0;
}
