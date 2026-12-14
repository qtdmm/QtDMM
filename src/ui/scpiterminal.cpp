// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/scpiterminal.h"

#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/settings.h"
#include "service/scpiterminalsession.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QTime>
#include <QToolBar>
#include <QVBoxLayout>

#include <utility>

namespace
{
const QString kGeometryKey = QStringLiteral("ScpiTerminal/geometry");
const QString kHistoryKey = QStringLiteral("ScpiTerminal/history");
const QString kAddressesKey = QStringLiteral("ScpiTerminal/addresses");
const QString kErrorCheckKey = QStringLiteral("ScpiTerminal/error-check");
constexpr int kMaxHistory = 200;
constexpr int kMaxAddresses = 10;
constexpr int kMaxShown = 400;   ///< longer answers are cut in the log

QString stamp()
{
  return QTime::currentTime().toString(QStringLiteral("HH:mm:ss.zzz"));
}

QString shown(const QByteArray &answer)
{
  // a block (#<n><len><bytes>) or other bytes that are no text: their size
  if (answer.startsWith('#') && answer.size() > 2 && answer.at(1) >= '1' && answer.at(1) <= '9')
    return ScpiTerminal::tr("[block of %n bytes]", nullptr, int(answer.size()));
  QString text = QString::fromUtf8(answer);
  if (text.size() > kMaxShown)
    text = ScpiTerminal::tr("%1... [%n characters]", nullptr, int(text.size())).arg(text.left(kMaxShown));
  return text.toHtmlEscaped();
}
}   // namespace

