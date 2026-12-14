// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/hislipmessage.h"

#include <QtEndian>

QByteArray Hislip::size(quint64 bytes)
{
  char b[8];
  qToBigEndian(bytes, b);
  return QByteArray(b, 8);
}

QByteArray Hislip::message(quint8 type, quint8 control, quint32 parameter, const QByteArray &payload)
{
  QByteArray out;
  out.reserve(kHeaderSize + payload.size());
  out.append("HS", 2);
  out.append(char(type));
  out.append(char(control));
  char b[4];
  qToBigEndian(parameter, b);
  out.append(b, 4);
  out.append(size(quint64(payload.size())));
  out.append(payload);
  return out;
}

std::optional<Hislip::Header> Hislip::header(const QByteArray &bytes)
{
  if (bytes.size() < kHeaderSize || !bytes.startsWith("HS"))
    return std::nullopt;
  const char *d = bytes.constData();
  return Header { quint8(d[2]), quint8(d[3]), qFromBigEndian<quint32>(d + 4), qFromBigEndian<quint64>(d + 8) };
}
