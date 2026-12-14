// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "service/scpicommands.h"

#include <QMainWindow>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class MeterConnection;
class ScpiTerminalSession;
class Settings;

/// A window of its own to talk SCPI with an instrument by hand: its address
/// (TCPIP, VXI-11, HiSLIP, USB-TMC, a VISA name), a line to type with the
/// history of the lines sent (also after a restart), and the log of what
/// was sent and answered. Before the line the commands the instrument's
/// model knows (ScpiCommands), under it the usage of the one being typed. Or through a device QtDMM has connected, between
/// its own questions (attachTo()). A line that may switch an output on is
/// sent only after a question. The talk itself is ScpiTerminalSession's.
class ScpiTerminal : public QMainWindow
{
  Q_OBJECT
public:
  explicit ScpiTerminal(Settings *settings, QWidget *parent = nullptr);

  /// Puts @p entry into the address field and connects to it.
  void connectTo(const QString &entry);
  /// Talks through the connected device @p connection, named @p name: its
  /// own questions go on, the lines typed go between them.
  void attachTo(MeterConnection *connection, const QString &name);

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void closeEvent(QCloseEvent *event) override;

private:
  void toggleConnection();
  void connected(const QString &what);
  void sendLine();
  void appendLog(const QString &html);
  void addToHistory(const QString &line);
  void updateState();
  void saveLog();
  void showCommandsFor(const QString &modelKey);
  void insertCommand(int index);
  void showUsage();

  Settings *m_settings;
  ScpiTerminalSession *m_session;
  QComboBox *m_address;
  QPushButton *m_connect;
  QLabel *m_identity;
  QPlainTextEdit *m_log;
  QLineEdit *m_input;
  QComboBox *m_commandBox;   ///< the commands of the model, picked into the line
  QPushButton *m_send;
  QLabel *m_usage;           ///< the usage of the command being typed
  ScpiCommands m_catalog;
  QList<ScpiCommands::Command> m_commands;   ///< those in m_commandBox
  QCheckBox *m_errorCheck;
  QStringList m_history;     ///< newest last
  int m_historyPos = -1;     ///< -1: the line being typed
  QString m_typed;           ///< what was typed before going through the history
  bool m_outputsConfirmed = false;   ///< "do not ask again" in this window
  bool m_identityAsked = false;
  bool m_throughDevice = false;   ///< attached to a device, not on a link of its own
};