ScpiTerminal::ScpiTerminal(Settings *settings, QWidget *parent)
  : QMainWindow(parent, Qt::Window)
  , m_settings(settings)
  , m_session(new ScpiTerminalSession(this))
  , m_address(new QComboBox(this))
  , m_connect(new QPushButton(this))
  , m_identity(new QLabel(this))
  , m_log(new QPlainTextEdit(this))
  , m_input(new QLineEdit(this))
  , m_commandBox(new QComboBox(this))
  , m_send(new QPushButton(tr("&Send"), this))
  , m_usage(new QLabel(this))
  , m_errorCheck(new QCheckBox(tr("Ask SYST:ERR? after each &line"), this))
{
  setObjectName("ScpiTerminal");
  setWindowTitle(tr("SCPI terminal"));
  setAttribute(Qt::WA_DeleteOnClose, false);
  resize(760, 520);

  m_address->setEditable(true);
  m_address->setInsertPolicy(QComboBox::NoInsert);
  m_address->setMinimumContentsLength(28);
  m_address->setToolTip(tr("TCPIP host:5025, a VISA name (TCPIP0::host::inst0::INSTR, TCPIP0::host::hislip0::INSTR, "
                           "USB0::0x1AB1::0x0E11::INSTR) or USBTMC /dev/usbtmc0"));
  m_address->addItems(m_settings->getString(kAddressesKey).split('\n', Qt::SkipEmptyParts));
  m_address->setCurrentIndex(m_address->count() > 0 ? 0 : -1);
  connect(m_address->lineEdit(), &QLineEdit::returnPressed, this, &ScpiTerminal::toggleConnection);
  connect(m_connect, &QPushButton::clicked, this, &ScpiTerminal::toggleConnection);
  m_identity->setTextInteractionFlags(Qt::TextSelectableByMouse);

  const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  m_log->setReadOnly(true);
  m_log->setFont(mono);
  m_log->setMaximumBlockCount(5000);
  m_log->setUndoRedoEnabled(false);
  m_input->setFont(mono);
  m_input->setPlaceholderText(tr("*IDN?  -  Up and Down go through the lines sent"));
  m_input->installEventFilter(this);
  connect(m_input, &QLineEdit::returnPressed, this, &ScpiTerminal::sendLine);
  connect(m_send, &QPushButton::clicked, this, &ScpiTerminal::sendLine);
  connect(m_input, &QLineEdit::textChanged, this, &ScpiTerminal::showUsage);

  m_commandBox->setPlaceholderText(tr("Commands"));
  m_commandBox->setToolTip(tr("The commands of the instrument's model: one picked goes into the line"));
  m_commandBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  connect(m_commandBox, &QComboBox::activated, this, &ScpiTerminal::insertCommand);
  m_usage->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_usage->setTextFormat(Qt::PlainText);
  m_usage->setFont(mono);
  m_usage->setForegroundRole(QPalette::PlaceholderText);
  m_usage->setMinimumHeight(m_usage->fontMetrics().height());
  QStringList catalogErrors;
  m_catalog.load(QDir(m_settings->configDir()).filePath(QStringLiteral("scpi-commands.json")), &catalogErrors);
  showCommandsFor({});

  m_errorCheck->setChecked(m_settings->getBool(kErrorCheckKey, false));
  m_errorCheck->setToolTip(tr("Asks the instrument's error queue after each line and shows an error it reports"));
  m_session->setErrorCheck(m_errorCheck->isChecked());
  connect(m_errorCheck, &QCheckBox::toggled, this, [this](bool on)
  {
    m_session->setErrorCheck(on);
    m_settings->setBool(kErrorCheckKey, on);
    m_settings->save();
  });

  m_history = m_settings->getString(kHistoryKey).split('\n', Qt::SkipEmptyParts);

  auto *top = new QHBoxLayout;
  auto *addressLabel = new QLabel(tr("&Instrument:"), this);
  addressLabel->setBuddy(m_address);
  top->addWidget(addressLabel);
  top->addWidget(m_address, 1);
  top->addWidget(m_connect);
  auto *bottom = new QHBoxLayout;
  bottom->addWidget(m_commandBox);
  bottom->addWidget(m_input, 1);
  bottom->addWidget(m_send);
  auto *options = new QHBoxLayout;
  options->addWidget(m_errorCheck);
  options->addStretch(1);
  auto *clear = new QPushButton(tr("Cl&ear"), this);
  auto *save = new QPushButton(tr("Save l&og..."), this);
  connect(clear, &QPushButton::clicked, m_log, &QPlainTextEdit::clear);
  connect(save, &QPushButton::clicked, this, &ScpiTerminal::saveLog);
  options->addWidget(clear);
  options->addWidget(save);

  auto *central = new QWidget(this);
  auto *layout = new QVBoxLayout(central);
  layout->addLayout(top);
  layout->addWidget(m_identity);
  layout->addWidget(m_log, 1);
  layout->addLayout(bottom);
  layout->addWidget(m_usage);
  layout->addLayout(options);
  setCentralWidget(central);
  for (const QString &error : std::as_const(catalogErrors))
    appendLog(QStringLiteral("<span style=\"color:#c00000\">%1</span>").arg(error.toHtmlEscaped()));

  connect(m_session, &ScpiTerminalSession::sent, this, [this](const QString &line)
  {
    appendLog(QStringLiteral("<span style=\"color:gray\">%1</span> <b>&gt; %2</b>").arg(stamp(), line.toHtmlEscaped()));
  });
  connect(m_session, &ScpiTerminalSession::answered, this, [this](const QString &line, const QByteArray &answer, qint64 ms)
  {
    if (m_identityAsked && line == QLatin1String("*IDN?"))
    {
      m_identityAsked = false;
      m_identity->setText(QString::fromUtf8(answer).trimmed());
      setWindowTitle(tr("%1 - SCPI terminal").arg(QString::fromUtf8(answer).section(',', 0, 1).trimmed()));
      showCommandsFor(ScpiCommands::modelKey(QString::fromUtf8(answer)));
    }
    appendLog(QStringLiteral("<span style=\"color:gray\">%1</span> &lt; %2 <span style=\"color:gray\">(%3 ms)</span>")
              .arg(stamp(), shown(answer)).arg(ms));
  });
  connect(m_session, &ScpiTerminalSession::noAnswer, this, [this](const QString &line)
  {
    appendLog(QStringLiteral("<span style=\"color:gray\">%1 %2</span>")
              .arg(stamp(), tr("no answer to %1").arg(line).toHtmlEscaped()));
  });
  connect(m_session, &ScpiTerminalSession::instrumentError, this, [this](const QString &line, const QString &error)
  {
    appendLog(QStringLiteral("<span style=\"color:#c00000\">%1 %2</span>")
              .arg(stamp(), tr("error after %1: %2").arg(line, error).toHtmlEscaped()));
  });
  connect(m_session, &ScpiTerminalSession::failed, this, [this](const QString &why)
  {
    if (std::exchange(m_throughDevice, false))
      m_address->setCurrentIndex(m_address->count() > 0 ? 0 : -1);
    appendLog(QStringLiteral("<span style=\"color:#c00000\">%1 %2</span>")
              .arg(stamp(), tr("connection lost: %1").arg(why).toHtmlEscaped()));
    updateState();
  });

  const QByteArray geometry = QByteArray::fromBase64(m_settings->getString(kGeometryKey).toLatin1());
  if (!geometry.isEmpty())
    restoreGeometry(geometry);
  updateState();
}

