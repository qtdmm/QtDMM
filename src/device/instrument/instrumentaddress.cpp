// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/instrumentaddress.h"

#include <QStringList>

namespace
{
/// "0x5345" or "21317" -> "5345"
QString usbId(const QString &text)
{
  bool ok = false;
  const uint id = text.trimmed().toUInt(&ok, 0);
  return ok && id <= 0xFFFF ? QString::number(id, 16).rightJustified(4, '0') : QString();
}

InstrumentAddress visa(const QString &entry)
{
  InstrumentAddress a;
  QStringList parts = entry.split(QStringLiteral("::"));
  for (QString &p : parts)
    p = p.trimmed();
  const QString first = parts.value(0).toUpper();
  const QString last = parts.value(parts.size() - 1).toUpper();
  if (first.startsWith(QLatin1String("USB")) && last == QLatin1String("INSTR") && parts.size() >= 4)
  {
    const QString vid = usbId(parts[1]), pid = usbId(parts[2]);
    if (vid.isEmpty() || pid.isEmpty())
      return a;
    a.kind = InstrumentAddress::Kind::UsbIds;
    a.path = QStringLiteral("usb:%1:%2").arg(vid, pid);
    if (parts.size() >= 5 && !parts[3].isEmpty())
      a.path += ':' + parts[3];
    return a;
  }
  if (!first.startsWith(QLatin1String("TCPIP")) || parts.size() < 3 || parts[1].isEmpty())
    return a;
  a.host = parts[1];
  if (last == QLatin1String("SOCKET") && parts.size() == 4)
  {
    bool ok = false;
    const uint port = parts[2].toUInt(&ok);
    if (!ok || port == 0 || port > 0xFFFF)
      return a;
    a.kind = InstrumentAddress::Kind::Socket;
    a.port = quint16(port);
    return a;
  }
  if (last != QLatin1String("INSTR"))
    return a;
  const QString device = parts.size() >= 4 ? parts[2] : QStringLiteral("inst0");
  if (device.startsWith(QLatin1String("hislip"), Qt::CaseInsensitive))
  {
    // "hislip0" or "hislip0,4880"
    a.kind = InstrumentAddress::Kind::Hislip;
    a.name = device.section(',', 0, 0);
    bool ok = false;
    const uint port = device.section(',', 1).toUInt(&ok);
    a.port = ok && port > 0 && port <= 0xFFFF ? quint16(port) : InstrumentAddress::kHislipPort;
    return a;
  }
  a.kind = InstrumentAddress::Kind::Vxi11;
  a.name = device;
  return a;
}
}   // namespace

InstrumentAddress InstrumentAddress::parse(const QString &entry)
{
  const QString e = entry.trimmed();
  const QString word = e.section(' ', 0, 0);
  const QString rest = e.section(' ', 1).trimmed();
  InstrumentAddress a;
  // a VISA name after the word; "::" alone is an IPv6 address
  auto isVisa = [](const QString &text)
  {
    return text.contains(QLatin1String("::"))
           && (text.startsWith(QLatin1String("TCPIP"), Qt::CaseInsensitive) || text.startsWith(QLatin1String("USB"), Qt::CaseInsensitive));
  };
  if (word.compare(QLatin1String("TCPIP"), Qt::CaseInsensitive) == 0 && !rest.isEmpty())
  {
    if (isVisa(rest))
      return visa(rest);
    a.kind = Kind::Socket;
    if (!splitHostPort(rest, &a.host, &a.port, kScpiPort))
      a.host.clear();   // "host:x": no address
    if (a.host.isEmpty())
      a.kind = Kind::None;
    return a;
  }
  // "USBTMC <path>" or the bare path of before (one word)
  const bool usbtmc = word.compare(QLatin1String("USBTMC"), Qt::CaseInsensitive) == 0;
  if (!usbtmc && e.contains(' '))
    return a;
  const QString path = usbtmc ? rest : e;
  if (isVisa(path))
    return visa(path);
  if (path.startsWith(QLatin1String("usb:"), Qt::CaseInsensitive))
    a.kind = Kind::UsbIds;
  else if (!path.isEmpty())
    a.kind = Kind::UsbPath;
  a.path = path;
  return a;
}

bool InstrumentAddress::isInstrument(const QString &entry)
{
  const QString e = entry.trimmed();
  const QString word = e.section(' ', 0, 0);
  return word.compare(QLatin1String("USBTMC"), Qt::CaseInsensitive) == 0
         || word.compare(QLatin1String("TCPIP"), Qt::CaseInsensitive) == 0 || (word.contains(QLatin1String("::")) && parse(e).kind != Kind::None);
}

QString InstrumentAddress::text() const
{
  switch (kind)
  {
    case Kind::UsbPath:
    case Kind::UsbIds: return path;
    case Kind::Socket: return hostPort(host, port);
    case Kind::Vxi11:  return host + ' ' + name;
    case Kind::Hislip: return QStringLiteral("%1 %2:%3").arg(host, name).arg(port);
    case Kind::None:   break;
  }
  return QString();
}

bool InstrumentAddress::splitHostPort(const QString &text, QString *host, quint16 *port, quint16 fallback)
{
  const QString t = text.trimmed();
  *port = fallback;
  QString h = t, p;
  if (t.startsWith('['))
  {
    const qsizetype close = t.indexOf(']');
    h = close > 0 ? t.mid(1, close - 1) : QString();
    if (close > 0 && t.mid(close + 1).startsWith(':'))
      p = t.mid(close + 2);
  }
  else if (t.count(':') == 1)
  {
    h = t.section(':', 0, 0);
    p = t.section(':', 1);
  }
  *host = h;
  if (p.isEmpty())
    return true;
  bool ok = false;
  const uint n = p.toUInt(&ok);
  if (!ok || n == 0 || n > 0xFFFF)
    return false;   // "host:x": no address
  *port = quint16(n);
  return true;
}

QString InstrumentAddress::hostPort(const QString &host, int port)
{
  return QStringLiteral("%1:%2").arg(host.contains(':') ? '[' + host + ']' : host).arg(port);
}
