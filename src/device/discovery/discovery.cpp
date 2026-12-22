// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/instrumentaddress.h"
#include "device/discovery/discovery.h"
#include "device/scpi/scpi.h"
#include "device/scpi/scpidescription.h"

#include <QSet>
#include <QCoreApplication>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSerialPortInfo>
#include <algorithm>

#include "device/dmmdecoder.h"
#include "device/framereader.h"
#include "device/decoders/dcttech.h"
#include "device/transports/hidpath.h"
#include "device/transports/hidrelay.h"
#include "device/transports/hidreader.h"   // hidapi
#include "device/transports/serial.h"
#include "device/transports/usbtmc.h"
#include "device/companion.h"
#include "service/mdnsbrowser.h"
#include "service/mdnsresponder.h"

#ifdef QTDMM_WITH_BLE
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothLocalDevice>
#include "device/transports/ble.h"
#include "device/transports/bleid.h"
#include "device/transports/blegatt.h"
#include "device/decoders/bthome.h"
#include "device/victronble.h"

#include <QLoggingCategory>
Q_DECLARE_LOGGING_CATEGORY(lcBle)
#endif

namespace
{
QString ids(quint16 vid, quint16 pid)
{
  return QString("%1:%2").arg(vid, 4, 16, QLatin1Char('0')).arg(pid, 4, 16, QLatin1Char('0'));
}

// the likeliest first: the model most people have with that cable
QStringList likeliestFirst(QStringList models, const QString &first)
{
  std::sort(models.begin(), models.end(), [](const QString &a, const QString &b)
  {
    return a.localeAwareCompare(b) < 0;
  });
  const int i = int(models.indexOf(first));
  if (i > 0)
    models.move(i, 0);
  return models;
}
}

// ---------------------------------------------------------------- families

QStringList Families::models(FrameFormat::DataFormat format, bool serial)
{
  QStringList out;
  for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
    if ((format == FrameFormat::Invalid || m.protocol == format) && (m.baud > 0) == serial)
      out << m.name;
  return likeliestFirst(out, QString());
}

QStringList Families::vendorModels(const QString &vendor)
{
  QStringList out;
  for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
    if (m.vendor == vendor && m.baud > 0)
      out << m.name;
  return likeliestFirst(out, QString());
}

QStringList Families::preferByName(QStringList models, const QString &deviceName)
{
  // the model the device names itself ("BENNING MM10-1" is "BENNING MM 10-1 *",
  // "KPS DMM9000BT" the "(Bluetooth)" entry), else the first word
  auto plain = [](QString name)
  {
    name.remove(QLatin1String(" (Bluetooth)"));
    if (name.endsWith(QLatin1String(" *")))
      name.chop(2);
    return name.remove(' ').toLower();
  };
  for (int i = 0; i < models.size(); ++i)
    if (!deviceName.isEmpty() && plain(models[i]) == plain(deviceName))
    {
      models.move(i, 0);
      return models;
    }
  const QString word = deviceName.section(' ', 0, 0);
  if (word.isEmpty())
    return models;
  for (int i = 0; i < models.size(); ++i)
    if (models[i].section(' ', 1, 1).startsWith(word, Qt::CaseInsensitive))
    {
      models.move(i, 0);
      break;
    }
  return models;
}

QString Families::usbTmcVendor(quint16 vid)
{
  switch (vid)
  {
    case 0x1AB1: return QStringLiteral("Rigol");
    case 0x2A8D:   // Keysight
    case 0x0957: return QStringLiteral("Keysight");   // the Agilent id Keysight kept
    case 0x0AAD: return QStringLiteral("Rohde & Schwarz");
    case 0xF4EC:
    case 0xF4ED: return QStringLiteral("Siglent");
    case 0x5345: return QStringLiteral("OWON");
    default: return {};
  }
}

QStringList Families::preferForUsbTmc(QStringList models, const QString &vendor, const QString &product)
{
  // the model of "Rigol DP832 *": its last word, without the "*"
  auto modelOf = [](QString name)
  {
    if (name.endsWith(QLatin1String(" *")))
      name.chop(2);
    return name.trimmed().section(' ', -1).toUpper();
  };
  QStringList named, own, others;
  // a whole word of the product: "DP832" matches "DP832", not "DP832A"
  static const QRegularExpression kNonWord(QStringLiteral("[^A-Z0-9]+"));
  const QStringList words = product.toUpper().split(kNonWord, Qt::SkipEmptyParts);
  for (const QString &m : std::as_const(models))
  {
    const bool ofVendor = !vendor.isEmpty() && m.startsWith(vendor + ' ');
    if (words.contains(modelOf(m)))
      named << m;
    else if (ofVendor)
      own << m;
    else
      others << m;
  }
  return named + own + others;
}