void ScpiTerminal::connectTo(const QString &entry)
{
  if (m_session->isOpen())
    m_session->close();
  m_address->setEditText(entry);
  toggleConnection();
}

void ScpiTerminal::attachTo(MeterConnection *connection, const QString &name)
{
  if (m_session->isOpen())
    m_session->close();
  m_throughDevice = true;
  m_address->setEditText(name);
  if (!m_session->attach(connection, name))
  {
    m_throughDevice = false;
    appendLog(QStringLiteral("<span style=\"color:#c00000\">%1 %2</span>")
              .arg(stamp(), m_session->error().toHtmlEscaped()));
    updateState();
    return;
  }
  connected(tr("talking through %1, between its own questions").arg(name));
}

void ScpiTerminal::toggleConnection()
{
  if (m_session->isOpen())
  {
    m_session->close();
    appendLog(QStringLiteral("<span style=\"color:gray\">%1 %2</span>").arg(stamp(), tr("closed").toHtmlEscaped()));
    m_identity->clear();
    setWindowTitle(tr("SCPI terminal"));
    showCommandsFor({});
    if (std::exchange(m_throughDevice, false))
      m_address->setCurrentIndex(m_address->count() > 0 ? 0 : -1);
    updateState();
    return;
  }
  const QString entry = m_address->currentText().trimmed();
  if (entry.isEmpty())
    return;
  m_throughDevice = false;
  if (!m_session->open(entry))
  {
    appendLog(QStringLiteral("<span style=\"color:#c00000\">%1 %2</span>")
              .arg(stamp(), m_session->error().toHtmlEscaped()));
    updateState();
    return;
  }
  // the address goes first in the list of the last ones
  QStringList addresses;
  addresses << entry;
  for (int i = 0; i < m_address->count() && addresses.size() < kMaxAddresses; ++i)
    if (m_address->itemText(i) != entry)
      addresses << m_address->itemText(i);
  m_address->clear();
  m_address->addItems(addresses);
  m_address->setCurrentIndex(0);
  m_settings->setString(kAddressesKey, addresses.join('\n'));
  m_settings->save();
  connected(tr("connected to %1").arg(entry));
}

void ScpiTerminal::connected(const QString &what)
{
  appendLog(QStringLiteral("<span style=\"color:gray\">%1 %2</span>").arg(stamp(), what.toHtmlEscaped()));
  m_identityAsked = true;
  m_session->send(QStringLiteral("*IDN?"));
  updateState();
  m_input->setFocus();
}

void ScpiTerminal::sendLine()
{
  const QString line = m_input->text().trimmed();
  if (line.isEmpty() || !m_session->isOpen())
    return;
  if (ScpiTerminalSession::switchesOutputOn(line) && !m_outputsConfirmed)
  {
    QMessageBox box(QMessageBox::Question, tr("Switch an output on?"),
                    tr("<p>%1</p><p>may switch an output of the instrument on. Send it?</p>").arg(line.toHtmlEscaped()),
                    QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::No);
    auto *again = new QCheckBox(tr("Do not ask again in this window"), &box);
    box.setCheckBox(again);
    if (box.exec() != QMessageBox::Yes)
      return;
    m_outputsConfirmed = again->isChecked();
  }
  addToHistory(line);
  m_input->clear();
  m_session->send(line);
}

