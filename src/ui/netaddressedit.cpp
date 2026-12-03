// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/netaddressedit.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QStandardItemModel>

#include "device/instrument/instrumentaddress.h"

namespace
{
// the standard port of each way; VXI-11 asks rpcbind for it
constexpr quint16 kDefaultPort[] = { InstrumentAddress::kScpiPort, 0, InstrumentAddress::kHislipPort, 4000, 2217 };
const char *const kDefaultDevice[] = { "", "inst0", "hislip0", "", "" };

// "[::1]" -> "::1"; a host with ':' (IPv6) back in brackets for an entry
QString bracketed(const QString &host)
{
  return host.contains(':') ? '[' + host + ']' : host;
}
}   // namespace

NetAddressEdit::NetAddressEdit(QWidget *parent) : QWidget(parent)
{
  auto *form = new QFormLayout(this);
  form->setContentsMargins(0, 0, 0, 0);
  m_way = new QComboBox(this);
  m_way->setObjectName("ui_netWay");
  m_way->addItem(tr("SCPI over TCP (socket)"));
  m_way->addItem(tr("VXI-11"));
  m_way->addItem(tr("HiSLIP"));
  m_way->addItem(tr("qtdmm-bridge"));
  m_way->addItem(tr("RFC 2217 (serial port server)"));
  // VXI-11 and HiSLIP are understood as addresses, the clients come later
  if (auto *model = qobject_cast<QStandardItemModel *>(m_way->model()))
    for (int way : { Vxi11, Hislip })
    {
      QStandardItem *item = model->item(way);
      item->setEnabled(false);
      item->setToolTip(tr("Not yet available"));
    }
  auto *wayLabel = new QLabel(tr("Conn&ection:"), this);
  wayLabel->setBuddy(m_way);
  form->addRow(wayLabel, m_way);

  m_host = new QLineEdit(this);
  m_host->setObjectName("ui_netHost");
  m_host->setPlaceholderText(tr("Host name or IP address"));
  m_host->setToolTip(tr("A VISA name (TCPIP0::host::5025::SOCKET) or host:port pasted here fills the fields"));
  m_port = new QSpinBox(this);
  m_port->setObjectName("ui_netPort");
  m_port->setRange(1, 65535);
  m_port->setButtonSymbols(QAbstractSpinBox::NoButtons);
  m_portLabel = new QLabel(tr("P&ort:"), this);
  m_portLabel->setBuddy(m_port);
  m_device = new QLineEdit(this);
  m_device->setObjectName("ui_netDevice");
  m_deviceLabel = new QLabel(tr("&Device:"), this);
  m_deviceLabel->setBuddy(m_device);
  m_addressRow = new QHBoxLayout;
  m_addressRow->addWidget(m_host, 1);
  m_addressRow->addWidget(m_portLabel);
  m_addressRow->addWidget(m_port);
  m_addressRow->addWidget(m_deviceLabel);
  m_addressRow->addWidget(m_device);
  auto *hostLabel = new QLabel(tr("&Address:"), this);
  hostLabel->setBuddy(m_host);
  form->addRow(hostLabel, m_addressRow);

  setWay(ScpiSocket);
  m_port->setValue(kDefaultPort[ScpiSocket]);
  connect(m_way, &QComboBox::activated, this, &NetAddressEdit::wayChosen);
  connect(m_host, &QLineEdit::textEdited, this, &NetAddressEdit::addressEdited);
  connect(m_port, &QSpinBox::valueChanged, this, [this] { if (!signalsBlocked()) Q_EMIT changed(); });
  connect(m_device, &QLineEdit::textEdited, this, &NetAddressEdit::changed);
}

void NetAddressEdit::focusAddress()
{
  m_host->setFocus();
}

void NetAddressEdit::addTrailing(QWidget *widget)
{
  m_addressRow->addWidget(widget);
}

NetAddressEdit::Way NetAddressEdit::way() const
{
  return Way(m_way->currentIndex());
}

void NetAddressEdit::setWay(Way way)
{
  m_way->setCurrentIndex(way);
  m_portLabel->setVisible(way != Vxi11);
  m_port->setVisible(way != Vxi11);
  m_deviceLabel->setVisible(way == Vxi11 || way == Hislip);
  m_device->setVisible(way == Vxi11 || way == Hislip);
}