std::optional<Families::Family> Families::forUsb(quint16 vid, quint16 pid)
{
  const QString id = ids(vid, pid);
  if (id == "10c4:ea80" || id == "1a86:e429")
  {
    // the UT-D09 cable: the protocol of the UT61+ series, the UT171's or the UT181A's;
    // the UT8802 and UT8803 bench meters have the same CP2110 inside;
    // Voltcraft's VC-880 and VC-890 cables have the same CP2110
    QStringList models;
    for (const QString &m : Families::models(FrameFormat::UniTUT61Plus, true) + Families::models(FrameFormat::UniTUT171, true)
                              + Families::models(FrameFormat::UniTUT181A, true)
                              + Families::models(FrameFormat::VoltcraftVC880, true) + Families::models(FrameFormat::VoltcraftVC890, true)
                              + Families::models(FrameFormat::UniTUT8802, true) + Families::models(FrameFormat::UniTUT8803, true))
      models << m;
    return Family { QCoreApplication::translate("Discovery", "UNI-T UT61B+, UT61D+, UT61E+, UT161, UT171, UT181A, UT8802, UT8803 or Voltcraft VC-880, VC-890"), "UT-D09",
                    QCoreApplication::translate("Discovery", "Switch the meter on; it sends as soon as the cable is plugged in. "
                                                                  "A UT181A only with SETUP > Communication ON, again after every power-on; "
                                                                  "a UT171 with Usb switched on in its setup (hold Hz%); "
                                                                  "a Voltcraft VC-880 or VC-890 after REL/PC was held for 2 seconds."), "HID",
                    likeliestFirst(models, "Uni-Trend UT61E+") };
  }
  if (id == "1a86:e008" || id == "04fa:2490")
  {
    // the UT-D04 cable: an optical serial link, many UNI-T meters
    QStringList models;
    for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
      if (m.vendor == "Uni-Trend" && m.baud > 0 && m.protocol != FrameFormat::UniTUT61Plus)
        models << m.name;
    return Family { QCoreApplication::translate("Discovery", "UNI-T meter with the UT-D04 cable"), "UT-D04",
                    QCoreApplication::translate("Discovery", "Press RS232 (or PC) on the meter, else it sends nothing."), "HID",
                    likeliestFirst(models, "Uni-Trend UT61E") };
  }
  if (id == "0820:0001")
  {
    QStringList models;
    for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
      if (m.vendor == "Brymen" && m.baud == 0)
        models << m.name;
    return Family { QCoreApplication::translate("Discovery", "Brymen BM52x, BM82x or BM86x"), "BU-86X",
                    QCoreApplication::translate("Discovery", "Put the IR adapter on the meter and switch its PC link on."), "HID", likeliestFirst(models, QString()) };
  }
  if (id == "04d9:a052")
    return Family { QCoreApplication::translate("Discovery", "TFA AIRCO2NTROL CO2 monitor"), QString(), QString(), "HIDHOLTEK",
                    likeliestFirst(Families::models(FrameFormat::TfaAirControl, false), "TFA Dostmann AIRCO2NTROL Mini") };
  return std::nullopt;
}

QString Families::adapter(quint16 vid, quint16 pid)
{
  if (vid == 0x0403)
    return "FTDI";
  if (vid == 0x1a86 && (pid == 0x7523 || pid == 0x5523 || pid == 0x7522))
    return "CH340";
  if ((vid == 0x067b) || (vid == 0x0557 && pid == 0x2008))
    return "PL2303";
  if (vid == 0x10c4 && (pid == 0xea60 || pid == 0xea70 || pid == 0xea71))
    return "CP210x";
  return QString();
}

QString Families::board(quint16 vid, quint16 pid)
{
  switch (vid)
  {
    case 0x2341:
    case 0x2a03: return QStringLiteral("Arduino");
    case 0x2e8a: return QStringLiteral("Raspberry Pi Pico");
    case 0x303a: return QStringLiteral("ESP32");   // Espressif's own USB (S2, S3, C3, C6)
    case 0x239a: return QStringLiteral("Adafruit");
    case 0x2886: return QStringLiteral("Seeed");
    case 0x1b4f: return QStringLiteral("SparkFun");
    case 0x16c0: return pid == 0x0483 ? QStringLiteral("Teensy") : QString();
    case 0x0483: return pid == 0x5740 ? QStringLiteral("STM32") : QString();
    default: return QString();
  }
}

// ---------------------------------------------------------------- access

namespace
{
// The USB-HID cables and sensors whose node the user may open (udev, devd)
struct AccessCable
{
  const char *vid, *pid, *what, *name;
  const char *maker = nullptr;   ///< ids shared by many projects: only this maker's
  /// The udev match for its node.
  QString match() const
  {
    QString m = QString("KERNEL==\"hidraw*\", ATTRS{idVendor}==\"%1\", ATTRS{idProduct}==\"%2\"").arg(QLatin1String(vid), QLatin1String(pid));
    if (maker)
      m += QString(", ATTRS{manufacturer}==\"%1\"").arg(QLatin1String(maker));
    return m + ", TAG+=\"uaccess\"";
  }
};
const AccessCable kAccessCables[] = {
  { "1a86", "e008", "WCH CH9325 (UNI-T UT-D04)", "ut-d04-ch9325" },
  { "04fa", "2490", "Hoitek HE2325U (UNI-T UT-D04)", "ut-d04-he2325u" },
  { "10c4", "ea80", "SiLabs CP2110 (UNI-T UT-D09)", "ut-d09-cp2110" },
  { "1a86", "e429", "WCH CH9329 (UNI-T UT-D09)", "ut-d09-ch9329" },
  { "0820", "0001", "Brymen BU-86X", "brymen-bu86x" },
  { "04d9", "a052", "Holtek (TFA AIRCO2NTROL)", "holtek-co2" },
  { "16c0", "05df", "dcttech USB relay card", "dcttech-relay", HidRelayDevice::Manufacturer },
};
}   // namespace