void ScpiTerminal::addToHistory(const QString &line)
{
  m_history.removeAll(line);
  m_history << line;
  while (m_history.size() > kMaxHistory)
    m_history.removeFirst();
  m_historyPos = -1;
  m_typed.clear();
  m_settings->setString(kHistoryKey, m_history.join('\n'));
  m_settings->save();
}

bool ScpiTerminal::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == m_input && event->type() == QEvent::KeyPress && !m_history.isEmpty())
  {
    const int key = static_cast<QKeyEvent *>(event)->key();
    if (key == Qt::Key_Up || key == Qt::Key_Down)
    {
      if (m_historyPos < 0)
        m_typed = m_input->text();
      int pos = m_historyPos < 0 ? int(m_history.size()) : m_historyPos;
      pos += key == Qt::Key_Up ? -1 : 1;
      if (pos < 0)
        pos = 0;
      if (pos >= m_history.size())
      {
        m_historyPos = -1;
        m_input->setText(m_typed);
      }
      else
      {
        m_historyPos = pos;
        m_input->setText(m_history.at(pos));
      }
      return true;
    }
  }
  return QMainWindow::eventFilter(watched, event);
}

void ScpiTerminal::appendLog(const QString &html)
{
  m_log->appendHtml(html);
}

void ScpiTerminal::showCommandsFor(const QString &modelKey)
{
  m_commands = m_catalog.commandsFor(modelKey);
  m_commandBox->clear();
  for (const ScpiCommands::Command &command : std::as_const(m_commands))
    m_commandBox->addItem(command.command);
  m_commandBox->setCurrentIndex(-1);
  showUsage();
}

void ScpiTerminal::insertCommand(int index)
{
  if (index < 0 || index >= m_commands.size())
    return;
  const ScpiCommands::Command &command = m_commands.at(index);
  // a command that takes something gets the space for it
  m_input->setText(command.usage.contains(QLatin1String(" - ")) ? command.command + ' ' : command.command);
  m_commandBox->setCurrentIndex(-1);
  m_input->setFocus();
}

void ScpiTerminal::showUsage()
{
  const ScpiCommands::Command *command = ScpiCommands::find(m_commands, m_input->text());
  m_usage->setText(command ? command->command + QLatin1String("  ") + command->usage : QString());
}

void ScpiTerminal::updateState()
{
  const bool open = m_session->isOpen();
  m_connect->setText(open ? tr("&Disconnect") : tr("&Connect"));
  m_address->setEnabled(!open);
  m_input->setEnabled(open);
  m_commandBox->setEnabled(open);
  m_send->setEnabled(open);
}

void ScpiTerminal::saveLog()
{
  // into the open project's folder, as every save dialog
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  const QString name = QStringLiteral("scpi-%1.txt").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm")));
  const ProjectFolder::Proposal where(QDir(dir).filePath(name), ProjectFolder::Documents);
  const QString path = QFileDialog::getSaveFileName(this, tr("Save log"), where.path(), tr("Text files (*.txt)"));
  if (path.isEmpty())
    return;
  QString error;
  if (!SafeFile::write(path, m_log->toPlainText().toUtf8() + '\n', &error))
    QMessageBox::warning(this, tr("Save log"), tr("Could not write %1: %2").arg(path, error));
}

void ScpiTerminal::closeEvent(QCloseEvent *event)
{
  m_settings->setString(kGeometryKey, QString::fromLatin1(saveGeometry().toBase64()));
  m_settings->save();
  m_session->close();
  m_identity->clear();
  showCommandsFor({});
  setWindowTitle(tr("SCPI terminal"));
  updateState();
  QMainWindow::closeEvent(event);
}
