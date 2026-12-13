// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>

#include <QObject>
#include <QString>
#include <QStringList>

class QLocalServer;

/// The line between two starts of QtDMM with the same settings file: the
/// running one listens on a local socket named after that file, a second
/// start asks it to come to the front (main.cpp) instead of failing.
/// No other coordination between instances: one process, many meters.
class InstanceChannel : public QObject
{
  Q_OBJECT
public:
  /// What the running instance does when asked: @p token is the xdg-activation
  /// token of the asking process (Wayland), empty elsewhere; @p files are the
  /// files it was started with (absolute paths), for this one to open.
  using RaiseHandler = std::function<void(const QString &token, const QStringList &files)>;

  explicit InstanceChannel(QObject *parent = nullptr);

  /// The socket name for @p settingsFile: one per settings file, user and config folder.
  static QString serverName(const QString &settingsFile);

  /// Listens for the settings file @p settingsFile; false when the name could not be taken.
  bool listen(const QString &settingsFile, RaiseHandler onRaise);

  /// Asks the instance running with @p settingsFile to come to the front and
  /// to open @p files; false when none answers within @p timeoutMs.
  /// @p delivered: the request reached a listening instance (its answer may
  /// still be late); one not delivered may be sent again.
  static bool requestRaise(const QString &settingsFile, const QString &token = {}, int timeoutMs = 1000,
                           const QStringList &files = {},
                           bool *delivered = nullptr);

private:
  QLocalServer *m_server = nullptr;
  RaiseHandler m_onRaise;
};