QString devdRules()
{
  // on FreeBSD hidapi and the USB-TMC transport open /dev/ugenX.Y through
  // libusb: devd gives the node of a known cable or of a USB-TMC
  // instrument (an interface of class FE/03) to the group dialer
  QString rules = "# QtDMM on FreeBSD: the group dialer may open the USB-HID cables and sensors\n"
                  "# of meters and USB-TMC instruments (SCPI over USB), through libusb.\n"
                  "# Put this file into /usr/local/etc/devd/, then: service devd restart,\n"
                  "# pw groupmod dialer -m $USER, log in again and plug the device in again.\n";
  const QString action = QStringLiteral("\taction \"chgrp dialer /dev/$cdev && chmod 0660 /dev/$cdev\";\n};\n");
  for (const AccessCable &c : kAccessCables)
    rules += QString("\n# %3\nnotify 100 {\n\tmatch \"system\" \"USB\";\n\tmatch \"subsystem\" \"DEVICE\";\n"
                     "\tmatch \"type\" \"ATTACH\";\n\tmatch \"vendor\" \"0x%1\";\n\tmatch \"product\" \"0x%2\";\n")
               .arg(QLatin1String(c.vid), QLatin1String(c.pid), QLatin1String(c.what))
             + action;
  rules += "\n# USB-TMC instruments: an interface of class FE, subclass 03\n"
           "notify 100 {\n\tmatch \"system\" \"USB\";\n\tmatch \"subsystem\" \"INTERFACE\";\n"
           "\tmatch \"type\" \"ATTACH\";\n\tmatch \"intclass\" \"0xfe\";\n\tmatch \"intsubclass\" \"0x03\";\n"
           + action;
  return rules;
}

QString udevRules()
{
  QString rules = "# QtDMM: the logged-in user may open the USB-HID cables and sensors of meters,\n"
                  "# and each gets a link that stays the same across plugging in again and\n"
                  "# restarts as long as it is in the same USB port:\n"
                  "# /dev/qtdmm/<cable>-<USB port>, e.g. /dev/qtdmm/ut-d04-ch9325-pci-0000_00_14_0-usb-0_2_1_0\n";
  for (const AccessCable &c : kAccessCables)
    rules += QString("# %1\n%2, ENV{QTDMM_CABLE}=\"%3\"\n").arg(QLatin1String(c.what), c.match(), QLatin1String(c.name));
  // the stable link (HidPath finds the cable without it, too, when it is
  // the only one of its kind)
  rules += "\n# the stable link: the cable's name and its USB port\n"
           "KERNEL==\"hidraw*\", ENV{QTDMM_CABLE}==\"?*\", IMPORT{builtin}=\"path_id\"\n"
           "KERNEL==\"hidraw*\", ENV{QTDMM_CABLE}==\"?*\", ENV{ID_PATH_TAG}==\"?*\", "
           "SYMLINK+=\"qtdmm/$env{QTDMM_CABLE}-$env{ID_PATH_TAG}\"\n";
  // instruments on USB-TMC (oscilloscopes, bench meters, generators): the
  // kernel's usbtmc driver, any maker
  rules += "\n# USB-TMC instruments (SCPI over USB) through the kernel's usbtmc driver\n"
           "SUBSYSTEM==\"usbmisc\", KERNEL==\"usbtmc*\", TAG+=\"uaccess\"\n"
           "# ... and the same instruments through libusb (QTDMM_USBTMC_LIBUSB=1): the\n"
           "# USB device with an interface of class FE/03\n"
           "SUBSYSTEM==\"usb\", ENV{DEVTYPE}==\"usb_device\", ENV{ID_USB_INTERFACES}==\"*:fe03??:*\", TAG+=\"uaccess\"\n";
  return rules;
}

AccessProblem accessProblem(const QString &path, bool hid, quint16 vid, quint16 pid)
{
  AccessProblem a;
#ifdef Q_OS_LINUX
  const QFileInfo info(path);
  if (!info.exists() || (info.isReadable() && info.isWritable()))
    return a;
  a.problem = QCoreApplication::translate("Discovery", "No access: %1 belongs to %2:%3").arg(path, info.owner(), info.group());
  if (hid)
  {
    const QByteArray v = QByteArray::number(vid, 16).rightJustified(4, '0');
    const QByteArray p = QByteArray::number(pid, 16).rightJustified(4, '0');
    AccessCable cable { v.constData(), p.constData(), "", "" };
    for (const AccessCable &c : kAccessCables)
      if (v == c.vid && p == c.pid)
        cable = c;
    const QString rule = cable.match();
    a.fix = QCoreApplication::translate("Discovery", "A udev rule lets you open the cable. The packages of QtDMM install one; for the AppImage or "
               "Flatpak, put this line into /etc/udev/rules.d/70-qtdmm.rules:\n\n%1\n\n"
               "then load it and plug the cable in again:\n\n"
               "sudo udevadm control --reload-rules && sudo udevadm trigger").arg(rule);
  }
  else
  {
    const QString group = info.group().isEmpty() ? QStringLiteral("dialout") : info.group();
    a.fix = QCoreApplication::translate("Discovery", "Serial ports belong to the group %1. Add yourself to it:\n\n"
               "sudo usermod -aG %1 $USER\n\n"
               "then log out and in again.").arg(group);
  }
#else
  Q_UNUSED(path) Q_UNUSED(hid) Q_UNUSED(vid) Q_UNUSED(pid)
#endif
  return a;
}

