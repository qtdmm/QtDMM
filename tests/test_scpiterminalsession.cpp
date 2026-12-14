// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// ScpiTerminalSession against a small instrument on localhost (raw SCPI
// socket): a question and its answer, a command only written, the order of
// queued lines, a question without answer, SYST:ERR? after each line, an
// entry that is no instrument, the instrument closing the connection.
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>

#include "core/safefile.h"
#include "device/capturelog.h"
#include "ui/dialogs/capturedlg.h"
#include "core/settings.h"
#include "device/meterconnection.h"
#include "service/scpiserver.h"
#include "service/scpiterminalsession.h"
#include "ui/scpiterminal.h"
#include "testutil.h"

namespace
{
/// Answers *IDN? and MEAS?, stays silent on FOO?; BAD is an unknown command,
/// reported by the next SYST:ERR?. Remembers what it was sent.
class FakeInstrument : public QObject
{
public:
  FakeInstrument()
  {
    server.listen(QHostAddress::LocalHost, 0);
    QObject::connect(&server, &QTcpServer::newConnection, this, [this]
    {
      client = server.nextPendingConnection();
      QObject::connect(client, &QTcpSocket::readyRead, this, [this]
      {
        buffer += client->readAll();
        for (qsizetype end; (end = buffer.indexOf('\n')) >= 0; buffer.remove(0, end + 1))
        {
          const QByteArray line = buffer.left(end);
          received << line;
          if (line == "*IDN?")
            client->write("ACME,PSU1,42,1.0\n");
          else if (line == "MEAS?")
            client->write("1.234E+00\n");
          else if (line == "BAD")
            error = "-113,\"Undefined header\"";
          else if (line == "SYST:ERR?")
          {
            client->write(error + "\n");
            error = "0,\"No error\"";
          }
        }
      });
    });
  }
  QString entry() const { return QString("TCPIP 127.0.0.1:%1").arg(server.serverPort()); }
  QTcpServer server;
  QTcpSocket *client = nullptr;
  QByteArray buffer;
  QByteArrayList received;
  QByteArray error = "0,\"No error\"";
};

struct Log
{
  explicit Log(ScpiTerminalSession &s)
  {
    QObject::connect(&s, &ScpiTerminalSession::sent, [this](const QString &l) { sent << l; });
    QObject::connect(&s, &ScpiTerminalSession::answered, [this](const QString &l, const QByteArray &a, qint64)
    { answers << l + " -> " + QString::fromUtf8(a); });
    QObject::connect(&s, &ScpiTerminalSession::noAnswer, [this](const QString &l) { silent << l; });
    QObject::connect(&s, &ScpiTerminalSession::instrumentError, [this](const QString &l, const QString &e)
    { errors << l + ": " + e; });
    QObject::connect(&s, &ScpiTerminalSession::failed, [this](const QString &w) { failure = w.isEmpty() ? "?" : w; });
    QObject::connect(&s, &ScpiTerminalSession::idle, [this] { ++idles; });
  }
  QStringList sent, answers, silent, errors;
  QString failure;
  int idles = 0;
};
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);

  // a question, a command, the order of what was queued
  {
    FakeInstrument inst;
    ScpiTerminalSession s;
    Log log(s);
    check(s.open(inst.entry()), "open: " + s.error());
    s.send("  *IDN?  ");
    s.send("VOLT 5");
    s.send("");
    s.send("MEAS?");
    check(waitFor([&] { return log.answers.size() == 2 && s.pending() == 0; }), "answers: " + log.answers.join(" | "));
    check(log.answers == QStringList{ "*IDN? -> ACME,PSU1,42,1.0", "MEAS? -> 1.234E+00" }, "answers in order: " + log.answers.join(" | "));
    check(log.sent == QStringList{ "*IDN?", "VOLT 5", "MEAS?" }, "sent trimmed, the empty line left out: " + log.sent.join(" | "));
    check(waitFor([&] { return inst.received.size() == 3; }) && inst.received[1] == "VOLT 5", "the command reached the instrument");
    check(log.idles > 0, "idle at the end");
  }

  // a question without answer: reported after the timeout, the next goes on
  {
    FakeInstrument inst;
    ScpiTerminalSession s;
    Log log(s);
    s.open(inst.entry());
    s.send("FOO?");
    s.send("*IDN?");
    check(waitFor([&] { return !log.answers.isEmpty(); }, ScpiTerminalSession::kAnswerTimeoutMs + 3000), "after the silence");
    check(log.silent == QStringList{ "FOO?" }, "FOO? without answer: " + log.silent.join(" | "));
    check(log.answers == QStringList{ "*IDN? -> ACME,PSU1,42,1.0" }, "*IDN? answered after it: " + log.answers.join(" | "));
  }

  // SYST:ERR? after each line: only an error is reported
  {
    FakeInstrument inst;
    ScpiTerminalSession s;
    Log log(s);
    s.setErrorCheck(true);
    s.open(inst.entry());
    s.send("VOLT 5");
    s.send("BAD");
    s.send("MEAS?");
    check(waitFor([&] { return !log.answers.isEmpty() && s.pending() == 0; }, 5000), "error check: done");
    check(log.errors == QStringList{ "BAD: -113,\"Undefined header\"" }, "error check: only BAD: " + log.errors.join(" | "));
    check(log.answers == QStringList{ "MEAS? -> 1.234E+00" }, "error check: SYST:ERR? is no answer of its own: " + log.answers.join(" | "));
    check(inst.received.count("SYST:ERR?") == 3, "error check: asked after each line");
  }

  // no instrument entry; the instrument closes the connection
  {
    ScpiTerminalSession s;
    check(!s.open("COM3") && !s.error().isEmpty() && !s.isOpen(), "COM3 is no instrument: " + s.error());
    FakeInstrument inst;
    Log log(s);
    s.open(inst.entry());
    s.send("*IDN?");
    check(waitFor([&] { return !log.answers.isEmpty(); }), "before the close");
    inst.client->close();
    s.send("MEAS?");
    check(waitFor([&] { return !log.failure.isEmpty() || !log.silent.isEmpty(); }, ScpiTerminalSession::kAnswerTimeoutMs + 3000),
          "closed by the instrument: reported");
  }

  // through a connected device (another QtDMM as a device, its SCPI server):
  // the lines between the decoder's own questions, a command waits for *OPC?
  {
    ScpiServer server;
    ScpiDevice meter;
    server.addDevice(&meter);
    meter.setModel("UNI-T UT61E");
    meter.setConnected(true);
    check(server.start(QHostAddress::LocalHost, 0), "device: the other QtDMM listens");
    MeterConnection dmm(nullptr);
    DmmDecoder::DMMInfo info;
    info.vendor = "QtDMM";
    info.model = "Remote instance";
    info.protocol = FrameFormat::QtDMMRemote;
    dmm.setDmmInfo(info);
    dmm.setFormat(FrameFormat::QtDMMRemote);
    dmm.setDevice(QString("TCPIP 127.0.0.1:%1").arg(server.port()));
    dmm.open(false);
    check(waitFor([&] { return dmm.isOpen(); }, 3000), "device: open");
    ScpiTerminalSession s;
    Log log(s);
    s.setErrorCheck(true);
    check(s.attach(&dmm, "Remote"), "device: attached " + s.error());
    s.send("*IDN?");
    s.send("*CLS");
    s.send("NOPE:NOTHING");
    s.send("*IDN?");
    check(waitFor([&] { return log.answers.size() == 2 && s.pending() == 0; }, 15000),
          "device: answered through the device: " + log.answers.join(" | ") + " / " + log.silent.join(" | "));
    check(log.answers.value(0).startsWith("*IDN? -> QtDMM,"), "device: *IDN? of the other QtDMM: " + log.answers.value(0));
    check(log.errors.size() == 1 && log.errors[0].startsWith("NOPE:NOTHING: -113"), "device: the unknown command's error: " + log.errors.join(" | "));
    check(log.silent.isEmpty(), "device: nothing silent: " + log.silent.join(" | "));
    ScpiTerminalSession other;
    check(!other.attach(nullptr, "None") && !other.error().isEmpty(), "device: none is refused");
    dmm.close();
    check(waitFor([&] { return !log.failure.isEmpty(); }), "device: closed, the session hears it");
  }

  // the capture of an SCPI instrument QtDMM does not know: each answer with its question
  {
    FakeInstrument inst;
    MeterConnection dmm(nullptr);
    DmmDecoder::DMMInfo info;
    info.vendor = "ACME";
    info.model = "PSU1";
    info.protocol = FrameFormat::ScpiCapture;
    dmm.setDmmInfo(info);
    dmm.setFormat(FrameFormat::ScpiCapture);
    dmm.setDevice(inst.entry());
    dmm.open(false);
    check(waitFor([&] { return dmm.isOpen(); }, 3000), "capture: open");
    CaptureDlg dlg(&dmm, "ACME", nullptr);
    waitFor([] { return false; }, 1500);   // a second and a half of polling
    check(inst.received.isEmpty(), "capture: asks nothing by itself: " + QString::fromUtf8(inst.received.join(" | ")));
    dlg.ask({ "*IDN?", "FOO?", "MEAS?" });
    check(waitFor([&] { return dlg.log().frames().size() == 3; }, 15000),
          QString("capture: three frames, got %1").arg(dlg.log().frames().size()));
    const QList<CaptureLog::Frame> &frames = dlg.log().frames();
    check(frames.size() == 3 && frames[0].query == "*IDN?" && frames[0].bytes == "ACME,PSU1,42,1.0",
          "capture: *IDN? with its answer");
    check(frames.size() == 3 && frames[1].query == "FOO?" && frames[1].noAnswer, "capture: FOO? without answer");
    check(frames.size() == 3 && frames[2].query == "MEAS?" && frames[2].bytes == "1.234E+00", "capture: MEAS? after the silent one");
    if (!qEnvironmentVariableIsEmpty("QTDMM_TEST_SHOT_CAPTURE"))
    {
      dlg.show();
      dlg.grab().save(qEnvironmentVariable("QTDMM_TEST_SHOT_CAPTURE"));
    }
    auto *shown = dlg.findChild<QLineEdit *>("ui_captureShown");
    shown->setText("1.234 V");
    QMetaObject::invokeMethod(shown, "returnPressed");
    check(dlg.log().kept().size() == 1 && dlg.log().kept()[0].frame.query == "MEAS?", "capture: the newest kept");
    const QString yaml = dlg.yaml();
    check(yaml.contains("protocol: ScpiCapture") && yaml.contains("query: \"MEAS?\"")
          && yaml.contains("does not know this SCPI instrument"), "capture: query in the export:\n" + yaml);
    check(!CaptureDlg::standardQuestions().contains("MEAS?"), "capture: MEAS? not asked by itself (it switches the meter)");
    dmm.close();
  }

  // the window: connect, a line typed and sent, its answer in the log, the history kept
  {
    FakeInstrument inst;
    QTemporaryDir cfg;
    Settings settings("terminal", cfg.path());
    check(SafeFile::write(QDir(settings.configDir()).filePath("scpi-commands.json"),
                          R"({"sets":[{"models":["ACME,PSU"],"commands":[{"command":"MEASure?","usage":"the value"}]}]})"),
          "window: own command file");
    {
      ScpiTerminal term(&settings);
      term.show();
      term.connectTo(inst.entry());
      auto *input = term.findChild<QLineEdit *>(QString(), Qt::FindDirectChildrenOnly);
      const auto edits = term.findChildren<QLineEdit *>();
      for (QLineEdit *e : edits)
        if (e->placeholderText().startsWith("*IDN?"))
          input = e;
      auto *log = term.findChild<QPlainTextEdit *>();
      check(input && log, "window: input and log");
      check(waitFor([&] { return log->toPlainText().contains("ACME,PSU1"); }), "window: *IDN? asked on connect: " + log->toPlainText());
      check(term.windowTitle().startsWith("ACME,PSU1"), "window: title names the instrument: " + term.windowTitle());
      QComboBox *commands = nullptr;
      for (QComboBox *c : term.findChildren<QComboBox *>())
        if (c->placeholderText() == "Commands")
          commands = c;
      check(commands && waitFor([&] { return commands->count() > 0 && commands->itemText(0) == "MEASure?"; }),
            "window: the model's own command first");
      const int errIndex = commands->findText("SYSTem:ERRor?");
      check(errIndex > 0, "window: the common commands too");
      commands->activated(errIndex);
      check(input->text() == "SYSTem:ERRor?", "window: a picked command goes into the line: " + input->text());
      bool usageShown = false;
      for (QLabel *l : term.findChildren<QLabel *>())
        usageShown = usageShown || l->text().startsWith("SYSTem:ERRor?  the oldest error");
      check(usageShown, "window: its usage under the line");
      input->setText("MEAS?");
      QMetaObject::invokeMethod(input, "returnPressed");
      check(waitFor([&] { return log->toPlainText().contains("< 1.234E+00"); }), "window: answer in the log: " + log->toPlainText());
      check(input->text().isEmpty(), "window: input emptied");
      if (!qEnvironmentVariableIsEmpty("QTDMM_TEST_SHOT"))
        term.grab().save(qEnvironmentVariable("QTDMM_TEST_SHOT"));
      term.close();
    }
    ScpiTerminal again(&settings);
    QLineEdit *input = nullptr;
    for (QLineEdit *e : again.findChildren<QLineEdit *>())
      if (e->placeholderText().startsWith("*IDN?"))
        input = e;
    again.connectTo(inst.entry());
    QKeyEvent up(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
    QApplication::sendEvent(input, &up);
    check(input->text() == "MEAS?", "window: history kept after a restart: " + input->text());
  }

  // lines that may switch an output on
  for (const char *on : { "OUTP ON", "outp 1", "OUTPut:STATe ON", "OUTP2:STAT 1", ":SOUR1:OUTP ON", "VOLT 5;:OUTP 1", "INST CH1;OUTP ON" })
    check(ScpiTerminalSession::switchesOutputOn(on), QString("switches on: ") + on);
  for (const char *off : { "OUTP OFF", "OUTP 0", "OUTP?", "*RST", "VOLT 1", "OUTP:PROT:CLE", "OUTPUT2:STATE OFF" })
    check(!ScpiTerminalSession::switchesOutputOn(off), QString("does not switch on: ") + off);

  if (failed == 0)
    qInfo() << "All SCPI terminal session tests passed.";
  return failed == 0 ? 0 : 1;
}
