// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>

class QTimer;

/// Runs one Python script as a process of its own (no Python inside QtDMM):
/// the package qtdmm that comes with QtDMM on PYTHONPATH, where to reach
/// QtDMM in QTDMM_HOST and QTDMM_PORT, the project in QTDMM_PROJECT. The
/// script talks to QtDMM over SCPI like any other client.
///
/// The script's own folder is not on sys.path: the trust QtDMM keeps is for
/// the script's file, not for a qtdmm.py or .pyc beside it. Folders whose
/// modules it may import come with setImportDirs().
///
/// stop() closes the script's stdin: the package (QTDMM_RUNNER=1) turns
/// that into a KeyboardInterrupt, so the script's finally blocks run and
/// its outputs go off. One that does not end within kStopGraceMs is killed.
class ScriptRunner : public QObject
{
  Q_OBJECT
public:
  static constexpr int kStopGraceMs = 2000;

  explicit ScriptRunner(QObject *parent = nullptr);
  ~ScriptRunner() override;

  /// The folder with the package qtdmm (share/qtdmm/python next to the
  /// program, Resources/python in the macOS bundle, python/ beside a build);
  /// empty when there is none.
  static QString packageDir();
  /// python3 from the PATH (Windows: the launcher py, then python); empty
  /// when there is none.
  static QStringList defaultInterpreter();

  /// The interpreter and its leading arguments ("py", "-3"); empty: the default.
  void        setInterpreter(const QStringList &command) { m_interpreter = command; }
  /// Overrides packageDir() (tests, a checkout).
  void        setPackageDir(const QString &dir) { m_packageDir = dir; }
  /// Where QtDMM listens for the script (SCPI).
  void        setServer(const QString &host, quint16 port);
  /// The open project's folder for QTDMM_PROJECT; empty for none.
  void        setProject(const QString &dir) { m_project = dir; }
  /// Folders the script may import from, before PYTHONPATH (one's own scripts).
  void        setImportDirs(const QStringList &dirs) { m_importDirs = dirs; }
  /// The interpreter's arguments for @p script: started so that its folder
  /// is not on sys.path.
  static QStringList pythonArguments(const QString &script);
  /// More environment for the script (QTDMM_TOKEN).
  void        setExtraEnvironment(const QProcessEnvironment &env) { m_extra = env; }
  QProcessEnvironment extraEnvironment() const { return m_extra; }

  /// Starts @p script with @p arguments in its own folder; false (and why
  /// in error()) when it is running already or there is no interpreter.
  bool        start(const QString &script, const QStringList &arguments = {});
  /// Asks the script to end, kills it after kStopGraceMs.
  void        stop();
  /// A logic node's script: what it writes to stdout comes as lines
  /// (lineReceived()), not as output(); set before start().
  void        setLineMode(bool on) { m_lineMode = on; }
  /// Writes @p line (a newline added) to the script's stdin.
  void        send(const QByteArray &line);
  bool        isRunning() const;
  QString     script() const { return m_script; }
  QString     error() const { return m_error; }
  /// The environment start() gives the script (tests).
  QProcessEnvironment environment() const;

Q_SIGNALS:
  void        started();
  /// Text the script wrote, as it came; @p isError for stderr.
  void        output(const QString &text, bool isError);
  /// The script ended: its exit code, crashed for one that was killed or crashed.
  void        finished(int exitCode, bool crashed);
  /// In line mode: a line the script wrote to stdout, without its newline.
  void        lineReceived(const QByteArray &line);

private:
  QProcess   *m_process;
  QTimer     *m_killTimer;
  QStringList m_interpreter;
  QString     m_packageDir;
  QString     m_host = QStringLiteral("127.0.0.1");
  quint16     m_port = 5025;
  QString     m_project;
  QStringList m_importDirs;
  QString     m_script;
  QString     m_error;
  QProcessEnvironment m_extra;
  bool        m_lineMode = false;
  QByteArray  m_lineBuffer;
};