AccessProblem usbTmcAccessProblem(const QString &path)
{
  AccessProblem a;
#ifdef Q_OS_LINUX
  // "usb:5345:1235" (libusb): a missing right shows when it is opened
  if (!path.startsWith('/'))
    return a;
  const QFileInfo info(path);
  if (!info.exists() || (info.isReadable() && info.isWritable()))
    return a;
  a.problem = QCoreApplication::translate("Discovery", "No access: %1 belongs to %2:%3").arg(path, info.owner(), info.group());
  a.fix = QCoreApplication::translate("Discovery", "A udev rule lets you open USB-TMC instruments. The packages of QtDMM install one; for the "
             "AppImage or Flatpak, put this line into /etc/udev/rules.d/70-qtdmm.rules:\n\n%1\n\n"
             "then load it and plug the instrument in again:\n\n"
             "sudo udevadm control --reload-rules && sudo udevadm trigger")
            .arg(QStringLiteral("SUBSYSTEM==\"usbmisc\", KERNEL==\"usbtmc*\", TAG+=\"uaccess\""));
#else
  Q_UNUSED(path)
#endif
  return a;
}

// ---------------------------------------------------------------- USB-HID

void UsbDiscoverer::start()
{
  // hidapi only enumerates (no device but a relay card is opened): quick, but after start()
  // returned, so the caller has its connections in place
  QTimer::singleShot(0, this, [this]
  {
    struct hid_device_info *devs = hid_enumerate(0, 0);
    for (struct hid_device_info *d = devs; d; d = d->next)
    {
      const std::optional<Families::Family> family = Families::forUsb(d->vendor_id, d->product_id);
      if (!family)
        continue;
      const QString path = QString::fromLatin1(d->path);
      // the udev link (/dev/qtdmm/...) when there is one: it stays across plugs
      const QString link = HidPath::linkFor(path);
      const QString place = link.isEmpty() ? path : link;
      Candidate c;
      c.kind = Candidate::UsbCable;
      c.key = path;
      c.title = family->title;
      c.detail = family->cable.isEmpty() ? place : QCoreApplication::translate("Discovery", "%1 cable · %2").arg(family->cable, place);
      c.hint = family->hint;
      c.models = family->models;
      c.keys.insert("Port settings/device", QString("%1 0x%2:0x%3 %4").arg(family->portType)
                                              .arg(d->vendor_id, 4, 16, QLatin1Char('0'))
                                              .arg(d->product_id, 4, 16, QLatin1Char('0')).arg(place));
      const AccessProblem a = accessProblem(path, true, d->vendor_id, d->product_id);
      c.problem = a.problem;
      c.fix = a.fix;
      Q_EMIT found(c);
    }
    hid_free_enumeration(devs);
    // the relay cards: their ids are shared, so by maker and product, and
    // read for the serial number (that switches nothing)
    for (const HidRelayDevice::Card &card : HidRelayDevice::backend().cards())
    {
      const int relays = DecoderDcttech::relaysOf(card.product);
      const QString entry = HidRelayDevice::entryFor(card);
      const QString place = entry.section(' ', -1);
      Candidate c;
      c.kind = Candidate::UsbCable;
      c.key = card.path;
      c.title = QCoreApplication::translate("Discovery", "USB relay card (dcttech %1)").arg(card.product);
      c.detail = card.serial.isEmpty() ? place : QCoreApplication::translate("Discovery", "serial number %1 · %2").arg(card.serial, place);
      c.models = likeliestFirst(Families::models(FrameFormat::DcttechRelay, false), QString("dcttech USBRelay%1 *").arg(relays));
      c.keys.insert("Port settings/device", entry);
      const AccessProblem a = accessProblem(card.path, true, HidRelayDevice::VendorId, HidRelayDevice::ProductId);
      c.problem = a.problem;
      c.fix = a.fix;
      Q_EMIT found(c);
    }
    Q_EMIT finished();
  });
}

// ---------------------------------------------------------------- USB-TMC

// a new SCPI decoder belongs here, or in the serial-only list of tests/test_discovery.cpp
bool Families::isScpi(FrameFormat::DataFormat format)
{
  switch (format)
  {
    case FrameFormat::OwonSDS:
    case FrameFormat::OwonSPM:
    case FrameFormat::OwonSPE:
    case FrameFormat::OpenOSC:
    case FrameFormat::RigolDG:
    case FrameFormat::SiglentSDG:
    case FrameFormat::ScpiPsu:
    case FrameFormat::ScpiLoad:
    case FrameFormat::OwonVDS:
    case FrameFormat::QtDMMRemote:
    case FrameFormat::ScpiCapture:
    case FrameFormat::ScpiDmm:
    case FrameFormat::ScpiCustom:
      return true;
    default:
      return false;
  }
}

QStringList Families::scpiModels()
{
  QStringList all;
  for (int f = 0; f < FrameFormat::EndOfList; ++f)
    if (isScpi(FrameFormat::DataFormat(f)))
      all += models(FrameFormat::DataFormat(f), true);
  return all;
}

