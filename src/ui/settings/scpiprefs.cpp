// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/scpiprefs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHostInfo>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/settings.h"

ScpiPrefs::ScpiPrefs(QWidget *parent) : SettingsPage(parent)
{
  m_label = tr("SCPI server");
  m_description = tr("Lets other programs read the meter over the network, like a bench instrument.");
  m_iconName = "network-server";

  QFormLayout *form = createForm();
  addSection(form, tr("Server"));
  QWidget *group = this;
  m_enabled = new QCheckBox(tr("&Enable the SCPI server"), group);
  m_enabled->setToolTip(tr("QtDMM answers SCPI queries (*IDN?, READ?, ...) on a TCP port. With the server on, "
                           "lxi-tools, LabVIEW, PyVISA or a few lines of Python can read the current value as "
                           "if the multimeter were a bench instrument with a LAN port. The server only reports; "
                           "it never sends anything to the meter. INITiate/ABORt start and stop a recording, "
                           "INPut ON/OFF connect and disconnect."));
  form->addRow(QString(), m_enabled);
  m_port = new QSpinBox(group);
  m_port->setRange(1, 65535);
  m_port->setValue(5025);
  m_port->setToolTip(tr("5025 is the usual raw-socket SCPI port. When it is taken (another QtDMM "
                        "instance), the next free one is used and shown in the status bar."));
  auto *portLabel = new QLabel(tr("&Port:"), group);
  portLabel->setBuddy(m_port);
  form->addRow(portLabel, m_port);
  m_bind = new QComboBox(group);
  m_bind->addItem(tr("This computer only (localhost)"));
  m_bind->addItem(tr("All network interfaces"));
  m_bind->setToolTip(tr("There is no authentication: anyone who can reach the port can read the "
                        "meter and start a recording. Open it to the network only where you trust it."));
  auto *bindLabel = new QLabel(tr("&Listen on:"), group);
  bindLabel->setBuddy(m_bind);
  form->addRow(bindLabel, m_bind);
  m_hislip = new QCheckBox(tr("Also &HiSLIP, for VISA (NI-VISA, LabVIEW, PyVISA)"), group);
  m_hislip->setToolTip(tr("HiSLIP is the LAN protocol VISA libraries prefer: the same SCPI commands, "
                          "addressed as TCPIP::host::hislip0::INSTR. It needs no extra rights."));
  form->addRow(QString(), m_hislip);
  m_hislipPort = new QSpinBox(group);
  m_hislipPort->setRange(1, 65535);
  m_hislipPort->setValue(4880);
  m_hislipPort->setToolTip(tr("4880 is the HiSLIP port VISA tries by default. When it is taken (another QtDMM "
                              "instance), the next free one is used; the address then names it: "
                              "TCPIP::host::hislip0,4881::INSTR."));
  auto *hislipLabel = new QLabel(tr("HiSLIP p&ort:"), group);
  hislipLabel->setBuddy(m_hislipPort);
  form->addRow(hislipLabel, m_hislipPort);
  m_vxi11 = new QCheckBox(tr("Also &VXI-11, for older VISA and lxi discover (port 111)"), group);
  m_vxi11->setToolTip(tr("VXI-11 is the older LAN protocol of VISA: TCPIP::host::INSTR. Clients ask the portmapper "
                         "on port 111 for it, so only one program per computer can offer it. Prefer HiSLIP where "
                         "the client has it."));
  form->addRow(QString(), m_vxi11);
  m_vxi11Rpc = new QComboBox(group);
  m_vxi11Rpc->addItem(tr("Automatic"), "auto");
  m_vxi11Rpc->addItem(tr("System rpcbind"), "system");
  m_vxi11Rpc->addItem(tr("Own, on port 111"), "own");
  m_vxi11Rpc->setToolTip(tr("Automatic: the system's rpcbind when it runs, otherwise an own portmapper. The own one "
                            "needs port 111, which Linux and BSD allow only with extra rights; QtDMM never asks "
                            "for them. The handbook (SCPI server, VXI-11) says how to set it up."));
  auto *rpcLabel = new QLabel(tr("Port&mapper:"), group);
  rpcLabel->setBuddy(m_vxi11Rpc);
  form->addRow(rpcLabel, m_vxi11Rpc);
  m_mdns = new QCheckBox(tr("&Announce by mDNS (_scpi-raw._tcp, _hislip._tcp), so lxi discover finds it"), group);
  m_mdns->setToolTip(tr("With VXI-11 on, also as _vxi-11._tcp."));
  form->addRow(QString(), m_mdns);

  m_outputs = new QCheckBox(tr("Remote control may switch o&utputs"), group);
  m_outputs->setToolTip(tr("Lets SCPI clients set power supplies and function generators and switch their outputs "
                           "(SOURce:VOLTage, FREQuency, OUTPut ON) - a script can then drive the bench. Off, these "
                           "commands are refused; switching off and QTDMM:OUTPut:ALL:OFF always work. What a client "
                           "switched on goes off when it disconnects. There is no authentication: allow it only "
                           "where you trust everyone who can reach the port."));
  form->addRow(QString(), m_outputs);
  m_scripts = new QCheckBox(tr("Remote control may start &scripts"), group);
  m_scripts->setToolTip(tr("Lets SCPI clients start the Python scripts of the Scripts menu "
                           "(QTDMM:SCRipt:RUN): only those already run once here, with the outputs allowed there. "
                           "Stopping one is always possible. "
                           "Starting a script runs a program on this computer: allow it only where you trust "
                           "everyone who can reach the port."));
  form->addRow(QString(), m_scripts);

  m_hint = new QLabel(this);
  m_hint->setWordWrap(true);
  m_hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
  form->addRow(QString(), m_hint);

  m_status = new QLabel(this);
  m_status->setWordWrap(true);
  form->addRow(QString(), m_status);

  connect(m_enabled, &QCheckBox::toggled, this, &ScpiPrefs::updateHint);
  connect(m_bind, &QComboBox::currentIndexChanged, this, &ScpiPrefs::updateHint);
  connect(m_port, &QSpinBox::valueChanged, this, &ScpiPrefs::updateHint);
  connect(m_hislip, &QCheckBox::toggled, this, &ScpiPrefs::updateHint);
  connect(m_hislipPort, &QSpinBox::valueChanged, this, &ScpiPrefs::updateHint);
  connect(m_hislip, &QCheckBox::toggled, this, [this](bool on) { m_hislipPort->setEnabled(on && m_enabled->isChecked()); });
  connect(m_vxi11, &QCheckBox::toggled, this, &ScpiPrefs::updateHint);
  connect(m_vxi11, &QCheckBox::toggled, this, [this](bool on) { m_vxi11Rpc->setEnabled(on && m_enabled->isChecked()); });
  connect(m_enabled, &QCheckBox::toggled, this, [this](bool on)
  {
    m_port->setEnabled(on);
    m_bind->setEnabled(on);
    m_hislip->setEnabled(on);
    m_hislipPort->setEnabled(on && m_hislip->isChecked());
    m_vxi11->setEnabled(on);
    m_vxi11Rpc->setEnabled(on && m_vxi11->isChecked());
    m_mdns->setEnabled(on && m_bind->currentIndex() == 1);
    m_outputs->setEnabled(on);
    m_scripts->setEnabled(on);
  });
  connect(m_bind, &QComboBox::currentIndexChanged, this, [this](int idx)
  {
    m_mdns->setEnabled(m_enabled->isChecked() && idx == 1);
  });
  updateHint();
}

