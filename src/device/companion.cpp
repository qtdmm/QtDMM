// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/companion.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QHostInfo>
#include <QNetworkInterface>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTextStream>

namespace
{
/// The value of @p key in the [Desktop Entry] group of @p path.
QString desktopValue(const QString &path, const QString &key)
{
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return {};
  QTextStream in(&file);
  bool inEntry = false;
  const QString prefix = key + '=';
  while (!in.atEnd())
  {
    const QString line = in.readLine().trimmed();
    if (line.startsWith('['))
      inEntry = line == QLatin1String("[Desktop Entry]");
    else if (inEntry && line.startsWith(prefix))
      return line.mid(prefix.size()).trimmed();
  }
  return {};
}
}   // namespace

namespace Companion
{
QString desktopFile(const QString &desktopId)
{
  if (desktopId.isEmpty())
    return {};
  return QStandardPaths::locate(QStandardPaths::ApplicationsLocation, desktopId + ".desktop");
}

QStringList splitExec(const QString &exec)
{
  // Desktop Entry Specification, "The Exec key": arguments split at spaces,
  // a quoted one between double quotes with \" \` \$ \\ escaped in it; a
  // field code is an argument of its own and goes, %% is a percent sign
  QStringList args;
  QString arg;
  bool quoted = false;
  bool started = false;
  for (qsizetype i = 0; i < exec.size(); ++i)
  {
    const QChar c = exec.at(i);
    if (quoted)
    {
      if (c == '\\' && i + 1 < exec.size())
        arg += exec.at(++i);
      else if (c == '"')
        quoted = false;
      else
        arg += c;
    }
    else if (c == '"')
    {
      quoted = true;
      started = true;
    }
    else if (c == ' ' || c == '\t')
    {
      if (started)
        args << arg;
      arg.clear();
      started = false;
    }
    else
    {
      arg += c;
      started = true;
    }
  }
  if (started)
    args << arg;

  QStringList out;
  for (const QString &a : std::as_const(args))
  {
    if (a.size() == 2 && a.at(0) == '%' && a.at(1) != '%')
      continue;   // %f %F %u %U %i %c %k: QtDMM opens no file with it
    QString kept = a;
    out << kept.replace(QLatin1String("%%"), QLatin1String("%"));
  }
  return out;
}

QStringList splitCommand(const QString &command)
{
  return QProcess::splitCommand(command);
}

QStringList command(const CompanionInfo &info, const QString &typed)
{
  if (!typed.trimmed().isEmpty())
    return splitCommand(typed);
  const QString file = desktopFile(info.desktopId);
  return file.isEmpty() ? QStringList() : splitExec(desktopValue(file, QStringLiteral("Exec")));
}

QString displayName(const CompanionInfo &info)
{
  const QString file = desktopFile(info.desktopId);
  const QString name = file.isEmpty() ? QString() : desktopValue(file, QStringLiteral("Name"));
  return name.isEmpty() ? info.name : name;
}

bool isLocalHost(const QString &host)
{
  const QString h = host.trimmed();
  if (h.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0
      || h.compare(QHostInfo::localHostName(), Qt::CaseInsensitive) == 0)
    return true;
  const QHostAddress address(h);
  if (address.isNull())
    return false;
  if (address.isLoopback())
    return true;
  const QList<QHostAddress> own = QNetworkInterface::allAddresses();
  return std::any_of(own.begin(), own.end(), [&address](const QHostAddress &a) { return a.isEqual(address); });
}

bool listening(const QString &host, quint16 port, int timeoutMs)
{
  QTcpSocket socket;
  socket.connectToHost(host, port);
  const bool up = socket.waitForConnected(timeoutMs);
  socket.abort();
  return up;
}

bool start(const QStringList &command, QString *error)
{
  if (command.isEmpty())
  {
    if (error)
      *error = QCoreApplication::translate("Companion", "No command to start.");
    return false;
  }
  if (!QProcess::startDetached(command.first(), command.mid(1), QDir::homePath()))
  {
    if (error)
      *error = QCoreApplication::translate("Companion", "Could not start %1.").arg(command.first());
    return false;
  }
  return true;
}
}   // namespace Companion