QStringList Families::modelsForIdn(const QString &response)
{
  const Scpi::Identity idn = Scpi::identity(response);
  if (!idn.isValid())
    return {};
  // another QtDMM (vendor "QtDMM", whatever its model field): read as a QtDMM
  if (idn.vendor.compare(QLatin1String("QtDMM"), Qt::CaseInsensitive) == 0)
    return models(FrameFormat::QtDMMRemote, true);
  // the user's own descriptions say which answer is theirs: before the models
  // the model field names, as for a USB product
  QStringList named = ScpiDescription::modelsForIdn(response);
  const QStringList ordered = preferForUsbTmc(Families::scpiModels(), QString(), idn.model);
  static const QRegularExpression kNonWord(QStringLiteral("[^A-Z0-9]+"));
  const QStringList words = idn.model.toUpper().split(kNonWord, Qt::SkipEmptyParts);
  // a model of several words ("SDG1032X Plus") only by all of them, and before
  // the one that is its first word
  for (const QString &m : ordered)
    if (!named.contains(m) && QString(m).remove(QLatin1String(" *")).endsWith(' ' + idn.model.trimmed(), Qt::CaseInsensitive))
      named << m;
  for (const QString &m : ordered)
  {
    const QString last = QString(m).remove(QLatin1String(" *")).trimmed().section(' ', -1).toUpper();
    if (!named.contains(m) && last != QLatin1String("PLUS") && words.contains(last))
      named << m;
  }
  return named;
}

void UsbTmcDiscoverer::start()
{
  QTimer::singleShot(0, this, [this]
  {
    QStringList ports;
    UsbTmc::availablePorts(ports);
    for (const QString &entry : ports)
    {
      const QString path = UsbTmc::pathForEntry(entry);
      const UsbTmc::Info info = UsbTmc::info(path);
      // the OWON SDS200 scopes call themselves "System CPU Oscilloscope": their ids tell
      const QString known = info.vid == 0x5345 && info.pid == 0x1235 ? QStringLiteral("OWON SDS215S") : QString();
      const QString name = !known.isEmpty() ? known : QString("%1 %2").arg(info.manufacturer, info.product).trimmed();
      Candidate c;
      c.kind = Candidate::UsbCable;
      c.key = path;
      c.title = name.isEmpty() ? QCoreApplication::translate("Discovery", "USB-TMC instrument") : name;
      c.detail = info.vid ? QString("USB-TMC %1:%2 · %3").arg(info.vid, 4, 16, QLatin1Char('0')).arg(info.pid, 4, 16, QLatin1Char('0')).arg(path)
                          : QString("USB-TMC · %1").arg(path);
      c.hint = QCoreApplication::translate("Discovery", "An instrument that speaks SCPI over USB. Choose its model.");
      // the models whose protocol is SCPI lines, which USB-TMC carries; the
      // maker's first by the USB vendor id, the one the product names
      // before them ("Rigol" 0x1AB1, product "DP832"). No *IDN?: opening
      // the instrument here would disturb a program that uses it.
      c.models = Families::preferForUsbTmc(Families::preferByName(Families::scpiModels(), name), Families::usbTmcVendor(info.vid), info.product);
      c.keys.insert("Port settings/device", entry);
      const AccessProblem a = usbTmcAccessProblem(path);
      c.problem = a.problem;
      c.fix = a.fix;
      Q_EMIT found(c);
    }
    Q_EMIT finished();
  });
}

// ---------------------------------------------------------------- serial

void SerialDiscoverer::start()
{
  QTimer::singleShot(0, this, [this]
  {
    for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts())
    {
      // the kernel lists ttyS0..31 whether or not there is a UART: only USB
      // adapters (they say who made them) and named ports count here
      if (!p.hasVendorIdentifier() && p.description().isEmpty())
        continue;
#ifdef Q_OS_WIN
      const QString port = p.portName();
#else
      const QString port = p.systemLocation();
#endif
      Candidate c;
      c.kind = Candidate::Serial;
      c.key = port;
      const QString chip = p.hasVendorIdentifier() ? Families::adapter(p.vendorIdentifier(), p.productIdentifier())
                                                   : QString();
      const QString board = p.hasVendorIdentifier() ? Families::board(p.vendorIdentifier(), p.productIdentifier())
                                                    : QString();
      c.detail = p.manufacturer().isEmpty() ? port : QString("%1 · %2").arg(p.manufacturer(), port);
      if (!board.isEmpty())
      {
        // a board with its own USB: the microcontroller device first, the
        // meters after it (a sketch may imitate one)
        c.title = QCoreApplication::translate("Discovery", "Microcontroller board (%1)").arg(board);
        c.hint = QCoreApplication::translate("Discovery", "If it prints its values as text lines (Serial Plotter, Teleplot), "
                                                          "choose the microcontroller.");
        c.models = Families::models(FrameFormat::TextLines, true);
        for (const QString &m : Families::models(FrameFormat::Invalid, true))
          if (!c.models.contains(m))
            c.models << m;
      }
      else if (!chip.isEmpty())
      {
        // the chip of meter cables and of many boards (Nano clones, ESP32 DevKit) alike
        c.title = QCoreApplication::translate("Discovery", "USB-serial adapter (%1)").arg(chip);
        c.hint = QCoreApplication::translate("Discovery", "A meter's cable or a microcontroller board, QtDMM cannot tell yet: "
                                                          "choose the model.");
      }
      else
      {
        c.title = QCoreApplication::translate("Discovery", "Serial port");
        c.hint = QCoreApplication::translate("Discovery", "Which meter is on it, QtDMM cannot tell yet: choose the model.");
      }
      c.keys.insert("Port settings/device", SerialDevice::stableDevice("SERIAL " + port));   // by-id, as saved
      const AccessProblem a = accessProblem(port, false);
      c.problem = a.problem;
      c.fix = a.fix;
      Q_EMIT found(c);
    }
    Q_EMIT finished();
  });
}

