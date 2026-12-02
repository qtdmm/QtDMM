// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/decimalpoint.h"

#include <QAbstractSpinBox>
#include <QApplication>
#include <QDoubleSpinBox>
#include <QKeyEvent>

namespace
{
/// a typed comma becomes a point
class CommaToPoint : public QObject
{
public:
  using QObject::QObject;

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)
    {
      auto *key = static_cast<QKeyEvent *>(event);
      if (key->text() == QLatin1String(","))
      {
        QKeyEvent point(key->type(), Qt::Key_Period, key->modifiers(), QStringLiteral("."), key->isAutoRepeat(), key->count());
        QCoreApplication::sendEvent(watched, &point);
        return true;
      }
    }
    return QObject::eventFilter(watched, event);
  }
};

/// on the application: every double spin box gets the point when it is polished
class SpinBoxes : public QObject
{
public:
  explicit SpinBoxes(QObject *parent) : QObject(parent), m_comma(new CommaToPoint(this)) {}

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    if (event->type() == QEvent::Polish)
      if (auto *box = qobject_cast<QDoubleSpinBox *>(watched); box && box->property("qtdmmPoint").isNull())
      {
        box->setProperty("qtdmmPoint", true);
        box->setLocale(DecimalPoint::locale());
        box->installEventFilter(m_comma);
      }
    return QObject::eventFilter(watched, event);
  }

private:
  CommaToPoint *m_comma;
};
}

QLocale DecimalPoint::locale()
{
  QLocale c = QLocale::c();
  c.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
  return c;
}

double DecimalPoint::toDouble(QString text, bool *ok)
{
  return text.trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(ok);
}

void DecimalPoint::install(QApplication *app)
{
  app->installEventFilter(new SpinBoxes(app));
}

void DecimalPoint::acceptComma(QWidget *widget)
{
  widget->installEventFilter(new CommaToPoint(widget));
}

DecimalValidator::DecimalValidator(QObject *parent) : QDoubleValidator(parent)
{
  setNotation(QDoubleValidator::StandardNotation);
  setLocale(DecimalPoint::locale());
}

QValidator::State DecimalValidator::validate(QString &input, int &pos) const
{
  input.replace(QLatin1Char(','), QLatin1Char('.'));
  return QDoubleValidator::validate(input, pos);
}
