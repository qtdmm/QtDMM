// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDoubleValidator>
#include <QLocale>
#include <QObject>

class QApplication;
class QWidget;

/// Numbers in QtDMM use the decimal point everywhere, whatever the locale
/// (the locale is for dates, times and text only). Typing takes a comma too
/// (the keypad's): it becomes a point.
namespace DecimalPoint
{
/// the locale for numbers: C, without group separators
QLocale locale();
/// "1.5" or "1,5" -> 1.5
double toDouble(QString text, bool *ok = nullptr);
/// every QDoubleSpinBox of the application: shows a point, takes a comma as one
void install(QApplication *app);
/// a field of its own: a typed comma becomes a point
void acceptComma(QWidget *widget);
}

/// QDoubleValidator with the point, a comma is turned into one
class DecimalValidator : public QDoubleValidator
{
public:
  explicit DecimalValidator(QObject *parent = nullptr);
  State validate(QString &input, int &pos) const override;
};