// ---------------------------------------------------------------- network

void BridgeDiscoverer::start()
{
  m_browser = new MdnsBrowser(this);
  connect(m_browser, &MdnsBrowser::found, this, [this](const MdnsBrowser::Service &s)
  {
    const QString where = s.address.isNull() ? s.host : s.address.toString();
    QString host = s.host;
    if (host.endsWith(".local"))
      host.chop(6);
    const QString device = s.txt.value("name", s.txt.value("device"));
    Candidate c;
    c.kind = Candidate::Network;
    c.key = QString("%1:%2").arg(where).arg(s.port);
    c.title = QCoreApplication::translate("Discovery", "qtdmm-bridge on %1").arg(host);
    c.detail = device.isEmpty() ? c.key : QString("%1 · %2").arg(device, c.key);
    c.hint = QCoreApplication::translate("Discovery", "Which meter is on it, QtDMM cannot tell yet: choose the model.");
    c.keys.insert("Port settings/device", "RFC2217 " + c.key);
    Q_EMIT found(c);
  });
  connect(m_browser, &MdnsBrowser::finished, this, &Discoverer::finished);
  m_browser->browse("_qtdmm-bridge._tcp.local", 3000);
}

void InstrumentNetDiscoverer::start()
{
  // the SCPI port from SRV; LXI announces its web page, SCPI is on 5025 there
  const std::pair<const char *, bool> services[] = { { "_scpi-raw._tcp.local", true }, { "_lxi._tcp.local", false } };
  m_seen.clear();
  m_rawHosts.clear();
  m_visa.clear();
  for (const auto &[service, ownPort] : services)
  {
    auto *browser = new MdnsBrowser(this);
    m_browsers << browser;
    ++m_running;
    connect(browser, &MdnsBrowser::found, this, [this, ownPort](const MdnsBrowser::Service &s)
    {
      const QString where = s.address.isNull() ? s.host : s.address.toString();
      if (ownPort)
        m_rawHosts.insert(where);
      const quint16 port = ownPort ? s.port : InstrumentAddress::kScpiPort;
      QString name = s.instance;
      name.remove(QRegularExpression(QStringLiteral("\\.?_(scpi-raw|lxi)\\._tcp.*$")));
      // this QtDMM's own SCPI server announces itself too: not a device to add
      const bool qtdmm = name.startsWith(QLatin1String("QtDMM "));
      if (qtdmm && MdnsResponder::announcedHere(name) && Companion::isLocalHost(where))
        return;
      Candidate c;
      c.kind = Candidate::Network;
      c.key = QString("%1:%2").arg(where).arg(port);
      if (m_seen.contains(c.key))
        return;
      m_seen.insert(c.key);
      if (qtdmm)
      {
        // another QtDMM (another profile, another computer): its meter's values
        const QString model = s.txt.value("model");
        c.title = name;
        c.detail = model.isEmpty() ? QString("QtDMM · %1").arg(c.key) : QString("%1 · %2").arg(model, c.key);
        c.hint = QCoreApplication::translate("Discovery", "Another QtDMM: reads the values of its meter.");
        c.models = Families::models(FrameFormat::QtDMMRemote, true);
        c.keys.insert("Port settings/device", "TCPIP " + c.key);
        Q_EMIT found(c);
        return;
      }
      c.title = name.isEmpty() ? QCoreApplication::translate("Discovery", "SCPI instrument") : name;
      c.detail = QString("SCPI · %1").arg(c.key);
      c.hint = QCoreApplication::translate("Discovery", "An instrument that speaks SCPI on the network. Choose its model.");
      c.models = Families::preferByName(Families::scpiModels(), name);
      c.keys.insert("Port settings/device", "TCPIP " + c.key);
      Q_EMIT found(c);
    });
    connect(browser, &MdnsBrowser::finished, this, &InstrumentNetDiscoverer::browserDone);
    browser->browse(QString::fromLatin1(service), 3000);
  }
  browseVisa(QStringLiteral("_hislip._tcp"), true);
  browseVisa(QStringLiteral("_vxi-11._tcp"), false);
}

void InstrumentNetDiscoverer::browseVisa(const QString &type, bool hislip)
{
  auto *browser = new MdnsBrowser(this);
  m_browsers << browser;
  ++m_running;
  connect(browser, &MdnsBrowser::found, this, [this, type, hislip](const MdnsBrowser::Service &s)
  {
    QString name = s.instance;
    if (const qsizetype end = name.indexOf(type); end >= 0)
      name.truncate(end);
    if (name.endsWith('.'))
      name.chop(1);
    if (name.startsWith(QLatin1String("QtDMM ")))
      return;   // offered by its SCPI port
    const QString where = s.address.isNull() ? s.host : s.address.toString();
    const QString device = !hislip ? QStringLiteral("inst0")
                           : s.port == InstrumentAddress::kHislipPort ? QStringLiteral("hislip0")
                                                                      : QStringLiteral("hislip0,%1").arg(s.port);
    Candidate c;
    c.kind = Candidate::Network;
    c.key = QStringLiteral("TCPIP0::%1::%2::INSTR").arg(where, device);
    c.title = name.isEmpty() ? QCoreApplication::translate("Discovery", "SCPI instrument") : name;
    c.detail = QString("%1 · %2").arg(hislip ? QStringLiteral("HiSLIP") : QStringLiteral("VXI-11"), where);
    c.hint = QCoreApplication::translate("Discovery", "An instrument that speaks SCPI on the network. Choose its model.");
    c.models = Families::preferByName(Families::scpiModels(), name);
    c.keys.insert("Port settings/device", c.key);
    if (hislip || !m_visa.contains(where))
      m_visa.insert(where, c);
  });
  connect(browser, &MdnsBrowser::finished, this, &InstrumentNetDiscoverer::browserDone);
  browser->browse(type + QStringLiteral(".local"), 3000);
}

