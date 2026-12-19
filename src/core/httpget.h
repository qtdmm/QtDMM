// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

class QNetworkAccessManager;
class QNetworkRequest;
class QObject;
class QUrl;

/// The HTTP requests QtDMM itself makes (news, update check, download).
namespace HttpGet
{
/// A request with QtDMM's user agent and a transfer timeout.
QNetworkRequest request(const QUrl &url, int timeoutMs);

/// Fetch \a url whole; \a done gets the body, \a failed the error text.
/// The callbacks run in \a context and are dropped with it.
void fetch(QNetworkAccessManager *net, const QUrl &url, int timeoutMs, QObject *context,
           const std::function<void(const QByteArray &)> &done, const std::function<void(const QString &)> &failed);
}
