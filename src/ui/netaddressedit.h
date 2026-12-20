// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

/// A device on the network as single fields: the connection (SCPI socket,
/// VXI-11, HiSLIP, qtdmm-bridge, RFC 2217, Modbus TCP), the address, the port and, for
/// VXI-11 and HiSLIP, the device name. They stand for one port entry
/// ("TCPIP host:5025", "TCPIP0::host::hislip0::INSTR", "RFC2217 host:4000",
/// "MODBUSTCP host:502", "TCP host:17494" for a binary protocol of its own),
/// which entry() writes and setEntry() reads. A VISA name or host:port
/// pasted into the address is spread over the fields, one typed when the
/// address is left.
class NetAddressEdit : public QWidget
{
  Q_OBJECT
public:
  enum Way { ScpiSocket = 0, Vxi11, Hislip, Bridge, Rfc2217, ModbusTcp, RawTcp };

  explicit NetAddressEdit(QWidget *parent = nullptr);

  /// The port entry, empty without an address.
  QString entry() const;
  /// Fills the fields from @p entry; "RFC2217 host:port" is qtdmm-bridge
  /// unless RFC 2217 is chosen, a bare "host:port" keeps the way chosen.
  void    setEntry(const QString &entry);
  Way     way() const;
  /// The focus into the address.
  void    focusAddress();
  /// A widget after the port (the Test button).
  void    addTrailing(QWidget *widget);
  /// Whether @p entry is one of these fields: a TCPIP/VISA network entry, RFC2217, MODBUSTCP or TCP.
  static bool isNetEntry(const QString &entry);

Q_SIGNALS:
  /// A field was edited (not on setEntry()).
  void    changed();

private:
  struct Fields
  {
    Way     way;
    QString host;
    int     port;
    QString device;
  };
  /// @p entry as fields; what it leaves open from @p current / @p currentPort.
  static Fields  parse(const QString &entry, Way current, int currentPort);
  static QString build(const Fields &fields);

  void    setWay(Way way);
  void    wayChosen();
  void    addressEdited(const QString &text);
  void    spreadWhole(const QString &text, bool notify);
  static bool isWhole(const QString &text);

  QComboBox *m_way = nullptr;
  QLineEdit *m_host = nullptr;
  QLabel    *m_portLabel = nullptr;
  QSpinBox  *m_port = nullptr;
  QLabel    *m_deviceLabel = nullptr;
  QLineEdit *m_device = nullptr;
  QString    m_typed;   ///< the address before the last edit
  class QHBoxLayout *m_addressRow = nullptr;
};