void InstrumentNetDiscoverer::browserDone()
{
  if (--m_running > 0)
    return;
  // the SCPI port is the simpler way to the same instrument
  const QMap<QString, Candidate> visa = std::exchange(m_visa, {});
  for (auto it = visa.cbegin(); it != visa.cend(); ++it)
    if (!m_rawHosts.contains(it.key()))
      Q_EMIT found(it.value());
  Q_EMIT finished();
}

void InstrumentNetDiscoverer::stop()
{
  for (MdnsBrowser *b : std::as_const(m_browsers))
    if (b->isActive())
      b->stop();
}

void BridgeDiscoverer::stop()
{
  if (m_browser && m_browser->isActive())
    m_browser->stop();
}

// ---------------------------------------------------------------- Bluetooth

struct BleDiscoverer::Private
{
#ifdef QTDMM_WITH_BLE
  QBluetoothDeviceDiscoveryAgent *agent = nullptr;
  QSet<QString> seen;
  QHash<QString, QString> logged;   ///< what the debug log said of each address last
#endif
};

BleDiscoverer::BleDiscoverer(QObject *parent) :
  Discoverer(parent),
  d(new Private)
{
}

BleDiscoverer::~BleDiscoverer()
{
  delete d;
}

QString BleDiscoverer::unavailable()
{
#ifdef QTDMM_WITH_BLE
  // on Linux the adapters come from BlueZ: none also when bluetoothd is not running
  const QList<QBluetoothHostInfo> hosts = QBluetoothLocalDevice::allDevices();
  if (hosts.isEmpty())
    return QCoreApplication::translate("Discovery", "No Bluetooth adapter found (or the Bluetooth service is not running).");
  for (const QBluetoothHostInfo &host : hosts)
    if (QBluetoothLocalDevice(host.address()).hostMode() != QBluetoothLocalDevice::HostPoweredOff)
      return QString();
  return QCoreApplication::translate("Discovery", "Bluetooth is switched off.");
#else
  return QCoreApplication::translate("Discovery", "This build of QtDMM has no Bluetooth.");
#endif
}

