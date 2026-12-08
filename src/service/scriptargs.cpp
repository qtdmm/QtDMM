// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/scriptargs.h"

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
