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
  // typed: spread when the address is left (a ':' typed is no whole entry yet)
  connect(m_host, &QLineEdit::editingFinished, this, [this] { spreadWhole(m_host->text(), true); });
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

bool NetAddressEdit::isWhole(const QString &text)
{
  // a whole entry ("TCPIP0::…", "RFC2217 h:p", "host:port"); an IPv6 address alone is none
  const QString t = text.trimmed();
  if (!QHostAddress(t).isNull())
    return false;
  return t.contains(QLatin1String("::")) ? InstrumentAddress::parse(t).kind != InstrumentAddress::Kind::None
                                         : t.contains(' ') || t.contains(':');
}

void NetAddressEdit::spreadWhole(const QString &text, bool notify)
{
  if (!isWhole(text))
    return;
  setEntry(text.trimmed());
  if (notify)
    Q_EMIT changed();
}

void NetAddressEdit::addressEdited(const QString &text)
{
  // pasted (more than one character at once): over the fields now; typed
  // key by key only when the address is left, else "host:" would lose its ':'
  if (text.size() > m_typed.size() + 1)
    spreadWhole(text, false);
  m_typed = m_host->text();
  Q_EMIT changed();
}

QString NetAddressEdit::entry() const
{
  Fields f { way(), m_host->text().trimmed(), m_port->value(), m_device->text().trimmed() };
  // typed, not yet spread: as it will be
  if (isWhole(f.host))
    f = parse(f.host, f.way, f.port);
  return build(f);
}

QString NetAddressEdit::build(const Fields &f)
{
  if (f.host.isEmpty())
    return QString();
  switch (f.way)
  {
    case ScpiSocket:
      return QStringLiteral("TCPIP %1:%2").arg(bracketed(f.host)).arg(f.port);
    case Vxi11:
      return QStringLiteral("TCPIP0::%1::%2::INSTR").arg(f.host, f.device.isEmpty() ? QStringLiteral("inst0") : f.device);
    case Hislip:
    {
      const QString name = f.device.isEmpty() ? QStringLiteral("hislip0") : f.device;
      return f.port == InstrumentAddress::kHislipPort
               ? QStringLiteral("TCPIP0::%1::%2::INSTR").arg(f.host, name)
               : QStringLiteral("TCPIP0::%1::%2,%3::INSTR").arg(f.host, name).arg(f.port);
    }
    case Bridge:
    case Rfc2217:
      return QStringLiteral("RFC2217 %1:%2").arg(bracketed(f.host)).arg(f.port);
  }
  return QString();
}

NetAddressEdit::Fields NetAddressEdit::parse(const QString &entry, Way current, int currentPort)
{
  QString e = entry.trimmed();
  const InstrumentAddress a = InstrumentAddress::parse(e);
  Fields f { current, QString(), 0, QString() };
  switch (a.kind)
  {
    case InstrumentAddress::Kind::Socket: f = { ScpiSocket, a.host, a.port, QString() }; break;
    case InstrumentAddress::Kind::Vxi11:  f = { Vxi11, a.host, 0, a.name }; break;
    case InstrumentAddress::Kind::Hislip: f = { Hislip, a.host, a.port, a.name }; break;
    default:
    {
      // "RFC2217 host:port": a serial port on the network; a bare
      // "host:port" keeps the way chosen (pasted into the address)
      if (e.startsWith(QLatin1String("RFC2217 "), Qt::CaseInsensitive))
      {
        e = e.mid(8).trimmed();
        if (f.way != Rfc2217)
          f.way = Bridge;
      }
      const qsizetype colon = e.lastIndexOf(':');
      const bool bracket = e.startsWith('[');
      if (colon > 0 && (!bracket || e.at(colon - 1) == ']') && (bracket || e.indexOf(':') == colon))
      {
        f.host = e.left(colon);
        f.port = e.mid(colon + 1).toInt();
      }
      else
        f.host = e;
      if (f.host.startsWith('[') && f.host.endsWith(']'))
        f.host = f.host.mid(1, f.host.size() - 2);
    }
  }
  if (f.port <= 0)
    f.port = kDefaultPort[f.way] ? kDefaultPort[f.way] : currentPort;
  if (f.device.isEmpty())
    f.device = QString::fromLatin1(kDefaultDevice[f.way]);
  return f;
}

void NetAddressEdit::setEntry(const QString &entry)
{
  const QSignalBlocker block(this);
  const Fields f = parse(entry, way(), m_port->value());
  setWay(f.way);
  m_host->setText(f.host);
  m_typed = f.host;
  m_port->setValue(f.port);
  m_device->setText(f.device);
}

bool NetAddressEdit::isNetEntry(const QString &entry)
{
  const InstrumentAddress::Kind kind = InstrumentAddress::parse(entry).kind;
  return kind == InstrumentAddress::Kind::Socket || kind == InstrumentAddress::Kind::Vxi11
         || kind == InstrumentAddress::Kind::Hislip || entry.trimmed().startsWith(QLatin1String("RFC2217 "), Qt::CaseInsensitive);
}