void NetAddressEdit::wayChosen()
{
  // the new way's standard port and device name
  const Way w = way();
  setWay(w);
  {
    const QSignalBlocker block(this);
    if (kDefaultPort[w])
      m_port->setValue(kDefaultPort[w]);
    m_device->setText(QString::fromLatin1(kDefaultDevice[w]));
  }
  Q_EMIT changed();
}

void NetAddressEdit::addressEdited(const QString &text)
{
  // a whole entry pasted: spread over the fields; an IPv6 address alone stays
  const QString t = text.trimmed();
  const bool whole = t.contains(QLatin1String("::")) ? InstrumentAddress::parse(t).kind != InstrumentAddress::Kind::None
                     : t.contains(' ') || (t.contains(':') && QHostAddress(t).isNull());
  if (whole)
    setEntry(t);
  Q_EMIT changed();
}

QString NetAddressEdit::entry() const
{
  const QString host = m_host->text().trimmed();
  if (host.isEmpty())
    return QString();
  const QString device = m_device->text().trimmed();
  switch (way())
  {
    case ScpiSocket:
      return QStringLiteral("TCPIP %1:%2").arg(bracketed(host)).arg(m_port->value());
    case Vxi11:
      return QStringLiteral("TCPIP0::%1::%2::INSTR").arg(host, device.isEmpty() ? QStringLiteral("inst0") : device);
    case Hislip:
    {
      const QString name = device.isEmpty() ? QStringLiteral("hislip0") : device;
      return m_port->value() == InstrumentAddress::kHislipPort
               ? QStringLiteral("TCPIP0::%1::%2::INSTR").arg(host, name)
               : QStringLiteral("TCPIP0::%1::%2,%3::INSTR").arg(host, name).arg(m_port->value());
    }
    case Bridge:
    case Rfc2217:
      return QStringLiteral("RFC2217 %1:%2").arg(bracketed(host)).arg(m_port->value());
  }
  return QString();
}

void NetAddressEdit::setEntry(const QString &entry)
{
  const QSignalBlocker block(this);
  QString e = entry.trimmed();
  const InstrumentAddress a = InstrumentAddress::parse(e);
  Way w = way();
  QString host;
  int port = 0;
  QString device;
  switch (a.kind)
  {
    case InstrumentAddress::Kind::Socket: w = ScpiSocket; host = a.host; port = a.port; break;
    case InstrumentAddress::Kind::Vxi11:  w = Vxi11;      host = a.host; device = a.name; break;
    case InstrumentAddress::Kind::Hislip: w = Hislip;     host = a.host; port = a.port; device = a.name; break;
    default:
    {
      // "RFC2217 host:port": a serial port on the network; a bare
      // "host:port" keeps the way chosen (pasted into the address)
      if (e.startsWith(QLatin1String("RFC2217 "), Qt::CaseInsensitive))
      {
        e = e.mid(8).trimmed();
        if (w != Rfc2217)
          w = Bridge;
      }
      const qsizetype colon = e.lastIndexOf(':');
      const bool bracket = e.startsWith('[');
      if (colon > 0 && (!bracket || e.at(colon - 1) == ']') && (bracket || e.indexOf(':') == colon))
      {
        host = e.left(colon);
        port = e.mid(colon + 1).toInt();
      }
      else
        host = e;
      if (host.startsWith('[') && host.endsWith(']'))
        host = host.mid(1, host.size() - 2);
    }
  }
  setWay(w);
  m_host->setText(host);
  m_port->setValue(port > 0 ? port : (kDefaultPort[w] ? kDefaultPort[w] : m_port->value()));
  m_device->setText(device.isEmpty() ? QString::fromLatin1(kDefaultDevice[w]) : device);
}

bool NetAddressEdit::isNetEntry(const QString &entry)
{
  const InstrumentAddress::Kind kind = InstrumentAddress::parse(entry).kind;
  return kind == InstrumentAddress::Kind::Socket || kind == InstrumentAddress::Kind::Vxi11
         || kind == InstrumentAddress::Kind::Hislip || entry.trimmed().startsWith(QLatin1String("RFC2217 "), Qt::CaseInsensitive);
}
