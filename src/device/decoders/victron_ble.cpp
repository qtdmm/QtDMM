// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/victron_ble.h"

#include <limits>

#include <QCoreApplication>

#include "core/siprefix.h"
#include "device/victronble.h"

// Bluetooth devices: baud/bits/parity are meaningless, the port string
// carries the address, the key and the chosen fields. Verified live with a
// SmartShunt 500A/50mV, a SmartSolar MPPT 100/20 48V and a Phoenix Inverter
// 12V 500VA (2026-09-21). 6000 counts: the analog meter's full scale then
// fits 12/24/48 V systems (13.23 V -> 60 V); the chargers show whole watts,
// 1000 counts = a 1 kW scale.
static const bool registered = []() {
  DmmDecoder::addConfig({"Victron", "SmartShunt", "", 0, FrameFormat::VictronBLE, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 7});
  DmmDecoder::addConfig({"Victron", "BMV-712 Smart *", "", 0, FrameFormat::VictronBLE, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 7});
  DmmDecoder::addConfig({"Victron", "SmartSolar MPPT", "", 0, FrameFormat::VictronBLE, 8, 1, 1, 0, 1000, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Victron", "BlueSolar MPPT *", "", 0, FrameFormat::VictronBLE, 8, 1, 1, 0, 1000, 0, 0, 0, "", "", 6});
  DmmDecoder::addConfig({"Victron", "Phoenix Inverter Smart", "", 0, FrameFormat::VictronBLE, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 4});
  return true;
}();

namespace
{
using Value = DecoderVictronBLE::Value;

Value value(const char *id, double dval, int decimals, const QString &unit, const QString &special, bool valid = true)
{
  Value v;
  v.id = id;
  v.dval = dval;
  v.val = QString::number(dval, 'f', decimals);
  v.unit = unit;
  v.special = special;
  v.valid = valid;
  return v;
}

Value invalid(const char *id, const QString &unit, const QString &special)
{
  return value(id, 0, 0, unit, special, false);
}

// The time to go as the display shows it: below an hour in minutes, from
// an hour on in hours with a decimal (90 min is 1.5 h), no days. The value
// stays in minutes, so graph, min/max and the recording keep one unit
// (ReadingAdapter takes Victron's "h" as min). 0xFFFF, none while charging:
// "--" as in VictronConnect, no number, a gap in the graph
Value timeToGo(quint32 minutes)
{
  if (minutes == 0xFFFF)
  {
    Value v = value("TTG", 0, 0, "h", "DC");
    v.dval = std::numeric_limits<double>::quiet_NaN();
    v.val = "--";
    return v;
  }
  Value v = value("TTG", minutes, 0, "min", "DC");
  if (minutes >= 60)
  {
    v.val = QString::number(minutes / 60.0, 'f', 1);
    v.unit = "h";
  }
  return v;
}
}

std::optional<DmmDecoder::DmmResponse> DecoderVictronBLE::decode(const QByteArray &data, int /*id*/)
{
  m_result = {};
  // one frame carries both displays: main is id 0, the second id 1 (and
  // channels 2 in the table, so the display shows it)
  m_result.main().id = 0;
  DmmChannel &secondValue = m_result.addChannel(1);
  m_result.showBar = true;

  // "<type hex><plaintext hex> [<main> <second>]\n", see
  // VictronBle::frame()
  const QList<QByteArray> parts = data.trimmed().split(' ');
  const QByteArray bytes = QByteArray::fromHex(parts.value(0));
  if (bytes.size() < 2)
    return std::nullopt;
  const quint8 type = quint8(bytes[0]);
  const QList<Value> all = values(type, bytes.mid(1));
  if (all.isEmpty())
    return std::nullopt;

  auto pick = [&](const QString &wanted, int fallback) -> const Value *
  {
    for (const Value &v : all)
      if (!wanted.isEmpty() && v.id == wanted)
        return &v;
    return wanted.isEmpty() && fallback >= 0 && fallback < all.size() ? &all[fallback] : nullptr;
  };
  const Value *main = pick(QString::fromLatin1(parts.value(1)), 0);
  const QString secondId = QString::fromLatin1(parts.value(2));
  const Value *second = secondId == "-" ? nullptr : pick(secondId, 1);
  if (!main || !main->valid)
    return std::nullopt;   // unknown field, or no reading for it yet

  // the field's name as the device settings list it ("Battery voltage")
  const QList<VictronBle::Field> fields = VictronBle::fields(type);
  auto name = [&fields](const Value &v)
  {
    for (const VictronBle::Field &f : fields)
      if (v.id == QLatin1String(f.id))
        return QCoreApplication::translate("VictronBle", f.label);
    return QString();
  };
  m_result.main().name = name(*main);
  m_result.main().dval = main->dval;
  m_result.main().val = main->val;
  m_result.main().unit = main->unit;
  m_result.main().special = main->special;
  m_result.main().noValue = std::isnan(main->dval);   // "--": no number shown
  auto fill = [&name](DmmChannel &c, const Value *v)
  {
    if (!v)
      return;   // none chosen: the display cleared
    c.name = name(*v);
    if (!v->valid)
      return;   // no reading for it now
    c.dval = v->dval;
    c.val = v->val;
    c.unit = v->unit;
    c.noValue = std::isnan(v->dval);
  };
  fill(secondValue, second);
  // all the other fields after them, always, in the record's order (ids
  // 2 ..., 1 ... with no second value); a third and fourth id of the lines
  // of before 27.1 are left aside
  int next = second ? 2 : 1;
  if (!second)
    m_result.channels.removeLast();   // no empty second value
  for (const Value &v : all)
    if (&v != main && &v != second)
      fill(m_result.addChannel(next++), &v);
  return m_result;
}

QList<Value> DecoderVictronBLE::values(quint8 readoutType, const QByteArray &plain)
{
  switch (readoutType)
  {
    case VictronBle::BatteryMonitor: return batteryMonitor(plain);
    case VictronBle::SolarCharger:   return solarCharger(plain);
    case VictronBle::Inverter:       return inverter(plain);
    default:                         return {};
  }
}

// Remaining time u16 min (0xFFFF: none, while charging) | voltage s16 /100 V | alarm u16 | aux u16 |
// aux mode 2 | current s22 /1000 A | consumed Ah u20 /10 | SOC u10 /10 %
QList<Value> DecoderVictronBLE::batteryMonitor(const QByteArray &plain)
{
  VictronBle::BitReader r(plain);
  const quint32 ttg = r.unsignedBits(16);
  const qint32 voltage = r.signedBits(16);
  const bool voltageComplete = r.ok();
  r.unsignedBits(16);                            // alarm reason
  const quint32 aux = r.unsignedBits(16);
  const quint32 auxMode = r.unsignedBits(2);
  const qint32 current = r.signedBits(22);
  const bool currentComplete = r.ok();
  const quint32 consumed = r.unsignedBits(20);
  const quint32 soc = r.unsignedBits(10);

  QList<Value> v;
  const bool vOk = voltage != 0x7FFF && voltageComplete;
  const bool iOk = current != 0x1FFFFF && currentComplete;
  v << (vOk ? value("V", voltage / 100.0, 2, "V", "DC") : invalid("V", "V", "DC"));
  v << (iOk ? value("I", current / 1000.0, 3, "A", "DC") : invalid("I", "A", "DC"));
  v << (vOk && iOk ? value("P", voltage / 100.0 * current / 1000.0, 1, "W", "DC") : invalid("P", "W", "DC"));
  v << (soc != 0x3FF ? value("SOC", soc / 10.0, 1, "%", "DC") : invalid("SOC", "%", "DC"));
  v << (consumed != 0xFFFFF ? value("AH", -(consumed / 10.0), 1, "Ah", "DC") : invalid("AH", "Ah", "DC"));
  v << timeToGo(ttg);
  switch (auxMode)
  {
    case 0: v << value("AUX", qint16(aux) / 100.0, 2, "V", "DC"); break;            // starter battery
    case 1: v << value("AUX", aux / 100.0, 2, "V", "DC"); break;                    // midpoint
    case 2: v << (aux != 0xFFFF ? value("AUX", aux / 100.0 - 273.15, 1, "C", "TE") // temperature, K -> °C
                                : invalid("AUX", "C", "TE")); break;
    default: v << invalid("AUX", "", "DC"); break;                                  // disabled
  }
  return v;
}

// Charge state u8 | error u8 | battery voltage s16 /100 V | battery current
// s16 /10 A | yield today u16 *10 Wh | PV power u16 W | load current u9 /10 A
QList<Value> DecoderVictronBLE::solarCharger(const QByteArray &plain)
{
  VictronBle::BitReader r(plain);
  r.unsignedBits(8);                             // charge state
  r.unsignedBits(8);                             // charger error
  const qint32 voltage = r.signedBits(16);
  const bool voltageComplete = r.ok();
  const qint32 current = r.signedBits(16);
  const bool currentComplete = r.ok();
  const quint32 yield = r.unsignedBits(16);
  const quint32 power = r.unsignedBits(16);
  const quint32 load = r.unsignedBits(9);

  QList<Value> v;
  v << (power != 0xFFFF ? value("PV", power, 0, "W", "DC") : invalid("PV", "W", "DC"));
  v << (voltage != 0x7FFF && voltageComplete ? value("V", voltage / 100.0, 2, "V", "DC") : invalid("V", "V", "DC"));
  const bool vOk = voltage != 0x7FFF && voltageComplete, iOk = current != 0x7FFF && currentComplete;
  v << (iOk ? value("I", current / 10.0, 1, "A", "DC") : invalid("I", "A", "DC"));
  // what goes into the battery: its voltage times the charging current
  v << (vOk && iOk ? value("PCH", voltage / 100.0 * current / 10.0, 0, "W", "DC") : invalid("PCH", "W", "DC"));
  v << (yield != 0xFFFF ? value("YIELD", yield * 10.0, 0, "Wh", "DC") : invalid("YIELD", "Wh", "DC"));
  v << (load != 0x1FF ? value("LOAD", load / 10.0, 1, "A", "DC") : invalid("LOAD", "A", "DC"));
  return v;
}

// Device state u8 | alarm u16 | battery voltage s16 /100 V | AC apparent
// power u16 VA | AC voltage u15 /100 V | AC current u11 /10 A
QList<Value> DecoderVictronBLE::inverter(const QByteArray &plain)
{
  VictronBle::BitReader r(plain);
  r.unsignedBits(8);                             // device state
  r.unsignedBits(16);                            // alarm reason
  const qint32 battery = r.signedBits(16);
  const bool batteryComplete = r.ok();
  const quint32 apparent = r.unsignedBits(16);
  const quint32 acVoltage = r.unsignedBits(15);
  const quint32 acCurrent = r.unsignedBits(11);

  QList<Value> v;
  v << (apparent != 0xFFFF ? value("VA", apparent, 0, "VA", "AC") : invalid("VA", "VA", "AC"));
  v << (battery != 0x7FFF && batteryComplete ? value("V", battery / 100.0, 2, "V", "DC") : invalid("V", "V", "DC"));
  v << (acVoltage != 0x7FFF ? value("VAC", acVoltage / 100.0, 2, "V", "AC") : invalid("VAC", "V", "AC"));
  v << (acCurrent != 0x7FF ? value("IAC", acCurrent / 10.0, 1, "A", "AC") : invalid("IAC", "A", "AC"));
  return v;
}