bool ScpiPrefs::enabled() const { return m_enabled->isChecked(); }
int ScpiPrefs::port() const { return m_port->value(); }
bool ScpiPrefs::allInterfaces() const { return m_bind->currentIndex() == 1; }
bool ScpiPrefs::mdns() const { return m_mdns->isChecked() && allInterfaces(); }
bool ScpiPrefs::hislip() const { return m_hislip->isChecked(); }
int ScpiPrefs::hislipPort() const { return m_hislipPort->value(); }
bool ScpiPrefs::vxi11() const { return m_vxi11->isChecked(); }
QString ScpiPrefs::vxi11Rpc() const { return m_vxi11Rpc->currentData().toString(); }
bool ScpiPrefs::outputs() const { return m_outputs->isChecked(); }
bool ScpiPrefs::scripts() const { return m_scripts->isChecked(); }

void ScpiPrefs::setStatus(const QString &text)
{
  m_status->setText(text);
}

void ScpiPrefs::updateHint()
{
  if (!m_enabled->isChecked())
  {
    m_hint->clear();
    return;
  }
  const QString host = m_bind->currentIndex() == 1 ? QHostInfo::localHostName() : QString("localhost");
  QString text = tr("Try it: <code>lxi scpi -a %1 -p %2 \"*IDN?\"</code> or "
                    "<code>printf 'READ?\\n' | nc %1 %2</code>").arg(host).arg(m_port->value());
  if (m_hislip->isChecked())
  {
    const QString port = m_hislipPort->value() == 4880 ? QString() : QString(",%1").arg(m_hislipPort->value());
    text += "<br>" + tr("VISA address: <code>%1</code>").arg(QString("TCPIP::%1::hislip0%2::INSTR").arg(host, port));
  }
  if (m_vxi11->isChecked())
    text += "<br>" + tr("VXI-11: <code>%1</code>, or <code>lxi scpi -a %2 \"*IDN?\"</code>")
                       .arg(QString("TCPIP::%1::INSTR").arg(host), host);
  // a command breaks at no space of its own
  m_hint->setText(text.replace("<code>", "<code style=\"white-space:pre\">"));
}

