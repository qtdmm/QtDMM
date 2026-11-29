// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// WebViewServer: the token (403 and the hint page without it, a new one
// ends the old link),
// the page, the picture made once per interval for all browsers, its time,
// the status, what is refused, the viewers. ServiceHost: started, kept
// when only the token changes, the link, QTDMM:WEB:URL?, stopped; the TXT
// records of the mDNS announcement without the token.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>

#include "service/scpiserver.h"
#include "service/servicehost.h"
#include "service/webviewserver.h"
#include "httprequest.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QGuiApplication app(argc, argv);

  WebViewServer server;
  check(!server.isRunning() && server.url().isEmpty() && server.port() == 0, "not running: no link");
  const QString token = HttpServer::newToken();
  check(token.size() == 32 && token != HttpServer::newToken(), "a token: 32 hex digits, new each time");
  check(server.start(QHostAddress::LocalHost, 0, token), "listens: " + server.error());
  const quint16 port = server.port();
  check(server.url().toString() == QString("http://127.0.0.1:%1/%2/").arg(port).arg(token)
          && server.url("raspi").host() == "raspi",
        "the link: " + server.url().toString());
  const QByteArray base = "/" + token.toLatin1() + "/";
  auto get = [&](const QByteArray &path) { return request(port, "GET " + path + " HTTP/1.1\r\nHost: x\r\n"); };

  // the token
  Reply r = get("/");
  check(r.status == 403 && r.header("content-type").startsWith("text/html")
          && r.body.contains("<title>QtDMM web view</title>") && r.body.contains("Services")
          && r.body.contains("QTDMM:WEB:URL?") && !r.body.contains("{{")
          && r.header("content-security-policy").contains("default-src 'none'"),
        "no token (a bare address, as mDNS gives it): 403 with the page that says where the link is");
  r = get("/" + HttpServer::newToken().toLatin1() + "/frame.jpg");
  check(r.status == 403 && r.body == WebViewServer::hintPage(), "a wrong token: 403, the same page");

  // the page
  r = get(base);
  check(r.status == 200 && r.body.contains("<title>QtDMM web view</title>") && !r.body.contains("{{")
          && r.header("content-security-policy").contains("default-src 'none'")
          && r.header("referrer-policy") == "no-referrer",
        "the page, its words filled in, nothing from elsewhere");
  check(get(base + "?kiosk").status == 200, "the page with a query");

  // no picture yet
  check(get(base + "frame.jpg").status == 503 && server.viewers() == 0, "no source: 503, no viewer");

  // the picture: once per interval, whoever asks
  int grabs = 0;
  server.setFrameSource([&grabs] {
    ++grabs;
    QImage image(320, 200, QImage::Format_RGB32);
    image.fill(grabs % 2 ? Qt::red : Qt::blue);
    return image;
  });
  server.setInterval(50);
  check(server.interval() == WebViewServer::kMinInterval, "the interval: at least kMinInterval");
  server.setInterval(60000);
  check(server.interval() == WebViewServer::kMaxInterval, "the interval: at most kMaxInterval");
  server.setInterval(WebViewServer::kMinInterval);
  QSignalSpy viewers(&server, &WebViewServer::viewersChanged);
  const qint64 before = QDateTime::currentMSecsSinceEpoch();
  r = get(base + "frame.jpg");
  const Reply again = get(base + "frame.jpg");
  const QImage picture = QImage::fromData(r.body, "JPG");
  check(r.status == 200 && r.header("content-type") == "image/jpeg" && picture.size() == QSize(320, 200),
        "a JPEG of the source's size");
  check(grabs == 1 && again.body == r.body && again.header("x-frame-time") == r.header("x-frame-time")
          && r.header("x-frame-time").toLongLong() >= before,
        "two browsers at once: one picture, its time");
  check(server.viewers() == 1 && viewers.size() == 1 && viewers.last().at(0).toInt() == 1, "one viewer (by address)");
  waitFor([] { return false; }, WebViewServer::kMinInterval + 50);
  r = get(base + "frame.jpg");
  check(grabs == 2 && r.header("x-frame-time") != again.header("x-frame-time"), "after the interval: a new picture");

  // the status
  server.setStatusSource([] { return QJsonObject{ { "host", "raspi" }, { "project", "Bench" }, { "alarm", "" } }; });
  r = get(base + "status.json");
  const QJsonObject status = QJsonDocument::fromJson(r.body).object();
  check(r.status == 200 && status.value("host").toString() == "raspi" && status.value("project").toString() == "Bench"
          && status.value("interval").toInt() == WebViewServer::kMinInterval,
        "the status: " + r.body);

  // refused: operating, a body, other paths
  check(request(port, "POST " + base + "frame.jpg HTTP/1.1\r\nContent-Length: 0\r\n").status == 405, "POST: 405");
  check(request(port, "GET " + base + " HTTP/1.1\r\nContent-Length: 3\r\n", "abc").status == 413, "a body: 413");
  check(get(base + "../etc/passwd").status == 404 && get(base + "frame.png").status == 404, "other paths: 404");

  // R21-05: HEAD would get a body that stands before the next answer
  check(request(port, "HEAD " + base + "status.json HTTP/1.1\r\nHost: x\r\n").status == 405, "HEAD: 405");
  // R21-04: the head limit also when the whole head comes in one piece
  const QByteArray pad = "X-Pad: " + QByteArray(20000, 'a') + "\r\n";
  check(request(port, "GET " + base + "status.json HTTP/1.1\r\nHost: x\r\n" + pad).status == 400,
        "a head of 20 KB in one piece: 400");
  // R21-08: two requests in one write (pipelining), both answered
  {
    QTcpSocket s;
    s.connectToHost(QHostAddress::LocalHost, port);
    const QByteArray one = "GET " + base + "status.json HTTP/1.1\r\nHost: x\r\n\r\n";
    QByteArray all;
    if (s.waitForConnected(2000))
    {
      s.write(one + one);
      waitFor([&] { all += s.readAll(); return all.count("HTTP/1.1 200") >= 2; }, 3000);
    }
    check(all.count("HTTP/1.1 200") == 2, "two pipelined requests: two answers");
  }

  // a new link: the old one ends at once
  const QString newer = HttpServer::newToken();
  server.setToken(newer);
  check(get(base + "frame.jpg").status == 403 && get("/" + newer.toLatin1() + "/frame.jpg").status == 200,
        "a new token: the old link 403, the new one works");

  // a browser that stopped asking no longer counts (after at least 5 s)
  check(waitFor([&] { return server.viewers() == 0; }, 8000) && viewers.last().at(0).toInt() == 0,
        "the viewer gone after it stopped asking");

  server.stop();
  check(!server.isRunning() && server.url().isEmpty() && server.token().isEmpty(), "stopped");

  // ServiceHost: the web view as one of the session's services
  {
    ServiceHost host;
    QTcpServer probe;   // a port free now
    probe.listen(QHostAddress::LocalHost, 0);
    const quint16 free = probe.serverPort();
    probe.close();
    auto webState = [&host] {
      for (const ServiceState &s : host.services())
        if (s.id == QLatin1String("webview"))
          return s;
      return ServiceState();
    };
    auto ask = [&host](const char *msg) { return QString::fromUtf8(host.scpi()->process(msg)).trimmed(); };
    check(!webState().running && host.webViewUrl().isEmpty() && ask("QTDMM:WEB:URL?") == "\"\"",
          "off: no link, URL? \"\": " + ask("QTDMM:WEB:URL?"));
    WebViewConfig config;
    config.enabled = true;
    config.port = free;
    config.token = HttpServer::newToken();
    host.applyWebView(config);
    const QString link = QString("http://localhost:%1/%2/").arg(free).arg(config.token);
    check(webState().running && webState().port == free && host.webViewUrl() == link && webState().address == link,
          "on, localhost: " + host.webViewUrl() + " " + webState().error);
    check(ask("QTDMM:WEB:URL?") == '"' + link + '"', "QTDMM:WEB:URL?: " + ask("QTDMM:WEB:URL?"));
    check(webState().announced.isEmpty(), "localhost only: not announced over mDNS");
    check(ask("QTDMM:WEB:URL") .isEmpty() && ask("SYST:ERR?").startsWith("-"), "QTDMM:WEB:URL without ?: an error");
    // a new token, the same server
    config.token = HttpServer::newToken();
    config.interval = 2000;
    host.applyWebView(config);
    check(host.webView()->port() == free && host.webView()->token() == config.token
          && host.webView()->interval() == 2000,
          "a new token: the same server and port, the new token");
    // the port taken: the next one
    ServiceHost other;
    other.applyWebView(config);
    check(other.webView()->isRunning() && other.webView()->port() > free && other.webView()->port() < free + 10,
          "port taken: the next free one, " + QString::number(other.webView()->port()));
    config.enabled = false;
    host.applyWebView(config);
    check(!webState().running && host.webViewUrl().isEmpty(), "switched off");
  }

  // the mDNS records: found by DNS-SD browsers, but without the link's secret
  {
    const QMap<QString, QString> txt = ServiceHost::webViewTxt("bench");
    check(txt.value("path") == "/" && txt.value("instance") == "bench" && txt.value("txtvers") == "1"
            && !txt.contains("token") && txt.keys() == QStringList({ "instance", "path", "txtvers", "version" }),
          "TXT: path /, no token: " + QStringList(txt.keys()).join(','));
  }

  if (failed == 0)
    qInfo() << "All web view tests passed.";
  return failed == 0 ? 0 : 1;
}
