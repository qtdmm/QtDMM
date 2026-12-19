// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/httpget.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

QNetworkRequest HttpGet::request(const QUrl &url, int timeoutMs)
{
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader, QString("QtDMM/%1").arg(QCoreApplication::applicationVersion()));
  request.setTransferTimeout(timeoutMs);
  return request;
}

void HttpGet::fetch(QNetworkAccessManager *net, const QUrl &url, int timeoutMs, QObject *context,
                    const std::function<void(const QByteArray &)> &done, const std::function<void(const QString &)> &failed)
{
  QNetworkReply *reply = net->get(request(url, timeoutMs));
  QObject::connect(reply, &QNetworkReply::finished, context, [reply, done, failed] {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError)
      failed(reply->errorString());
    else
      done(reply->readAll());
  });
}