void ScpiPrefs::defaultsSLOT()
{
  m_enabled->setChecked(m_cfg->getBool("Scpi/enabled", false));
  m_port->setValue(m_cfg->getInt("Scpi/port", 5025));
  m_bind->setCurrentIndex(m_cfg->getBool("Scpi/all-interfaces", false) ? 1 : 0);
  m_mdns->setChecked(m_cfg->getBool("Scpi/mdns", true));
  m_hislip->setChecked(m_cfg->getBool("Scpi/hislip", false));
  m_hislipPort->setValue(m_cfg->getInt("Scpi/hislip-port", 4880));
  m_vxi11->setChecked(m_cfg->getBool("Scpi/vxi11", false));
  m_vxi11Rpc->setCurrentIndex(qMax(0, m_vxi11Rpc->findData(m_cfg->getString("Scpi/vxi11-rpc", "auto"))));
  m_outputs->setChecked(m_cfg->getBool("Scpi/outputs", false));
  m_scripts->setChecked(m_cfg->getBool("Scpi/scripts", false));
  m_enabled->toggled(m_enabled->isChecked());
  updateHint();
}

void ScpiPrefs::factoryDefaultsSLOT()
{
  m_enabled->setChecked(false);
  m_port->setValue(5025);
  m_bind->setCurrentIndex(0);
  m_mdns->setChecked(true);
  m_hislip->setChecked(false);
  m_hislipPort->setValue(4880);
  m_vxi11->setChecked(false);
  m_vxi11Rpc->setCurrentIndex(0);
  m_outputs->setChecked(false);
  m_scripts->setChecked(false);
  updateHint();
}

void ScpiPrefs::applySLOT()
{
  m_cfg->setBool("Scpi/enabled", m_enabled->isChecked());
  m_cfg->setInt("Scpi/port", m_port->value());
  m_cfg->setBool("Scpi/all-interfaces", m_bind->currentIndex() == 1);
  m_cfg->setBool("Scpi/mdns", m_mdns->isChecked());
  m_cfg->setBool("Scpi/hislip", m_hislip->isChecked());
  m_cfg->setInt("Scpi/hislip-port", m_hislipPort->value());
  m_cfg->setBool("Scpi/vxi11", m_vxi11->isChecked());
  m_cfg->setString("Scpi/vxi11-rpc", vxi11Rpc());
  m_cfg->setBool("Scpi/outputs", m_outputs->isChecked());
  m_cfg->setBool("Scpi/scripts", m_scripts->isChecked());
}
