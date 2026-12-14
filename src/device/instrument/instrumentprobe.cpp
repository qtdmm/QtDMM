// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/instrument/instrumentprobe.h"
#include "device/instrument/instrumentaddress.h"
#include "device/instrument/instrumentdevice.h"

#include <QTcpSocket>

InstrumentProbe::InstrumentProbe(QObject *parent) : QObject(parent)
{
  m_timer.setSingleShot(true);
  connect(&m_timer, &QTimer::timeout, this, [this] { finish({}, tr("No answer within %1 s.").arg(kTimeoutMs / 1000)); });
}

void InstrumentProbe::ask(const QString &entry)
{
  const InstrumentAddress a = InstrumentAddress::parse(entry);
  closeAll();
  if (a.kind == InstrumentAddress::Kind::Vxi11 || a.kind == InstrumentAddress::Kind::Hislip)
  {
    // its own thread waits; an attempt to connect takes the link's time
    m_device = new InstrumentDevice(entry, this);
    connect(m_device, &InstrumentDevice::readyRead, this, [this]
    { finish(QString::fromLatin1(m_device->readAll()).trimmed(), {}); });
    connect(m_device, &InstrumentDevice::finished, this, [this] { finish({}, m_device->errorString()); });
    m_timer.start(kTimeoutMs);
    if (m_device->open(QIODevice::ReadWrite))
      m_device->write("*IDN?\n");
    else
      finish({}, m_device->errorString());
    return;
  }
  if (a.kind != InstrumentAddress::Kind::Socket)
  {
    finish({}, tr("Not a network address: %1").arg(entry));
    return;
  }
  m_buffer.clear();
  m_socket = new QTcpSocket(this);
  connect(m_socket, &QTcpSocket::connected, this, [this] { m_socket->write("*IDN?\n"); });
  connect(m_socket, &QTcpSocket::readyRead, this, [this]
  {
    m_buffer += m_socket->readAll();
    if (const qsizetype end = m_buffer.indexOf('\n'); end >= 0)
      finish(QString::fromLatin1(m_buffer.left(end)).trimmed(), {});
  });
  connect(m_socket, &QTcpSocket::errorOccurred, this, [this] { finish({}, m_socket->errorString()); });
  m_timer.start(kTimeoutMs);
  m_socket->connectToHost(a.host, a.port);
}

void InstrumentProbe::closeAll()
{
  m_timer.stop();
  if (m_socket)
  {
    m_socket->disconnect(this);
    m_socket->abort();
    m_socket->deleteLater();
    m_socket = nullptr;
  }
  if (m_device)
  {
    m_device->disconnect(this);
    m_device->close();
    m_device->deleteLater();
    m_device = nullptr;
  }
}

void InstrumentProbe::finish(const QString &identity, const QString &why)
{
  closeAll();
  if (why.isEmpty())
    Q_EMIT answered(identity);
  else
    Q_EMIT failed(why);
}
