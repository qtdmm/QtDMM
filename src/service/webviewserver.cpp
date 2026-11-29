// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/webviewserver.h"

#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>

namespace
{
// a JPEG of a screen: small, the scales still readable
constexpr int kQuality = 80;

// the page loads nothing from elsewhere and gives the token to no one
const QList<QByteArray> kHeaders{
  "X-Content-Type-Options: nosniff",
  "Referrer-Policy: no-referrer",
  "Content-Security-Policy: default-src 'none'; img-src 'self' blob:; connect-src 'self'; "
  "style-src 'unsafe-inline'; script-src 'unsafe-inline'",
};
}   // namespace

WebViewServer::WebViewServer(QObject *parent) : HttpServer(kMaxClients, parent), m_prune(new QTimer(this))
{
  // a browser that stopped asking no longer counts
  m_prune->setInterval(1000);
  connect(m_prune, &QTimer::timeout, this, &WebViewServer::prune);
  m_prune->start();
}

void WebViewServer::setInterval(int ms)
{
  m_interval = std::clamp(ms, kMinInterval, kMaxInterval);
}

// @p file from the resources with the words in double braces replaced,
// HTML-escaped
QByteArray WebViewServer::fill(const QString &file, const QList<std::pair<const char *, QString>> &words)
{
  QFile f(file);
  if (!f.open(QIODevice::ReadOnly))
    return {};
  QByteArray html = f.readAll();
  const QList<std::pair<const char *, QString>> common = {
    { "{{LANG}}", tr("en", "the language code (BCP 47) of this translation, for the web view's page") },
    { "{{TITLE}}", tr("QtDMM web view") },
  };
  for (const auto &[key, text] : common + words)
    html.replace(key, text.toHtmlEscaped().toUtf8());
  return html;
}

QByteArray WebViewServer::page()
{
  return fill(":/webview/index.html", {
    { "{{FULLSCREEN}}", tr("Full screen") },
    { "{{STALE}}", tr("No new picture") },
    { "{{GONE}}", tr("This link no longer works: ask for the new one.") },
  });
}

QByteArray WebViewServer::hintPage()
{
  return fill(":/webview/hint.html", {
    { "{{NOLINK}}", tr("This address needs the whole link, with its secret part.") },
    { "{{WHERE}}", tr("QtDMM gives the link: in the sidebar under Services, the entry \"Web view\" "
                      "(Copy link or Show QR code). Without a screen: QTDMM:WEB:URL? over SCPI.") },
    { "{{OLD}}", tr("A link that worked before was replaced by a new one.") },
  });
}

void WebViewServer::refuse(QTcpSocket *socket)
{
  answer(socket, 403, "text/html; charset=utf-8", hintPage(), kHeaders);
}

QByteArray WebViewServer::frame()
{
  // one picture for all browsers per interval (a little early is fine:
  // their requests do not come at the same moment)
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  if (m_frame.isEmpty() || now - m_frameTime >= m_interval * 8 / 10)
  {
    const QImage image = m_frameSource ? m_frameSource() : QImage();
    if (image.isNull())
      return {};
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPG", kQuality))
      return {};
    m_frame = jpeg;
    m_frameTime = now;
  }
  return m_frame;
}

void WebViewServer::seen(const QHostAddress &peer)
{
  const int before = viewers();
  m_viewers.insert(peer.toString(), QDateTime::currentMSecsSinceEpoch());
  if (viewers() != before)
    Q_EMIT viewersChanged(viewers());
}

void WebViewServer::prune()
{
  // gone after three missed pictures, at least 5 s
  const qint64 oldest = QDateTime::currentMSecsSinceEpoch() - std::max(3 * m_interval, 5000);
  const int before = viewers();
  m_viewers.removeIf([oldest](const QHash<QString, qint64>::iterator it) { return it.value() < oldest; });
  if (!isRunning())
    m_viewers.clear();
  if (viewers() != before)
    Q_EMIT viewersChanged(viewers());
}

void WebViewServer::handle(QTcpSocket *socket, const Request &request)
{
  // GET only: answer() always sends the body, which after a HEAD would
  // stand before the next answer on the connection (R21-05)
  if (request.method != "GET")
  {
    answer(socket, 405, "text/plain", "Only to look at");
    return;
  }
  if (request.path.isEmpty())
    answer(socket, 200, "text/html; charset=utf-8", page(), kHeaders);
  else if (request.path == "frame.jpg")
  {
    const QByteArray jpeg = frame();
    if (jpeg.isEmpty())
    {
      answer(socket, 503, "text/plain", "No picture");
      return;
    }
    seen(request.peer);
    answer(socket, 200, "image/jpeg", jpeg, kHeaders + QList<QByteArray>{ "X-Frame-Time: " + QByteArray::number(m_frameTime) });
  }
  else if (request.path == "status.json")
  {
    QJsonObject status = m_statusSource ? m_statusSource() : QJsonObject();
    status.insert("interval", m_interval);
    answer(socket, 200, "application/json", QJsonDocument(status).toJson(QJsonDocument::Compact), kHeaders);
  }
  else
    answer(socket, 404, "text/plain", "Not found");
}
