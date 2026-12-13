// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/limittest.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <cmath>

#include "core/alarm.h"
#include "core/sampletypes.h"
#include "ui/engnumbervalidator.h"

namespace
{
QString eng(double v, const QString &unit)
{
  return unit.isEmpty() ? EngNumberValidator::engText(v) : EngNumberValidator::engText(v) + " " + unit;
}
}

double LimitTest::low() const
{
  switch (form)
  {
    case Percent: return qMin(nominal * (1 - tolerance / 100), nominal * (1 + tolerance / 100));
    case Amount:  return nominal - qAbs(tolerance);
    case Range:   return qMin(lower, upper);
  }
  return lower;
}

double LimitTest::high() const
{
  switch (form)
  {
    case Percent: return qMax(nominal * (1 - tolerance / 100), nominal * (1 + tolerance / 100));
    case Amount:  return nominal + qAbs(tolerance);
    case Range:   return qMax(lower, upper);
  }
  return upper;
}

double LimitTest::centre() const
{
  return form == Range ? (lower + upper) / 2 : nominal;
}

LimitTest::Verdict LimitTest::judge(double value, bool overload, bool negative) const
{
  if (overload)
    return negative ? Low : High;
  if (std::isnan(value))
    return NoVerdict;
  if (value > high())
    return High;
  if (value < low())
    return Low;
  return Pass;
}

double LimitTest::deviation(double value) const
{
  const double c = centre();
  return c == 0 ? std::nan("") : (value - c) / qAbs(c) * 100;
}

QString LimitTest::describe(const QString &unit) const
{
  const QString range = QCoreApplication::translate("LimitTest", "%1 to %2").arg(eng(low(), unit), eng(high(), unit));
  switch (form)
  {
    case Percent: return QString("%1 (%2 ± %3 %)").arg(range, eng(nominal, unit), EngNumberValidator::engText(tolerance));
    case Amount:  return QString("%1 (%2 ± %3)").arg(range, eng(nominal, unit), eng(qAbs(tolerance), unit));
    case Range:   break;
  }
  return range;
}

QString LimitTest::verdictText(Verdict v)
{
  switch (v)
  {
    case Pass: return QStringLiteral("PASS");
    case High: return QStringLiteral("FAIL HI");
    case Low:  return QStringLiteral("FAIL LO");
    case NoVerdict: break;
  }
  return QString();
}

quint32 LimitTest::flags(Verdict v)
{
  switch (v)
  {
    case Pass: return SampleFlag::LimitPass;
    case High: return SampleFlag::LimitHigh;
    case Low:  return SampleFlag::LimitLow;
    case NoVerdict: break;
  }
  return 0;
}

LimitTest::Verdict LimitTest::fromFlags(quint32 flags)
{
  if (flags & SampleFlag::LimitHigh)
    return High;
  if (flags & SampleFlag::LimitLow)
    return Low;
  return flags & SampleFlag::LimitPass ? Pass : NoVerdict;
}

LimitTest::Verdict LimitTest::fromText(const QString &text)
{
  const QString t = text.trimmed();
  for (Verdict v : { Pass, High, Low })
    if (t == verdictText(v))
      return v;
  return NoVerdict;
}

QJsonObject LimitTest::toJson() const
{
  QJsonObject o;
  o["enabled"] = enabled;
  if (value != ValueRef())
    o["value"] = value.toJson();
  o["form"] = form == Amount ? "amount" : form == Range ? "range" : "percent";
  o["nominal"] = nominal;
  o["tolerance"] = tolerance;
  o["lower"] = lower;
  o["upper"] = upper;
  o["tint"] = tint;
  o["high-sound"] = highSound;
  o["low-sound"] = lowSound;
  o["high-repeat"] = highRepeat;
  o["low-repeat"] = lowRepeat;
  o["pass-sound"] = passSound;
  o["pass-repeat"] = passRepeat;
  return o;
}

LimitTest LimitTest::fromJson(const QJsonObject &o)
{
  LimitTest t;
  t.enabled = o["enabled"].toBool(false);
  t.value = ValueRef::fromJson(o["value"]);
  const QString form = o["form"].toString();
  t.form = form == "amount" ? Amount : form == "range" ? Range : Percent;
  t.nominal = o["nominal"].toDouble();
  t.tolerance = o["tolerance"].toDouble(1);
  t.lower = o["lower"].toDouble();
  t.upper = o["upper"].toDouble();
  t.tint = o["tint"].toBool(true);
  t.highSound = o["high-sound"].toString();
  t.lowSound = o["low-sound"].toString();
  t.highRepeat = o["high-repeat"].toBool(false);
  t.lowRepeat = o["low-repeat"].toBool(false);
  t.passSound = o["pass-sound"].toString();
  t.passRepeat = o["pass-repeat"].toBool(false);
  return t;
}

LimitTest LimitTest::fromJsonText(const QString &json)
{
  return fromJson(QJsonDocument::fromJson(json.toUtf8()).object());
}

QString LimitTest::textWithoutFiles(const QString &json)
{
  if (json.isEmpty())
    return json;
  LimitTest t = fromJsonText(json);
  for (QString *sound : { &t.highSound, &t.lowSound, &t.passSound })
    *sound = Alarm::soundWithoutFile(*sound);
  return t.toJsonText();
}

QString LimitTest::toJsonText() const
{
  return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
}
