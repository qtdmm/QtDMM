// Copyright (c) 2001 Matthias Toussaint
// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// What several parts of MainWindow (mainwindow.cpp, mainwindow_<part>.cpp)
// need; not part of its interface.

#include <QDateTime>
#include <QIconEngine>
#include <QPainter>
#include <QString>

inline constexpr const char *kWorkspaceSuffix = "qtdmm-workspace";

/// "histogram_2026-12-10_143205": a name for a file written without asking
inline QString stampedName(const QString &name)
{
  return name + QDateTime::currentDateTime().toString("_yyyy-MM-dd_HHmmss");
}

// An icon drawn by its paint(): the pixmap is the same drawing.
class PaintedIconEngine : public QIconEngine
{
public:
  QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
  {
    QPixmap pm(size);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    paint(&painter, QRect(QPoint(0, 0), size), mode, state);
    return pm;
  }
};