void BleDiscoverer::start()
{
#ifdef QTDMM_WITH_BLE
  // one scan for everything: two agents at once get in each other's way
  d->agent = new QBluetoothDeviceDiscoveryAgent(this);
  // long enough for meters that advertise seldom (the HP-570C-APP showed
  // after up to 15 s in a user's bluetoothctl scans)
  d->agent->setLowEnergyDiscoveryTimeout(20000);
  auto take = [this](const QBluetoothDeviceInfo &info)
  {
    const QString address = bleDeviceId(info);
    if (d->seen.contains(address))
      return;
    // every device as Qt sees it, when it changes (QT_LOGGING_RULES
    // "qtdmm.ble.debug=true"): why a meter is not offered
    if (lcBle().isDebugEnabled())
    {
      QStringList uuids, companies;
      for (const QBluetoothUuid &u : info.serviceUuids())
        uuids << u.toString(QUuid::WithoutBraces);
      for (quint16 id : info.manufacturerIds())
        companies << QString("0x%1: %2").arg(id, 4, 16, QChar('0')).arg(QString(info.manufacturerData(id).toHex(' ')));
      const QString line = QString("name \"%1\" services [%2] manufacturer data [%3]")
                             .arg(info.name(), uuids.join(", "), companies.join("; "));
      if (d->logged.value(address) != line)
      {
        d->logged.insert(address, line);
        qCDebug(lcBle).noquote() << "scan:" << address << line;
      }
    }
    Candidate c;
    c.kind = Candidate::Bluetooth;
    c.key = address;
    const QByteArray btHome = info.serviceData(QBluetoothUuid(quint16(DecoderBTHome::kServiceUuid)));
    if (!btHome.isEmpty())
    {
      // a board or sensor that sends BTHome v2: what it sends, as a hint
      c.title = info.name().isEmpty() ? QCoreApplication::translate("Discovery", "BTHome device") : info.name();
      c.models = Families::models(FrameFormat::BTHome, false);
      QStringList what;
      if (const auto adv = DecoderBTHome::parse(btHome))
      {
        if (adv->encrypted)
          what << QCoreApplication::translate("Discovery", "encrypted (not read yet)");
        for (const DecoderBTHome::Object &o : adv->objects)
          if (o.isValue)
            what << o.name;
      }
      c.hint = what.isEmpty() ? QCoreApplication::translate("Discovery", "Sends BTHome v2.")
                              : QCoreApplication::translate("Discovery", "Sends BTHome v2: %1.").arg(what.join(", "));
    }
    else if (info.manufacturerIds().contains(VictronBle::CompanyId))
    {
      c.title = info.name().isEmpty() ? QCoreApplication::translate("Discovery", "Victron device") : QCoreApplication::translate("Discovery", "Victron %1").arg(info.name());
      c.hint = QCoreApplication::translate("Discovery", "The device key is in the VictronConnect app: Product info, Instant readout.");
      c.models = Families::preferByName(Families::models(FrameFormat::VictronBLE, false), info.name());
    }
    else
    {
      // the GATT meters, by service or name
      for (int f = 0; f < FrameFormat::EndOfList; ++f)
      {
        const auto profile = BleGattDevice::profile(FrameFormat::DataFormat(f));
        if (!profile)
          continue;
        if (profile->matches(info.name(), info.serviceUuids(), info.manufacturerIds()))
          c.models += Families::models(FrameFormat::DataFormat(f), false);
      }
      c.models = Families::preferByName(c.models, info.name());
      if (c.models.isEmpty())
        return;
      // several meters of one name whose frames tell them apart (ZOTEK's
      // "Bluetooth DMM"): the first frame chooses
      FrameFormat::DataFormat format = FrameFormat::Invalid;
      for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
        if (m.name == c.models.first())
          format = m.protocol;
      const auto decoder = DmmDecoder::getInstance(format);
      if (c.models.size() > 1 && decoder && decoder->tellsModel())
        c.probe = format;
      c.title = info.name().isEmpty() ? QCoreApplication::translate("Discovery", "Bluetooth meter") : info.name();
      c.hint = QCoreApplication::translate("Discovery", "Switch Bluetooth on at the meter.");
    }
    d->seen.insert(address);
    c.detail = info.rssi() != 0 ? QString("%1 · %2 dBm").arg(address).arg(info.rssi()) : address;
    c.keys.insert("Port settings/ble-address", QString("%1 %2").arg(address, info.name()).trimmed());
    Q_EMIT found(c);
  };
  connect(d->agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, take);
  connect(d->agent, &QBluetoothDeviceDiscoveryAgent::deviceUpdated, this,
          [take](const QBluetoothDeviceInfo &info, QBluetoothDeviceInfo::Fields) { take(info); });
  connect(d->agent, &QBluetoothDeviceDiscoveryAgent::finished, this, &Discoverer::finished);
  connect(d->agent, &QBluetoothDeviceDiscoveryAgent::canceled, this, &Discoverer::finished);
  connect(d->agent, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this, [this]
  {
    // said, not only a search that found nothing
    m_error = d->agent->errorString();
    qCWarning(lcBle) << "search failed:" << m_error;
    Q_EMIT finished();
  });
  d->agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
  // the search for all kinds: with the helper while a protocol wants it
  // (HP-570C-APP), it cannot know which meter is looked for
  for (int f = 0; f < FrameFormat::EndOfList; ++f)
    if (const auto p = BleGattDevice::profile(FrameFormat::DataFormat(f)); p && p->helperScan)
    {
      bleHelperScan(d->agent, d->agent->lowEnergyDiscoveryTimeout());
      break;
    }
#else
  QTimer::singleShot(0, this, &Discoverer::finished);
#endif
}

void BleDiscoverer::stop()
{
#ifdef QTDMM_WITH_BLE
  if (d->agent && d->agent->isActive())
    d->agent->stop();
#endif
}

// ---------------------------------------------------------------- probe

FrameProbe::FrameProbe(QIODevice *port, FrameFormat::DataFormat format, QObject *parent) :
  QObject(parent),
  m_port(port),
  m_decoder(DmmDecoder::getInstance(format))
{
  if (m_port)
    m_port->setParent(this);
  m_timeout.setSingleShot(true);
  connect(&m_timeout, &QTimer::timeout, this, [this] { finish({}); });
}

FrameProbe::~FrameProbe()
{
  if (m_reader)
    m_reader->setHandle(nullptr);
  if (m_port)
    m_port->close();
}

void FrameProbe::start(int timeoutMs)
{
  if (!m_port || !m_decoder || (!m_port->isOpen() && !m_port->open(QIODevice::ReadWrite)))
  {
    QTimer::singleShot(0, this, [this] { finish({}); });
    return;
  }
#ifdef QTDMM_WITH_BLE
  if (auto *gatt = qobject_cast<BleGattDevice *>(m_port))
  {
    connect(gatt, &BleGattDevice::finished, this, [this] { finish({}); });
    // a meter whose device information tells the model (OWON) tells it
    // before the first frame
    connect(gatt, &BleGattDevice::infoRead, this, [this](const QByteArray &info)
    {
      const QStringList models = m_decoder->modelsFromInfo(info);
      if (!models.isEmpty())
        finish(models);
    });
  }
#endif
  m_reader = new FrameReader(this);
  m_reader->setDecoder(m_decoder);
  m_reader->setHandle(m_port);
  connect(m_reader, &FrameReader::readEvent, this, [this](const QByteArray &frame)
  {
    finish(m_decoder->modelsFromFrame(frame));
  });
  m_timeout.start(timeoutMs);
}

void FrameProbe::finish(const QStringList &models)
{
  if (m_done)
    return;
  m_done = true;
  m_timeout.stop();
  Q_EMIT finished(models);
}

QIODevice *FrameProbe::blePort(const Candidate &candidate)
{
#ifdef QTDMM_WITH_BLE
  for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
    if (!candidate.models.isEmpty() && m.name == candidate.models.first())
      return new BleGattDevice(m, candidate.keys.value("Port settings/ble-address").toString());
#else
  Q_UNUSED(candidate);
#endif
  return nullptr;
}
