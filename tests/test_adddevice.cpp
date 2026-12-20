// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The assistant "Add device" without a main window: the order of its pages
// per connection, the models each connection offers, the name that follows
// the model until it is typed in, Next only when the meter is complete, and
// the two buttons that finish it.

#include <QLabel>
#include <QPushButton>
#include <QTcpSocket>
#include <QTcpServer>
#include <QtWidgets>
#include <QTemporaryDir>
#include <QTest>

#include "ui/dialogs/adddevicedlg.h"
#include "device/discovery/discovery.h"
#include "ui/devicesettings.h"
#include "ui/devicesymbol.h"
#include "ui/netaddressedit.h"
#include "device/devicetype.h"
#include "core/devicelibrary.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  QTemporaryDir dir;
  DeviceLibrary library(dir.path());
  library.add("Simulated meter", { { "DMM/model", "QtDMM Virtual meter" } });   // the old model name

  // 1. the models per connection
  for (const DmmDecoder::DMMInfo &info : DmmDecoder::getDeviceConfigurations())
  {
    int kinds = 0;
    for (AddDeviceDlg::Connection c : { AddDeviceDlg::Cable, AddDeviceDlg::Bluetooth, AddDeviceDlg::Sigrok })
      kinds += AddDeviceDlg::offers(c, info) ? 1 : 0;
    check(kinds == 1, "one connection for " + info.name);
    check(!AddDeviceDlg::offers(AddDeviceDlg::Simulated, info) && !AddDeviceDlg::offers(AddDeviceDlg::Calculated, info),
          "no model is simulated or calculated (logic nodes): " + info.name);
    check(AddDeviceDlg::offers(AddDeviceDlg::Network, info) == AddDeviceDlg::offers(AddDeviceDlg::Cable, info),
          "network offers the cable meters: " + info.name);
  }
  auto offered = [](AddDeviceDlg::Connection c, const QString &name)
  {
    for (const DmmDecoder::DMMInfo &info : DmmDecoder::getDeviceConfigurations())
      if (info.name == name)
        return AddDeviceDlg::offers(c, info);
    return false;
  };
  check(offered(AddDeviceDlg::Cable, "Uni-Trend UT61E"), "UT61E is a cable meter");
  check(offered(AddDeviceDlg::Bluetooth, "Victron SmartShunt"), "SmartShunt is Bluetooth");
  check(offered(AddDeviceDlg::Bluetooth, "Uni-Trend UT61E+ (UT-D07B Bluetooth) *"), "UT61E+ with UT-D07B is Bluetooth");
  check(offered(AddDeviceDlg::Cable, "Uni-Trend UT61E+"), "UT61E+ with its cable is a cable meter");
  check(offered(AddDeviceDlg::Sigrok, "Keysight 34465A (sigrok) *"), "34465A is sigrok");

  // 2. page order: sigrok and simulated go from page 1 straight to page 3
  {
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
    check(dlg.page() == AddDeviceDlg::ConnectionPage, "starts on page 1");
    check(!dlg.canGoNext(), "no Next on page 1");
    dlg.chooseConnection(AddDeviceDlg::Sigrok);
    check(dlg.page() == AddDeviceDlg::DevicePage, "sigrok: page 3");
    check(dlg.settings()->isSigrokMeter(), "sigrok: a sigrok model chosen");
    for (const QString &m : dlg.settings()->models())
      check(offered(AddDeviceDlg::Sigrok, m), "sigrok offers only sigrok models: " + m);
    check(!dlg.settings()->models().contains("Uni-Trend UT61E"), "sigrok: no cable meter");
    dlg.back();
    check(dlg.page() == AddDeviceDlg::ConnectionPage, "back to page 1");

    // page 1: six tiles, Simulated among the devices; Simulated and
    // Calculated go on to their kinds of logic nodes, their settings on the
    // node page, then page 4
    for (AddDeviceDlg::Connection c : { AddDeviceDlg::Cable, AddDeviceDlg::Bluetooth, AddDeviceDlg::Network,
                                        AddDeviceDlg::Sigrok, AddDeviceDlg::SimKinds, AddDeviceDlg::NodeKinds })
      check(dlg.findChild<QToolButton *>("ui_connection" + QString::number(c)), "page 1 has the tile " + QString::number(c));
    check(!dlg.findChild<QToolButton *>("ui_connection" + QString::number(AddDeviceDlg::Integral))
            && !dlg.findChild<QToolButton *>("ui_connection" + QString::number(AddDeviceDlg::Calculated)),
          "no tile of its own for a formula or an integral");
    {
      AddDeviceDlg kinds(&library);
      kinds.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
      auto *search = kinds.findChild<QLineEdit *>("ui_kindSearch");
      check(search && search->isHidden(), "the search only on the kind page");
      // with QTDMM_SHOT_DIR set, page 1 and the kind page as pictures
      const QString shots = qEnvironmentVariable("QTDMM_SHOT_DIR");
      if (!shots.isEmpty())
      {
        kinds.show();
        QApplication::processEvents();
        kinds.grab().save(shots + "/add_page1.png");
      }
      kinds.findChild<QToolButton *>("ui_connection" + QString::number(AddDeviceDlg::NodeKinds))->click();
      if (!shots.isEmpty())
      {
        QApplication::processEvents();
        kinds.grab().save(shots + "/add_kinds.png");
      }
      check(kinds.page() == AddDeviceDlg::KindPage && !search->isHidden(), "Calculated: the kind page with its search");
      check(kinds.nodeKinds() == QList<AddDeviceDlg::Connection>({ AddDeviceDlg::Calculated, AddDeviceDlg::Integral, AddDeviceDlg::Scripted,
                                                                    AddDeviceDlg::Setpoint }),
            "the kinds: formula, integral, script and setpoint, no generator");
      check(kinds.markedKind() == AddDeviceDlg::Calculated && kinds.canGoNext(), "the first marked, Next on");
      check(!kinds.findChild<QLabel *>("ui_kindAbout")->text().isEmpty(), "what it does beside the list");
      kinds.searchKinds("energy");
      check(kinds.nodeKinds() == QList<AddDeviceDlg::Connection>({ AddDeviceDlg::Integral })
              && kinds.markedKind() == AddDeviceDlg::Integral,
            "the search finds the integral by its text, the mark on it");
      kinds.searchKinds("nothing like this");
      check(kinds.nodeKinds().isEmpty() && !kinds.canGoNext(), "nothing found: no Next");
      check(kinds.findChild<QLabel *>("ui_kindAbout")->text().contains("nothing like this"),
            "nothing found: said beside the list: " + kinds.findChild<QLabel *>("ui_kindAbout")->text());
      kinds.searchKinds(QString());
      kinds.markKind(AddDeviceDlg::Integral);
      auto *list = kinds.findChild<QTreeWidget *>("ui_kindList");
      Q_EMIT list->itemDoubleClicked(list->currentItem(), 0);
      check(kinds.page() == AddDeviceDlg::NodePage && kinds.connection() == AddDeviceDlg::Integral,
            "a double click: the integral's settings");
      kinds.back();
      check(kinds.page() == AddDeviceDlg::KindPage && kinds.markedKind() == AddDeviceDlg::Integral,
            "back: the kind page, the integral marked");
      kinds.back();
      check(kinds.page() == AddDeviceDlg::ConnectionPage && search->isHidden(), "back: page 1, no search");
      // Simulated: its own kinds, test signals first
      kinds.findChild<QToolButton *>("ui_connection" + QString::number(AddDeviceDlg::SimKinds))->click();
      check(kinds.page() == AddDeviceDlg::KindPage
              && kinds.nodeKinds() == QList<AddDeviceDlg::Connection>({ AddDeviceDlg::Simulated, AddDeviceDlg::SimulatedPsu,
                                                                        AddDeviceDlg::SimulatedGen, AddDeviceDlg::SimulatedLoad,
                                                                        AddDeviceDlg::SimulatedRelay })
              && kinds.markedKind() == AddDeviceDlg::Simulated,
            "Simulated: test signals, the power supply, the generator, the load and the relay card, the signals marked");
      kinds.searchKinds("ripple");
      check(kinds.nodeKinds() == QList<AddDeviceDlg::Connection>({ AddDeviceDlg::SimulatedPsu }),
            "the search within the tile's kinds: the power supply by its text");
      kinds.back();
      kinds.findChild<QToolButton *>("ui_connection" + QString::number(AddDeviceDlg::NodeKinds))->click();
      check(kinds.nodeKinds() == QList<AddDeviceDlg::Connection>({ AddDeviceDlg::Calculated, AddDeviceDlg::Integral, AddDeviceDlg::Scripted,
                                                                    AddDeviceDlg::Setpoint }),
            "Calculated again: its kinds, the search of before gone");
    }
    // the kind page from the keyboard: typing goes into the search, the
    // arrows move in the list, Enter goes on
    {
      AddDeviceDlg keys(&library);
      keys.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
      keys.show();
      QApplication::processEvents();
      keys.findChild<QToolButton *>("ui_connection" + QString::number(AddDeviceDlg::NodeKinds))->click();
      QApplication::processEvents();
      auto *search = keys.findChild<QLineEdit *>("ui_kindSearch");
      check(keys.focusWidget() == search, QString("the focus in the search: %1")
                                            .arg(keys.focusWidget() ? keys.focusWidget()->objectName() : QString("none")));
      QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
      QCoreApplication::sendEvent(search, &down);
      check(keys.markedKind() == AddDeviceDlg::Integral && search->text().isEmpty(), "down in the search: the integral marked");
      QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
      QCoreApplication::sendEvent(search, &up);
      check(keys.markedKind() == AddDeviceDlg::Calculated, "up: the formula again");
      QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
      QCoreApplication::sendEvent(search, &enter);
      check(keys.page() == AddDeviceDlg::NodePage && keys.connection() == AddDeviceDlg::Calculated, "Enter: Next, the formula's settings");
    }
    // one width for all pages: the node pages fit into the first's
    {
      AddDeviceDlg wide(&library);
      wide.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
      wide.show();
      QApplication::processEvents();
      const int width = wide.width();
      for (AddDeviceDlg::Connection c : { AddDeviceDlg::Simulated, AddDeviceDlg::Calculated, AddDeviceDlg::Integral })
      {
        wide.chooseConnection(c);
        QApplication::processEvents();
        check(wide.width() == width, QString("the width stays with %1: %2, not %3").arg(int(c)).arg(width).arg(wide.width()));
        wide.back();
      }
    }
    for (AddDeviceDlg::Connection c : { AddDeviceDlg::Simulated, AddDeviceDlg::SimulatedPsu, AddDeviceDlg::SimulatedGen,
                                        AddDeviceDlg::Calculated, AddDeviceDlg::Integral })
    {
      AddDeviceDlg node(&library);
      node.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
      node.chooseConnection(c);
      check(node.result() != QDialog::Accepted && node.page() == AddDeviceDlg::NodePage && node.nodeEditor(),
            "a node: its settings on the node page");
      const bool simulated = c == AddDeviceDlg::Simulated || c == AddDeviceDlg::SimulatedPsu || c == AddDeviceDlg::SimulatedGen;
      check(node.canGoNext() == simulated, "Next only when complete (a generator, a supply is at once)");
      if (c == AddDeviceDlg::SimulatedPsu)
      {
        node.next();
        check(node.keys().value("DMM/model").toString() == "QtDMM Power supply"
                && node.keys().value("Node/json").toString().contains("simpsu") && node.name() == "Power supply",
              "a supply: its keys and name, " + node.name());
        continue;
      }
      if (c == AddDeviceDlg::SimulatedGen)
      {
        node.next();
        check(node.keys().value("DMM/model").toString() == "QtDMM Function generator"
                && node.keys().value("Node/json").toString().contains("simgen") && node.name() == "Function generator",
              "a generator: its keys and name, " + node.name());
        continue;
      }
      if (!simulated)
      {
        // straight to it ("Integrate..."): back to the kinds, it marked
        node.back();
        check(node.page() == AddDeviceDlg::KindPage && node.markedKind() == c, "back: the kind page, it marked");
        continue;
      }
      node.back();
      check(node.page() == AddDeviceDlg::KindPage, "a generator: back to the kinds");
      node.chooseConnection(c);
      node.next();
      check(node.page() == AddDeviceDlg::TargetPage, "Next: page 4");
      check(node.keys().value("DMM/model").toString() == "QtDMM Generator"
              && node.keys().value("Node/json").toString().contains("generator") && node.name() == "Simulated",
            "its keys: model and Node/json, its name: " + node.name());
      node.back();
      check(node.page() == AddDeviceDlg::NodePage, "back from page 4: the node page");
      node.next();
      node.findChild<QToolButton *>("ui_saveOnly")->click();
      check(node.result() == QDialog::Accepted && node.target() == AddDeviceDlg::SaveOnly, "Save only: done");
    }
  }

  // the searches of the real dialog look at this machine; here the finds are given
  auto noSearch = [](AddDeviceDlg::Connection) { return QList<Discoverer *>(); };

  // 2a. page 4 shows the device: its picture and what was set up. Every
  // kind's template draws with QSvgRenderer; with QTDMM_SHOT_DIR set the
  // page is saved as a picture to look at
  {
    auto drawn = [](const QPixmap &pm)
    {
      const QImage img = pm.toImage();
      int n = 0;
      for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
          n += qAlpha(img.pixel(x, y)) > 0;
      return n;
    };
    for (int t = DeviceType::HandheldDmm; t <= DeviceType::Generic; ++t)
    {
      const auto type = static_cast<DeviceType::Type>(t);
      check(drawn(DeviceSymbol::pixmap(QString(), type, QSize(130, 150))) > 2000, "symbol drawn: " + DeviceType::id(type));
    }
    check(drawn(DeviceSymbol::unknown(QSize(130, 150))) > 2000, "symbol drawn: unknown");

    const QString shots = qEnvironmentVariable("QTDMM_SHOT_DIR");
    struct Case
    {
      QString shot;
      AddDeviceDlg::Connection connection;
      QString port;
      QVariantMap keys;
      QString type;          ///< in the info, "-" for manual settings
      QString connectionText;
    };
    const QList<Case> cases = {
      { "handheld", AddDeviceDlg::Cable, "/dev/ttyUSB0", { { "DMM/model", "Uni-Trend UT61E" } }, "Handheld multimeter",
        "/dev/ttyUSB0, 19200 7O1" },
      { "bench", AddDeviceDlg::Cable, "HID 0x1a86:0xe008 /dev/hidraw3", { { "DMM/model", "Uni-Trend UT803" } },
        "Bench multimeter", "USB-HID /dev/hidraw3<" },
      // the TFA sensor's own HID port: no serial parameters either
      { "tfa", AddDeviceDlg::Cable, "HIDHOLTEK 0x04d9:0xa052 /dev/hidraw4",
        { { "DMM/model", "TFA Dostmann AIRCO2NTROL Mini" } }, "Air quality meter", "USB-HID /dev/hidraw4<" },
      { "victron", AddDeviceDlg::Bluetooth, "AA:BB:CC:DD:EE:FF",
        { { "DMM/model", "Victron SmartSolar MPPT" }, { "Port settings/ble-address", "AA:BB:CC:DD:EE:FF" },
          { "Port settings/ble-key", "00112233445566778899aabbccddeeff" } }, "Solar charge controller", "Bluetooth LE" },
      { "manual", AddDeviceDlg::Cable, "/dev/ttyACM0", {}, "-", "/dev/ttyACM0" },
    };
    for (const Case &c : cases)
    {
      AddDeviceDlg dlg(&library);
      dlg.setDiscoverers(noSearch);
      dlg.chooseConnection(c.connection);
      if (!c.port.isEmpty())
      {
        dlg.setPort(c.port);
        dlg.next();
      }
      if (!c.keys.isEmpty())
        dlg.settings()->load(c.keys);
      dlg.next();
      check(dlg.page() == AddDeviceDlg::TargetPage, c.shot + ": page 4");
      const QString info = dlg.findChild<QLabel *>("ui_deviceInfo")->text();
      check(info.contains(">" + c.type + "<") && info.contains(c.connectionText), c.shot + ": info " + info);
      check(!info.contains("00112233445566778899aabbccddeeff") && !info.contains("SERIAL "), c.shot + ": no key, no SERIAL: " + info);
      check(drawn(dlg.findChild<QLabel *>("ui_deviceSymbol")->pixmap()) > 2000, c.shot + ": a picture");
      if (!shots.isEmpty())
      {
        dlg.resize(660, 560);
        dlg.show();
        QApplication::processEvents();
        dlg.grab().save(QDir(shots).filePath("page4_" + c.shot + ".png"));
      }
    }
  }

  // 2b. page 4 always: Save only keeps it in My devices without connecting
  {
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers(noSearch);
    dlg.chooseConnection(AddDeviceDlg::Sigrok);
    dlg.next();
    check(dlg.page() == AddDeviceDlg::TargetPage, "page 4 also in an empty window");
    QToolButton *keep = dlg.findChild<QToolButton *>("ui_saveOnly");
    check(keep && keep->text().contains("without connecting"), "Save only: says so");
    keep->click();
    check(dlg.result() == QDialog::Accepted && dlg.target() == AddDeviceDlg::SaveOnly, "Save only finishes");
  }

  // 3. the name follows the model until it is typed in
  {
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers(noSearch);
    dlg.chooseConnection(AddDeviceDlg::Bluetooth);
    check(dlg.page() == AddDeviceDlg::PortPage, "Bluetooth: page 2");
    check(!dlg.canGoNext(), "page 2 without a port: no Next");
    dlg.setPort("AA:BB:CC:DD:EE:FF");
    check(dlg.canGoNext(), "page 2 with an address typed in: Next");
    dlg.next();
    check(dlg.page() == AddDeviceDlg::DevicePage, "Bluetooth: page 3");
    dlg.settings()->load({ { "DMM/model", "Victron SmartShunt" } });
    check(dlg.name() == "Victron SmartShunt", "name follows the model: " + dlg.name());
    check(!dlg.canGoNext(), "Victron without address and key: no Next");
    dlg.settings()->load({ { "DMM/model", "Victron SmartShunt" }, { "Port settings/ble-address", "AA:BB:CC:DD:EE:FF" },
                           { "Port settings/ble-key", "00112233445566778899aabbccddeeff" } });
    check(dlg.canGoNext(), "Victron with address and key: Next");
    auto *name = dlg.findChild<QLineEdit *>("ui_name");
    name->setText("Battery");
    name->setModified(true);
    dlg.settings()->load({ { "DMM/model", "Victron SmartSolar MPPT" } });
    check(dlg.name() == "Battery", "a typed name stays: " + dlg.name());
    name->clear();
    check(!dlg.canGoNext(), "no name: no Next");
    dlg.back();
    check(dlg.page() == AddDeviceDlg::PortPage, "back from page 3 to page 2");
    dlg.back();
    check(dlg.page() == AddDeviceDlg::ConnectionPage, "back to page 1");
    dlg.reject();
    check(dlg.target() == AddDeviceDlg::NoTarget, "cancel: no target");
  }

  // 4. cable: the finds as cards, recognised ones first; a port typed in; Connect
  {
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers(noSearch);
    const QString hidPlace = DeviceLibrary::place({ { "Port settings/device", "HID 0x1a86:0xe008 /dev/hidraw3" } });
    dlg.setPlacesInUse({ { hidPlace, "In use by the instance u" } });
    dlg.chooseConnection(AddDeviceDlg::Cable);
    check(dlg.page() == AddDeviceDlg::PortPage, "cable: page 2");
    Candidate serial;
    serial.kind = Candidate::Serial;
    serial.key = "/dev/ttyUSB0";
    serial.title = "USB-serial adapter (CH340)";
    serial.keys.insert("Port settings/device", "SERIAL /dev/ttyUSB0");
    Candidate hid;
    hid.kind = Candidate::UsbCable;
    hid.key = "/dev/hidraw3";
    hid.title = "UNI-T, serial meters";
    hid.keys.insert("Port settings/device", "HID 0x1a86:0xe008 /dev/hidraw3");
    hid.models = QStringList { "Uni-Trend UT61E", "Uni-Trend UT803" };
    Candidate locked = serial;
    locked.key = "/dev/ttyUSB1";
    locked.keys.insert("Port settings/device", "SERIAL /dev/ttyUSB1");
    locked.problem = "/dev/ttyUSB1 belongs to the group dialout";
    dlg.addCandidate(serial);
    dlg.addCandidate(hid);
    dlg.addCandidate(locked);
    dlg.addCandidate(serial);   // the same find twice: one card
    check(dlg.candidates() == QStringList({ "/dev/hidraw3", "/dev/ttyUSB0", "/dev/ttyUSB1" }),
          "recognised first, each once: " + dlg.candidates().join(", "));
    auto *cards = dlg.findChild<QListWidget *>("ui_cards");
    check(cards->item(0)->text().contains("In use by the instance u"), "card: in use: " + cards->item(0)->text());
    dlg.chooseCandidate("/dev/ttyUSB1");
    check(!dlg.canGoNext(), "a port QtDMM may not open: no Next");
    dlg.chooseCandidate("/dev/hidraw3");
    check(dlg.findChild<QLineEdit *>("ui_port")->text() == "HID 0x1a86:0xe008 /dev/hidraw3", "card fills the port field");
    dlg.next();
    check(dlg.settings()->keys().value("DMM/model") == "Uni-Trend UT61E", "the likeliest model: "
          + dlg.settings()->keys().value("DMM/model").toString());
    check(dlg.name() == "Uni-Trend UT61E", "name after the model: " + dlg.name());
    check(dlg.knownDevice().isEmpty(), "a new device");
    dlg.back();
    dlg.setPort("/dev/ttyACM0");   // typed in
    dlg.next();
    check(dlg.keys().value("Port settings/device") == "SERIAL /dev/ttyACM0", "typed port: " + dlg.keys().value("Port settings/device").toString());
    check(dlg.name() == "Meter", "nothing known of the port: manual settings: " + dlg.name());
    dlg.next();
    QToolButton *connectNow = dlg.findChild<QToolButton *>("ui_connect");
    check(connectNow->text().contains("connect at once"), "Connect: into My devices and connect at once");
    connectNow->click();
    check(dlg.target() == AddDeviceDlg::Connect, "Connect finishes");
  }

  // 4b. a find that is one of My devices: that entry, no second one
  {
    const QString ut61e = library.add("Bench UT61E", { { "DMM/model", "Uni-Trend UT61E" },
                                                       { "Port settings/device", "HID 0x1a86:0xe008 /dev/hidraw2" } });
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers(noSearch);
    dlg.chooseConnection(AddDeviceDlg::Cable);
    Candidate hid;
    hid.kind = Candidate::UsbCable;
    hid.key = "/dev/hidraw5";   // plugged in again: another number, the same cable type
    hid.title = "UNI-T, serial meters";
    hid.keys.insert("Port settings/device", "HID 0x1a86:0xe008 /dev/hidraw5");
    hid.models = QStringList { "Uni-Trend UT803", "Uni-Trend UT61E" };
    dlg.addCandidate(hid);
    check(dlg.findChild<QListWidget *>("ui_cards")->item(0)->text().contains("Bench UT61E"), "card: already in My devices");
    dlg.chooseCandidate("/dev/hidraw5");
    dlg.next();
    check(dlg.knownDevice() == ut61e, "known find: the entry");
    check(dlg.name() == "Bench UT61E", "known find: its name: " + dlg.name());
    check(dlg.settings()->keys().value("DMM/model") == "Uni-Trend UT61E", "known find: its model, not the family's first");
    check(dlg.keys().value("Port settings/device").toString().endsWith("/dev/hidraw5"), "known find: the place found now");
    dlg.settings()->load({ { "DMM/model", "Uni-Trend UT803" }, { "Port settings/device", "HID 0x1a86:0xe008 /dev/hidraw5" } });
    check(dlg.knownDevice().isEmpty(), "another model at that place: a new device");
  }

  // 5. network: page 2 with the bridges found, or host:port typed in
  {
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers(noSearch);
    dlg.chooseConnection(AddDeviceDlg::Network);
    check(dlg.page() == AddDeviceDlg::PortPage, "network: page 2");
    Candidate bridge;
    bridge.kind = Candidate::Network;
    bridge.key = "192.168.1.20:4711";
    bridge.title = "qtdmm-bridge on dory";
    bridge.keys.insert("Port settings/device", "RFC2217 192.168.1.20:4711");
    dlg.addCandidate(bridge);
    dlg.chooseCandidate(bridge.key);
    check(dlg.findChild<QLineEdit *>("ui_port")->text() == "192.168.1.20:4711",
          "network: the bridge port without its type: " + dlg.findChild<QLineEdit *>("ui_port")->text());
    dlg.next();
    check(dlg.page() == AddDeviceDlg::DevicePage, "network: on to page 3");
    check(dlg.keys().value("Port settings/device") == "RFC2217 192.168.1.20:4711",
          "network: the bridge port: " + dlg.keys().value("Port settings/device").toString());
    dlg.back();
    check(dlg.page() == AddDeviceDlg::PortPage, "network: back to page 2");
    dlg.setPort("bench:4000");
    dlg.next();
    check(dlg.keys().value("Port settings/device") == "RFC2217 bench:4000",
          "network typed: " + dlg.keys().value("Port settings/device").toString());
    // an instrument's address: kept as typed, a Test button asks *IDN?
    dlg.back();
    auto *test = dlg.findChild<QPushButton *>("ui_test");
    check(test && test->isHidden(), "network: no Test for a bridge port");
    QTcpServer scope;
    scope.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&scope, &QTcpServer::newConnection, [&scope]
    {
      QTcpSocket *c = scope.nextPendingConnection();
      QObject::connect(c, &QTcpSocket::readyRead, c, [c] { if (c->readAll().contains("*IDN?")) c->write("OWON,SDS215S,1,V2.2.0->\n"); });
    });
    dlg.setPort(QString("TCPIP 127.0.0.1:%1").arg(scope.serverPort()));
    check(test && !test->isHidden(), "network: Test for an instrument address");
    {
      // the port as fields on the network page, the Test button beside them
      auto *fields = dlg.findChild<NetAddressEdit *>("ui_net");
      auto *host = fields ? fields->findChild<QLineEdit *>("ui_netHost") : nullptr;
      check(fields && !fields->isHidden() && host && host->text() == "127.0.0.1"
                && fields->way() == NetAddressEdit::ScpiSocket && test && test->parent() == fields,
            "network: the address as fields");
      auto *port = fields ? fields->findChild<QSpinBox *>("ui_netPort") : nullptr;
      check(port && port->value() == scope.serverPort(), "network: the port field");
    }
    if (test)
    {
      test->click();
      auto *hint = dlg.findChild<QLabel *>("ui_portHint");
      check(waitFor([&] { return hint && hint->text().contains("SDS215S"); }, 4000), "Test: the instrument's answer shown: " + (hint ? hint->text() : QString()));
    }
    dlg.next();
    check(dlg.keys().value("Port settings/device") == QString("TCPIP 127.0.0.1:%1").arg(scope.serverPort()),
          "network: an instrument address kept: " + dlg.keys().value("Port settings/device").toString());
    // the answer names the model, and the name follows it; no manual settings
    check(dlg.keys().value("DMM/model").toString().remove(" *") == "OWON SDS215S",
          "network: *IDN? chooses the model: " + dlg.keys().value("DMM/model").toString());
    check(dlg.name().startsWith("OWON SDS215S"), "network: the name after the model: " + dlg.name());
    // the real answers: lower-case vendor, serial and firmware after the model
    check(Families::modelsForIdn("owon,VDS1022,VDS1022I25070305,V5.0.1").value(0).remove(" *") == "OWON VDS1022",
          "*IDN? of the VDS1022 names it");
    check(Families::modelsForIdn("Rigol Technologies,DP832A,DP8B1,00.01").value(0).remove(" *") != "Rigol DP832",
          "DP832A is not the DP832");
    check(Families::modelsForIdn("Siglent Technologies,SDG1032X Plus,SDG1,1.1") == QStringList({ "Siglent SDG1032X Plus *", "Siglent SDG1032X *" }),
          "a model of two words, not the other Plus");
    check(Families::modelsForIdn("Siglent Technologies,SDG1032X,SDG1,1.1").value(0) == "Siglent SDG1032X *", "nor the Plus for the plain one");
    check(Families::modelsForIdn("nonsense").isEmpty(), "no *IDN? answer: no model");
    // Next without Test asks itself, then goes on
    dlg.back();
    const QString visa = QString("TCPIP0::127.0.0.1::%1::SOCKET").arg(scope.serverPort());
    dlg.setPort(visa);
    dlg.next();
    check(waitFor([&] { return dlg.page() == AddDeviceDlg::DevicePage; }, 4000), "network: Next asks *IDN? first");
    check(dlg.keys().value("Port settings/device") == visa,
          "network: a VISA name kept: " + dlg.keys().value("Port settings/device").toString());
    check(dlg.keys().value("DMM/model").toString().remove(" *") == "OWON SDS215S",
          "network: Next's own *IDN? chooses the model: " + dlg.keys().value("DMM/model").toString());
  }

  // 5b. a port on the network as single fields: connection, address, port
  {
    NetAddressEdit net;
    auto *way = net.findChild<QComboBox *>("ui_netWay");
    auto *host = net.findChild<QLineEdit *>("ui_netHost");
    auto *port = net.findChild<QSpinBox *>("ui_netPort");
    check(way && host && port, "net fields: there");
    net.setEntry("TCPIP 127.0.0.1:5188");
    check(net.way() == NetAddressEdit::ScpiSocket && host->text() == "127.0.0.1" && port->value() == 5188,
          "net fields: TCPIP entry spread");
    check(net.entry() == "TCPIP 127.0.0.1:5188", "net fields: the same entry back: " + net.entry());
    net.setEntry("TCPIP0::scope.lan::hislip0,4881::INSTR");
    check(net.way() == NetAddressEdit::Hislip && port->value() == 4881
              && net.entry() == "TCPIP0::scope.lan::hislip0,4881::INSTR", "net fields: HiSLIP: " + net.entry());
    net.setEntry("RFC2217 bench:4000");
    check(net.way() == NetAddressEdit::Bridge && net.entry() == "RFC2217 bench:4000", "net fields: bridge: " + net.entry());
    net.setEntry("MODBUSTCP gateway:502");
    check(net.way() == NetAddressEdit::ModbusTcp && port->value() == 502 && net.entry() == "MODBUSTCP gateway:502"
              && NetAddressEdit::isNetEntry(net.entry()),
          "net fields: Modbus TCP: " + net.entry());
    net.setEntry("TCPIP [fe80::1]:5025");
    check(host->text() == "fe80::1" && net.entry() == "TCPIP [fe80::1]:5025", "net fields: IPv6: " + net.entry());
    // a VISA name pasted into the address: over the fields
    int changes = 0;
    QObject::connect(&net, &NetAddressEdit::changed, [&changes] { ++changes; });
    host->setText("TCPIP0::10.0.0.7::5025::SOCKET");
    Q_EMIT host->textEdited(host->text());   // as typed or pasted
    check(net.way() == NetAddressEdit::ScpiSocket && host->text() == "10.0.0.7" && port->value() == 5025 && changes > 0,
          "net fields: a VISA name pasted spread: " + host->text());
    // another connection: its standard port
    way->setCurrentIndex(NetAddressEdit::Bridge);
    Q_EMIT way->activated(NetAddressEdit::Bridge);
    check(port->value() == 4000 && net.entry() == "RFC2217 10.0.0.7:4000", "net fields: bridge port 4000: " + net.entry());
    way->setCurrentIndex(NetAddressEdit::ModbusTcp);
    Q_EMIT way->activated(NetAddressEdit::ModbusTcp);
    check(port->value() == 502 && net.entry() == "MODBUSTCP 10.0.0.7:502", "net fields: Modbus TCP port 502: " + net.entry());
    // typed key by key: a ':' stays until the address is left (R23-01)
    way->setCurrentIndex(NetAddressEdit::ScpiSocket);
    Q_EMIT way->activated(NetAddressEdit::ScpiSocket);
    host->clear();
    QTest::keyClicks(host, "192.168.1.5:5026");
    check(host->text() == "192.168.1.5:5026" && net.entry() == "TCPIP 192.168.1.5:5026",
          "net fields: host:port typed: " + host->text() + " -> " + net.entry());
    Q_EMIT host->editingFinished();
    check(host->text() == "192.168.1.5" && port->value() == 5026, "net fields: typed host:port spread when left: " + host->text());
    host->clear();
    QTest::keyClicks(host, "fe80::1");
    Q_EMIT host->editingFinished();
    check(host->text() == "fe80::1" && net.entry() == "TCPIP [fe80::1]:5026", "net fields: IPv6 typed: " + net.entry());
    // every way can be chosen
    auto *items = qobject_cast<QStandardItemModel *>(way->model());
    check(items && items->item(NetAddressEdit::Vxi11)->isEnabled() && items->item(NetAddressEdit::Hislip)->isEnabled(),
          "net fields: VXI-11 and HiSLIP to choose");

    // the device settings: a network entry as these fields
    DeviceSettings settings;
    settings.load({ { "DMM/model", "OWON VDS1022" }, { "Port settings/device", "TCPIP 127.0.0.1:5188" } });
    auto *fields = settings.findChild<NetAddressEdit *>();
    check(fields && !fields->isHidden(), "device settings: network fields for a TCPIP entry");
    if (fields)
    {
      auto *p = fields->findChild<QSpinBox *>("ui_netPort");
      p->setValue(5189);
      check(settings.keys().value("Port settings/device") == "TCPIP 127.0.0.1:5189",
            "device settings: the port edited: " + settings.keys().value("Port settings/device").toString());
      // typing does not fill the port list: one item of its own (R23-04)
      auto *combo = settings.findChild<QComboBox *>("port");
      const int before = combo ? combo->count() : -1;
      auto *h = fields->findChild<QLineEdit *>("ui_netHost");
      h->clear();
      QTest::keyClicks(h, "10.0.0.77");
      check(combo && combo->count() <= before + 1 && settings.keys().value("Port settings/device") == "TCPIP 10.0.0.77:5189",
            QString("device settings: one list item while typing: %1 -> %2").arg(before).arg(combo ? combo->count() : -1));
    }
    settings.load({ { "DMM/model", "Manual" }, { "Port settings/device", "/dev/ttyUSB0" } });
    check(fields && fields->isHidden(), "device settings: the port list for a serial port");
  }

  // 6. a ZOTEK "Bluetooth DMM": all models share the name, the first packet
  //    tells which one it is (FrameProbe); no packet leaves the order
  {
    // a meter that streams one packet once it is opened
    class FakeMeter : public QIODevice
    {
    public:
      explicit FakeMeter(const QByteArray &data) : m_data(data) {}
      bool open(OpenMode mode) override
      {
        QIODevice::open(mode);
        if (!m_data.isEmpty())
          QTimer::singleShot(10, this, [this] { Q_EMIT readyRead(); });
        return true;
      }
      bool isSequential() const override { return true; }
      qint64 bytesAvailable() const override { return m_data.size() + QIODevice::bytesAvailable(); }
    protected:
      qint64 readData(char *data, qint64 max) override
      {
        const qint64 n = qMin<qint64>(max, m_data.size());
        memcpy(data, m_data.constData(), size_t(n));
        m_data.remove(0, int(n));
        return n;
      }
      qint64 writeData(const char *, qint64 len) override { return len; }
    private:
      QByteArray m_data;
    };
    const QByteArray type3 = QByteArray::fromHex("1b847041085c7d7f66fa3a");   // ZT-300AB: -12.34 V DC
    auto zotekFind = []
    {
      Candidate c;
      c.kind = Candidate::Bluetooth;
      c.key = "AA:BB:CC:DD:EE:03";
      c.title = "Bluetooth DMM";
      c.keys.insert("Port settings/ble-address", "AA:BB:CC:DD:EE:03 Bluetooth DMM");
      c.models = QStringList{ "ZOTEK ZT-5B *", "ZOTEK ZT-5BQ *", "ZOTEK ZT-300AB *", "ANENG AN9002 *" };
      c.probe = FrameFormat::ZotekBLE;
      return c;
    };
    auto waitFor = [](const std::function<bool()> &done)
    {
      QElapsedTimer t;
      t.start();
      while (!done() && t.elapsed() < 3000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    };
    {
      AddDeviceDlg dlg(&library);
      dlg.setDiscoverers(noSearch);
      int opened = 0;
      dlg.setProbePort([&](const Candidate &) { ++opened; return new FakeMeter(type3); });
      dlg.chooseConnection(AddDeviceDlg::Bluetooth);
      const Candidate c = zotekFind();
      dlg.addCandidate(c);
      dlg.chooseCandidate(c.key);
      waitFor([&] { return dlg.candidateModels(c.key).value(0) == "ZOTEK ZT-300AB *"; });
      check(dlg.candidateModels(c.key)
              == QStringList({ "ZOTEK ZT-300AB *", "ANENG AN9002 *", "BSIDE ZT-300AB *", "BABATools AD900 *",
                               "ZOTEK ZT-5B *", "ZOTEK ZT-5BQ *" }),
            "ZOTEK: the type-3 packet puts the ZT-300AB first: " + dlg.candidateModels(c.key).join(", "));
      dlg.chooseCandidate(c.key);
      check(opened == 1, "ZOTEK: listened to once");
      dlg.next();
      check(dlg.keys().value("DMM/model") == "ZOTEK ZT-300AB *",
            "ZOTEK: page 3 has the model it named: " + dlg.keys().value("DMM/model").toString());
    }
    {
      AddDeviceDlg dlg(&library);
      dlg.setDiscoverers(noSearch);
      FakeMeter *silent = nullptr;
      QObject *probe = nullptr;
      dlg.setProbePort([&](const Candidate &) { return silent = new FakeMeter(QByteArray()); });
      dlg.chooseConnection(AddDeviceDlg::Bluetooth);
      const Candidate c = zotekFind();
      dlg.addCandidate(c);
      dlg.chooseCandidate(c.key);
      probe = dlg.findChild<FrameProbe *>();
      check(probe && silent && silent->isOpen(), "ZOTEK: the meter is listened to");
      dlg.next();   // on before it said anything: the probe ends, the order stays
      check(!dlg.findChild<FrameProbe *>(), "ZOTEK: the probe ends with Next");
      check(dlg.keys().value("DMM/model") == "ZOTEK ZT-5B *",
            "ZOTEK silent: the first model as found: " + dlg.keys().value("DMM/model").toString());
    }
  }

  // 7. Bluetooth not usable: its tile off, the tooltip says why; a search
  //    that fails says so instead of "nothing found"
  {
    AddDeviceDlg dlg(&library);
    dlg.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>(); });
    auto *tile = dlg.findChild<QToolButton *>(QString("ui_connection%1").arg(int(AddDeviceDlg::Bluetooth)));
    dlg.setBluetoothCheck([] { return QString("Bluetooth is switched off."); });
    check(tile && !tile->isEnabled() && tile->toolTip().contains("switched off"),
          "Bluetooth off: the tile off, why in its tooltip: " + (tile ? tile->toolTip() : QString()));
    dlg.setBluetoothCheck([] { return QString(); });
    check(tile && tile->isEnabled() && !tile->toolTip().contains("cannot"), "Bluetooth usable: the tile on");

    class Failing : public Discoverer
    {
    public:
      void start() override
      {
        m_error = "Input/output error";
        QTimer::singleShot(0, this, &Discoverer::finished);
      }
    };
    dlg.setDiscoverers([](AddDeviceDlg::Connection) { return QList<Discoverer *>{ new Failing }; });
    dlg.chooseConnection(AddDeviceDlg::Bluetooth);
    QApplication::processEvents();
    QString shown;
    for (QLabel *l : dlg.findChildren<QLabel *>())
      if (l->text().contains("search failed"))
        shown = l->text();
    check(shown.contains("Input/output error"), "a failed search says why: " + shown);
  }

  if (failed)
    qWarning() << failed << "check(s) failed";
  else
    qInfo() << "all checks passed";
  return failed ? 1 : 0;
}
