// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scriptargs.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

ScriptArgs ScriptArgs::fromOutput(const QByteArray &output)
{
  static const QByteArray marker = "QTDMM-ARGS:";
  ScriptArgs out;
  for (const QByteArray &line : output.split('\n'))
  {
    const QByteArray l = line.trimmed();
    if (!l.startsWith(marker))
      continue;
    const QJsonObject o = QJsonDocument::fromJson(l.mid(marker.size())).object();
    out.description = o.value("description").toString();
    for (const QJsonValue &v : o.value("arguments").toArray())
    {
      const QJsonObject a = v.toObject();
      Param p;
      p.dest = a.value("dest").toString();
      p.flag = a.value("flag").toString();
      const QString kind = a.value("kind").toString();
      p.kind = kind == "int" ? Int : kind == "float" ? Float : kind == "choice" ? Choice
             : kind == "switch" ? Switch : kind == "device" ? Device : Text;
      p.defaultValue = a.value("default").toString();
      if (p.kind == Switch)
        p.defaultValue = p.defaultValue == "True" ? "1" : "0";
      p.help = a.value("help").toString();
      for (const QJsonValue &c : a.value("choices").toArray())
        p.choices << c.toString();
      p.required = a.value("required").toBool();
      p.label = a.value("label").toString();
      p.deviceKind = a.value("device").toString();
      if (!p.dest.isEmpty())
        out.params << p;
    }
    break;
  }
  return out;
}

QStringList ScriptArgs::arguments(const QMap<QString, QString> &values) const
{
  QStringList positional, options;
  for (const Param &p : params)
  {
    const QString v = values.value(p.dest, p.defaultValue).trimmed();
    if (p.kind == Switch)
    {
      if (v == "1" && !p.flag.isEmpty())
        options << p.flag;
      continue;
    }
    if (v.isEmpty())
      continue;
    // a number as Python reads it: a decimal comma is a point
    const QString value = (p.kind == Float) ? QString(v).replace(',', '.') : v;
    if (p.flag.isEmpty())
      positional << value;
    else
      options << p.flag << value;
  }
  return options + positional;
}

QStringList ScriptArgs::missing(const QMap<QString, QString> &values) const
{
  QStringList out;
  for (const Param &p : params)
    if (p.required && p.kind != Switch && values.value(p.dest, p.defaultValue).trimmed().isEmpty())
      out << p.dest;
  return out;
}

QString ScriptArgs::Param::shownLabel() const
{
  if (!label.isEmpty())
    return shown(label);
  static const QStringList upper = { "psu", "dmm", "ac", "dc", "led", "csv", "id" };
  QStringList words = QString(dest).split('_', Qt::SkipEmptyParts);
  for (QString &w : words)
    if (upper.contains(w.toLower()))
      w = w.toUpper();
  QString s = words.join(' ');
  if (!s.isEmpty())
    s[0] = s[0].toUpper();
  return shown(s);
}

QString ScriptArgs::shownDescription() const
{
  return shown(description.section("\n\n", 0, 0));
}

namespace
{
// clang-format off
const char *const kExampleTexts[] = {
  QT_TRANSLATE_NOOP("ScriptExamples", "AC bandwidth of a multimeter"),
  QT_TRANSLATE_NOOP("ScriptExamples", "AC bandwidth of a multimeter: the generator gives a sine of fixed amplitude at rising frequencies, the meter's AC reading is compared with the one at the first frequency. Where it drops by more than --drop percent is the meter's usable range."),
  QT_TRANSLATE_NOOP("ScriptExamples", "Generator"),
  QT_TRANSLATE_NOOP("ScriptExamples", "the generator"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Generator channel"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Meter"),
  QT_TRANSLATE_NOOP("ScriptExamples", "the meter, set to AC volts"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Meter channel"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Start"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Stop"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Points"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Amplitude"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Vpp"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Settle"),
  QT_TRANSLATE_NOOP("ScriptExamples", "seconds after each step (a DMM is slow)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Drop"),
  QT_TRANSLATE_NOOP("ScriptExamples", "percent"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Name"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Battery discharge"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Battery discharge: a load is switched on through a device's output (an electronic load, or a relay on a supply channel), a meter watches the battery voltage, QtDMM records. Below --cutoff the load goes off, a mark says when, and the recording is saved."),
  QT_TRANSLATE_NOOP("ScriptExamples", "Load switch"),
  QT_TRANSLATE_NOOP("ScriptExamples", "the device whose output switches the load"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Load channel"),
  QT_TRANSLATE_NOOP("ScriptExamples", "the meter on the battery"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Cutoff"),
  QT_TRANSLATE_NOOP("ScriptExamples", "V"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Interval"),
  QT_TRANSLATE_NOOP("ScriptExamples", "seconds between rows of the table"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Max hours"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Save"),
  QT_TRANSLATE_NOOP("ScriptExamples", "file name for the recording (QtDMM's folder for recordings)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Bode plot (magnitude) of a filter"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Bode plot (magnitude) of a filter: the generator sweeps the frequency in decades, a scope or meter channel reads the output amplitude (RMS). QtDMM's window Results shows gain in dB over a log frequency axis."),
  QT_TRANSLATE_NOOP("ScriptExamples", "scope or meter reading the output (AC RMS)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "seconds after each step"),
  QT_TRANSLATE_NOOP("ScriptExamples", "U/I curve of a diode or LED"),
  QT_TRANSLATE_NOOP("ScriptExamples", "U/I curve of a diode or LED: the supply steps the voltage (through a series resistor, current limit set) and the current is read - from the supply's own current reading, or from a meter in series. With a voltmeter across the diode (--vmeter) the curve is over the diode's voltage, else over the supply's. It grows in QtDMM's window Results; use its log Y axis for the exponential part."),
  QT_TRANSLATE_NOOP("ScriptExamples", "Power supply"),
  QT_TRANSLATE_NOOP("ScriptExamples", "the supply"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Supply channel"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Ammeter"),
  QT_TRANSLATE_NOOP("ScriptExamples", "a meter in series reading the current (default: the supply's own current)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Ammeter channel"),
  QT_TRANSLATE_NOOP("ScriptExamples", "its channel (default: the first in A)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Voltmeter"),
  QT_TRANSLATE_NOOP("ScriptExamples", "a meter across the diode: the curve over its voltage (default: the supply's)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Voltmeter channel"),
  QT_TRANSLATE_NOOP("ScriptExamples", "its channel (default: the first in V)"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Series resistor"),
  QT_TRANSLATE_NOOP("ScriptExamples", "the series resistor in ohm: with --vmeter the current is (U supply - U diode) / R, finer than a supply's own current reading; 0: read the current"),
  QT_TRANSLATE_NOOP("ScriptExamples", "last supply voltage in V"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Current limit"),
  QT_TRANSLATE_NOOP("ScriptExamples", "current limit in A"),
  QT_TRANSLATE_NOOP("ScriptExamples", "Tolerance"),
  QT_TRANSLATE_NOOP("ScriptExamples", "wait until the current is stable within this (A); 0: no wait"),
  QT_TRANSLATE_NOOP("ScriptExamples", "seconds after each step before reading (a meter or supply updates about once a second)"),
};
// clang-format on
}   // namespace

QString ScriptArgs::shown(const QString &text)
{
  const QString key = text.simplified();
  return key.isEmpty() ? key : QCoreApplication::translate("ScriptExamples", key.toUtf8().constData());
}

QStringList ScriptArgs::exampleTexts()
{
  QStringList out;
  for (const char *t : kExampleTexts)
    out << QString::fromUtf8(t);
  return out;
}
