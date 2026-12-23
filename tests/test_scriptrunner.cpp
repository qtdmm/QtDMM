// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ScriptRunner: a Python script as a process of its own - the environment it
// gets, its output, its exit code, stopping it (the package's KeyboardInterrupt
// when stdin closes, killing one that ignores it). Argument: tools/qtdmm-py.
// Without python3 on the machine the test is skipped (exit code 77).

#include <QtCore>

#include "core/projectfolder.h"
#include "core/settings.h"
#include "logic/simrelaynode.h"
#include "service/scpidevice.h"
#include "service/scpiendpoint.h"
#include "service/scpiserver.h"
#include "service/scriptargs.h"
#include "service/scriptlibrary.h"
#include "service/scriptrunner.h"
#include "service/scriptservice.h"
#include "testutil.h"

namespace
{
QString write(const QDir &dir, const QString &name, const QByteArray &code)
{
  QFile f(dir.filePath(name));
  const bool written = f.open(QIODevice::WriteOnly) && f.write(code) == code.size();
  check(written, "wrote " + name);
  return f.fileName();
}

struct Run
{
  QString out, err;
  int code = -100;
  bool crashed = false;
  bool done = false;
  bool started = false;

  explicit Run(ScriptRunner &r)
  {
    QObject::connect(&r, &ScriptRunner::output, &r, [this](const QString &t, bool e) { (e ? err : out) += t; });
    QObject::connect(&r, &ScriptRunner::started, &r, [this] { started = true; });
    QObject::connect(&r, &ScriptRunner::finished, &r, [this](int c, bool x)
    {
      code = c;
      crashed = x;
      done = true;
    });
  }
};
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  if (argc < 2)
  {
    qWarning() << "usage: test_scriptrunner <tools/qtdmm-py>";
    return 1;
  }
  if (ScriptRunner::defaultInterpreter().isEmpty())
  {
    qInfo() << "no python3: skipped";
    return 77;
  }
  const QString package = QString::fromLocal8Bit(argv[1]);
  QTemporaryDir tmp;
  const QDir dir(tmp.path());

  // the environment: the package, where QtDMM is, the project, the marker
  {
    ScriptRunner r;
    r.setPackageDir(package);
    r.setServer("127.0.0.1", 5099);
    r.setProject(tmp.path());
    QProcessEnvironment extra;
    extra.insert("QTDMM_TOKEN", "abc");
    r.setExtraEnvironment(extra);
    const QString script = write(dir, "env.py",
      "import os, sys, qtdmm\n"
      "print(qtdmm.__file__)\n"
      "print(os.environ['QTDMM_HOST'], os.environ['QTDMM_PORT'], os.environ['QTDMM_RUNNER'], os.environ['QTDMM_TOKEN'])\n"
      "print(os.path.samefile(os.getcwd(), os.environ['QTDMM_PROJECT']))\n"
      "print('args', sys.argv[1:])\n"
      "print('Grüße', file=sys.stderr)\n"
      "sys.exit(3)\n");
    Run run(r);
    check(r.start(script, { "--points", "5" }), "env: started " + r.error());
    check(waitFor([&] { return run.done; }, 10000), "env: finished");
    // Windows writes \r\n and native separators
    const QStringList lines = QString(run.out).remove('\r').split('\n');
    const QString packageFile = QDir::fromNativeSeparators(lines.value(0));
    check(run.started && run.code == 3 && !run.crashed, QString("env: exit code 3, got %1").arg(run.code));
    check(packageFile.startsWith(QDir(package).canonicalPath(), Qt::CaseInsensitive)
            || packageFile.startsWith(QDir::fromNativeSeparators(package), Qt::CaseInsensitive),
          "env: the package from PYTHONPATH: " + lines.value(0));
    check(lines.value(1) == "127.0.0.1 5099 1 abc", "env: host, port, marker, extra: " + lines.value(1));
    check(lines.value(2) == "True", "env: runs in its own folder (here the project)");
    check(lines.value(3) == "args ['--points', '5']", "env: arguments " + lines.value(3));
    check(run.err.trimmed() == QString::fromUtf8("Grüße"), "env: stderr as UTF-8: " + run.err);
    check(!r.isRunning(), "env: not running after the end");
  }

  // the script's folder is not on sys.path: a qtdmm.py beside it is not
  // imported (the trust is for the script only); an import folder is
  {
    QTemporaryDir other, mods;
    const QDir od(other.path());
    write(od, "qtdmm.py", "print('SHADOW')\n");
    write(QDir(mods.path()), "helper.py", "X = 7\n");
    const QString script = write(od, "safe.py",
      "import qtdmm, helper\n"
      "print('helper', helper.X)\n"
      "raise ValueError('boom')\n");
    ScriptRunner r;
    r.setPackageDir(package);
    r.setImportDirs({ mods.path() });
    Run run(r);
    check(r.start(script), "safe: started " + r.error());
    check(waitFor([&] { return run.done; }, 10000), "safe: finished");
    check(!run.out.contains("SHADOW") && run.out.contains("helper 7"), "safe: no module from beside, the import folder's: " + run.out);
    check(run.code == 1 && run.err.contains("safe.py") && !run.err.contains("<string>") && !run.err.contains("runpy"),
          "safe: the traceback starts at the script: " + run.err);
  }

  // stop: closing stdin is Ctrl+C for a script with the package
  {
    ScriptRunner r;
    r.setPackageDir(package);
    const QString script = write(dir, "stop.py",
      "import time, qtdmm\n"
      "try:\n"
      "    print('running')\n"
      "    time.sleep(30)\n"
      "finally:\n"
      "    print('cleanup')\n");
    Run run(r);
    r.start(script);
    check(waitFor([&] { return run.out.contains("running"); }, 10000), "stop: running");
    QElapsedTimer t;
    t.start();
    r.stop();
    check(waitFor([&] { return run.done; }, 5000), "stop: ended");
    check(run.out.contains("cleanup") && t.elapsed() < ScriptRunner::kStopGraceMs,
          QString("stop: finally ran, before the kill (%1 ms)").arg(t.elapsed()));
    check(run.err.contains("KeyboardInterrupt"), "stop: as Ctrl+C");
  }

  // a script without the package does not hear the stop: killed after the grace time
  {
    ScriptRunner r;
    r.setPackageDir(package);
    const QString script = write(dir, "deaf.py",
      "import signal, time\n"
      "signal.signal(signal.SIGINT, signal.SIG_IGN)\n"
      "print('running')\n"
      "time.sleep(30)\n");
    Run run(r);
    r.start(script);
    check(waitFor([&] { return run.out.contains("running"); }, 10000), "kill: running");
    QElapsedTimer t;
    t.start();
    r.stop();
    check(waitFor([&] { return run.done; }, ScriptRunner::kStopGraceMs + 3000), "kill: ended");
    check(t.elapsed() >= ScriptRunner::kStopGraceMs - 100 && run.crashed,
          QString("kill: after the grace time, as a crash (%1 ms)").arg(t.elapsed()));
  }

  // no interpreter, a second start while running
  {
    ScriptRunner r;
    r.setInterpreter({ dir.filePath("no-such-python") });
    Run run(r);
    r.start(write(dir, "x.py", "print(1)\n"));
    check(waitFor([&] { return run.done; }, 5000) && run.code == -1 && run.crashed && !run.err.isEmpty(),
          "an interpreter that does not start: finished(-1, crashed) with the reason");
    ScriptRunner busy;
    busy.setPackageDir(package);
    Run b(busy);
    busy.start(write(dir, "slow.py", "import time\ntime.sleep(5)\n"));
    check(!busy.start(dir.filePath("x.py")) && !busy.error().isEmpty(), "a second start is refused");
    busy.stop();
    waitFor([&] { return b.done; }, ScriptRunner::kStopGraceMs + 3000);
  }

  // ScriptService: the script reaches QtDMM through the local listener with its token
  {
    ScpiServer scpi;
    ScriptService service(&scpi);
    service.setPackageDir(package);
    QList<int> counts;
    QObject::connect(&service, &ScriptService::runningChanged, [&](int n) { counts << n; });
    const QString script = write(dir, "talk.py",
      "import qtdmm\n"
      "with qtdmm.connect() as qd:\n"
      "    print(qd.identify().split(',')[0])\n"
      "    print(qd.query('QTDMM:REMote:HOLD?'))\n");
    QString error;
    QProcessEnvironment alarmEnv;
    alarmEnv.insert("QTDMM_ALARM", "hot");
    ScriptRunner *r = service.run(script, {}, true, &error, alarmEnv);
    check(r && error.isEmpty(), "service: started " + error);
    check(r && r->environment().value("QTDMM_ALARM") == "hot" && !r->environment().value("QTDMM_TOKEN").isEmpty(),
          "service: more environment for the script, the token too");
    check(scpi.localPort() != 0 && !scpi.isListening(), "service: the local listener is open, the server stays off");
    QString out, err;
    bool done = false;
    if (r)
    {
      QObject::connect(r, &ScriptRunner::output, r, [&](const QString &t, bool e) { (e ? err : out) += t; });
      QObject::connect(r, &ScriptRunner::finished, r, [&] { done = true; });
    }
    check(waitFor([&] { return done; }, 10000), "service: the script ended");
    check(QString(out).remove('\r').split('\n').value(0) == "QtDMM" && err.isEmpty(),
          "service: it talked to QtDMM (the token accepted): " + out + err);
    check(waitFor([&] { return service.running().isEmpty() && scpi.localPort() == 0; }),
          "service: the listener closes with the last script");
    check(counts == QList<int>({ 1, 0 }), "service: running 1, then 0");
    ScriptService none(&scpi);
    none.setInterpreter({ dir.filePath("no-such-python") });
    check(none.run(script, {}, false) == nullptr || waitFor([&] { return none.running().isEmpty(); }),
          "service: one that does not start goes again");
    check(waitFor([&] { return scpi.localPort() == 0; }), "service: ... and the listener with it");
  }

  // ScriptLibrary: the project's, one's own; trust by contents, outputs and arguments by path
  {
    QTemporaryDir cfgDir;
    Settings cfg("scripts", cfgDir.path());
    ScriptLibrary lib(&cfg);
    const QString project = dir.filePath("proj");
    const QString projectScripts = ProjectFolder::dirFor(project, ProjectFolder::Scripts);
    check(projectScripts == ScriptLibrary::projectDir(project) && projectScripts.endsWith("/scripts"),
          "library: the project's folder scripts/ " + projectScripts);
    check(ProjectFolder::kindOf("a.py") == ProjectFolder::Scripts, "library: .py is a script");
    const QString own = ScriptLibrary::ownDir(cfg.configDir());
    QDir().mkpath(own);
    const QString a = write(QDir(projectScripts), "b_sweep.py", "print(1)\n");
    write(QDir(projectScripts), "A_first.py", "print(2)\n");
    write(QDir(projectScripts), "notes.txt", "x");
    const QString mine = write(QDir(own), "mine.py", "print(3)\n");
    const QList<ScriptLibrary::Entry> all = ScriptLibrary::list(project, cfg.configDir());
    QStringList names;
    for (const ScriptLibrary::Entry &e : all)
      if (e.origin != ScriptLibrary::Example)
        names << QString::number(e.origin) + e.name;
    check(names == QStringList({ "0A_first", "0b_sweep", "1mine" }), "library: project then own, by name: " + names.join(','));
    const ScriptLibrary::Entry pa{ a, "b_sweep", ScriptLibrary::Project };
    check(!lib.isTrusted(pa) && lib.isTrusted({ mine, "mine", ScriptLibrary::Own }),
          "library: a project's script not trusted, one's own is");
    lib.trust(a);
    check(lib.isTrusted(pa), "library: trusted");
    write(QDir(projectScripts), "b_sweep.py", "print('changed')\n");
    check(!lib.isTrusted(pa), "library: changed contents ask again");
    check(!lib.outputsDecided(a) && !lib.mayUseOutputs(a), "library: outputs not decided, not allowed");
    lib.setMayUseOutputs(a, true);
    lib.setArguments(a, { "--psu", "SPM 6103" });
    lib.setOnToolbar(a, true);
    lib.setShortcut(a, "Ctrl+Alt+1");
    ScriptLibrary again(&cfg);
    check(again.outputsDecided(a) && again.mayUseOutputs(a) && again.arguments(a) == QStringList({ "--psu", "SPM 6103" })
            && again.onToolbar(a) && again.shortcut(a) == "Ctrl+Alt+1" && !again.onToolbar(mine),
          "library: kept in the settings (outputs, arguments, toolbar, key)");
  }

  // ScriptArgs: what the package says of a parser, the command line from the form
  {
    const ScriptArgs a = ScriptArgs::fromOutput(
      "noise\nQTDMM-ARGS:{\"description\":\"D\",\"arguments\":["
      "{\"dest\":\"psu\",\"flag\":\"--psu\",\"kind\":\"device\",\"default\":\"\",\"help\":\"h\",\"choices\":[],\"required\":true},"
      "{\"dest\":\"stop\",\"flag\":\"--stop\",\"kind\":\"float\",\"default\":\"0.8\",\"help\":\"\",\"choices\":[],\"required\":false},"
      "{\"dest\":\"log\",\"flag\":\"--log\",\"kind\":\"switch\",\"default\":\"False\",\"help\":\"\",\"choices\":[],\"required\":false},"
      "{\"dest\":\"name\",\"flag\":\"\",\"kind\":\"text\",\"default\":\"\",\"help\":\"\",\"choices\":[],\"required\":true}]}\n");
    check(a.description == "D" && a.params.size() == 4 && a.params[0].kind == ScriptArgs::Device
            && a.params[1].kind == ScriptArgs::Float && a.params[2].kind == ScriptArgs::Switch && a.params[2].defaultValue == "0",
          "args: parsed from the output");
    check(a.missing({}) == QStringList({ "psu", "name" }), "args: required ones missing");
    const QStringList line = a.arguments({ { "psu", "SPM 6103" }, { "stop", "1,5" }, { "log", "1" }, { "name", "run 1" } });
    check(line == QStringList({ "--psu", "SPM 6103", "--stop", "1.5", "--log", "run 1" }),
          "args: the command line, a decimal comma as point: " + line.join('|'));
    check(a.arguments({ { "psu", "X" }, { "stop", "" }, { "log", "0" }, { "name", "n" } }) == QStringList({ "--psu", "X", "n" }),
          "args: empty and unticked left out");
    check(ScriptArgs::fromOutput("no marker").isEmpty(), "args: none without the line");
  {
    // the kinds of device a form offers; "voltage" takes a generator, not a thermometer
    const ScriptArgs::Instrument gen { "G", "Gen", true, false, true, true };
    const ScriptArgs::Instrument thermo { "T", "Thermo", true, false, false, false };
    const ScriptArgs::Instrument dmm { "M", "DMM", true, false, false, true };
    check(gen.is("voltage") && dmm.is("voltage") && !thermo.is("voltage"), "args: kind voltage");
    check(!gen.is("meter") && thermo.is("meter") && gen.is("generator"), "args: kind meter, generator");
  }
  }

  // ScriptService::describe: an example's form; scripts it must not start
  {
    ScpiServer scpi;
    ScriptService service(&scpi);
    service.setPackageDir(package);
    {
      // what the examples show is in the list QtDMM translates (ScriptExamples)
      const QStringList known = ScriptArgs::exampleTexts();
      QStringList missing;
      const auto need = [&](const QString &text)
      {
        if (!text.simplified().isEmpty() && !known.contains(text.simplified()))
          missing << text.simplified();
      };
      const QFileInfoList examples = QDir(QDir(package).filePath("examples")).entryInfoList({ "*.py" }, QDir::Files);
      for (const QFileInfo &f : examples)
      {
        need(ScriptLibrary::titleOf(f.filePath()));
        const ScriptArgs e = service.describe(f.filePath());
        need(e.shownDescription());
        for (const ScriptArgs::Param &p : e.params)
        {
          need(p.shownLabel());
          need(p.help);
        }
      }
      check(examples.size() >= 4 && missing.isEmpty(),
            "examples: their texts in ScriptArgs::exampleTexts() (src/service/scriptargs.cpp): " + missing.join(" | "));
    }
    const ScriptArgs d = service.describe(QDir(package).filePath("examples/diode_curve.py"));
    QStringList kinds;
    for (const ScriptArgs::Param &p : d.params)
      kinds << p.dest + ":" + QString::number(p.kind);
    check(kinds.contains("psu:" + QString::number(ScriptArgs::Device)) && kinds.contains("meter:" + QString::number(ScriptArgs::Device))
            && kinds.contains("stop:" + QString::number(ScriptArgs::Float)) && !kinds.contains("host:0"),
          "describe: the example's arguments: " + kinds.join(','));
    {
      // without waiting: the same answer later, at once when known
      ScriptService fresh(&scpi);
      fresh.setPackageDir(package);
      const QString example = QDir(package).filePath("examples/diode_curve.py");
      int calls = 0;
      qsizetype params = -1;
      fresh.describeAsync(example, &fresh, [&](const ScriptArgs &a) { ++calls; params = a.params.size(); });
      check(calls == 0, "describeAsync: not at once while unknown");
      check(waitFor([&] { return calls == 1; }, 10000) && params == d.params.size(), "describeAsync: the same arguments later");
      fresh.describeAsync(example, &fresh, [&](const ScriptArgs &) { ++calls; });
      check(calls == 2, "describeAsync: known, answered at once");
    }
    // argparse without the package would run through: not started
    const QString marker = dir.filePath("ran.txt");
    const QString plain = write(dir, "plain.py",
      QString("import argparse\nopen(r'%1', 'w').write('x')\nargparse.ArgumentParser().parse_args()\n").arg(marker).toUtf8());
    check(service.describe(plain).isEmpty() && !QFileInfo::exists(marker), "describe: argparse without qtdmm is not started");
    // with the package: connect() before parse_args ends it, nothing done
    const QString early = write(dir, "early.py",
      QString("import argparse, qtdmm\nwith qtdmm.connect() as qd:\n    open(r'%1', 'w').write('x')\n"
              "argparse.ArgumentParser().parse_args()\n").arg(marker).toUtf8());
    check(service.describe(early).isEmpty() && !QFileInfo::exists(marker), "describe: connect() in the describe run does nothing");
  }

  // QTDMM:SCRipt over SCPI: only approved scripts, only with the setting, not from a script
  {
    QTemporaryDir cfgDir;
    Settings cfg("remote", cfgDir.path());
    ScpiServer scpi;
    ScriptService service(&scpi);
    service.setPackageDir(package);
    const QString project = dir.filePath("rproj");
    service.setContext(&cfg, [project] { return project; });
    scpi.setScriptService(&service);
    const QString own = ScriptLibrary::ownDir(cfg.configDir());
    QDir().mkpath(own);
    const QString hello = write(QDir(own), "hello.py", "import sys\nprint('hi', *sys.argv[1:])\nsys.exit(3)\n");
    const QString slow = write(QDir(own), "slow.py", "import time, qtdmm\nprint('slow')\ntime.sleep(30)\n");
    const QString theirs = write(QDir(ProjectFolder::dirFor(project, ProjectFolder::Scripts)), "theirs.py", "print('x')\n");
    QStringList started;
    QObject::connect(&service, &ScriptService::remoteStarted, [&](ScriptRunner *, const QString &n) { started << n; });
    const ScpiEndpoint ep = scpi.endpoint();
    const auto ask = [&](const QByteArray &line, quintptr client = 31) -> QString
    { return QString::fromUtf8(ep.run(line, client).join()).trimmed(); };
    const auto err = [&]() -> QString { return ask("SYST:ERR?"); };

    check(ask("QTDMM:SCR:CAT?").startsWith("\"theirs\",\"project\",\"hello\",\"own\",\"slow\",\"own\""),
          "scripts: the catalog " + ask("QTDMM:SCR:CAT?"));
    ask("QTDMM:SCR:RUN \"hello\"");
    check(err().startsWith("-203,"), "scripts: refused without the setting");
    scpi.setScriptControl(true);
    scpi.lockRemote();
    ask("QTDMM:SCR:RUN \"hello\"");
    check(err().contains("emergency off"), "scripts: none started after the emergency off");
    scpi.unlockRemote();
    ask("QTDMM:SCR:RUN \"nope\"");
    check(err().startsWith("-224,"), "scripts: an unknown one");
    ask("QTDMM:SCR:RUN \"hello\"");
    check(err().startsWith("-221,"), "scripts: never run here (outputs not decided): refused");
    ScriptLibrary lib(&cfg);
    lib.setMayUseOutputs(hello, false);
    lib.setMayUseOutputs(theirs, false);
    ask("QTDMM:SCR:RUN \"theirs\"");
    check(err().startsWith("-221,"), "scripts: a project's not trusted: refused");
    ask("QTDMM:SCR:RUN \"own/hello\",\"a \"\"b c\"\"\"");   // quotes in a SCPI string: doubled
    check(err().startsWith("0,") && started == QStringList{ "hello" }, "scripts: an approved one starts " + err());
    check(waitFor([&] { return ask("QTDMM:SCR:STAT? \"hello\"") == "IDLE,3"; }, 10000),
          "scripts: STATe? its exit code " + ask("QTDMM:SCR:STAT? \"hello\""));
    check(ask("QTDMM:SCR:OUTP? \"hello\"") == "\"hi a b c\\n\"", "scripts: OUTPut? " + ask("QTDMM:SCR:OUTP? \"hello\""));
    check(ask("QTDMM:SCR:STAT? \"slow\"") == "IDLE", "scripts: never run: IDLE");
    check(ask("QTDMM:SCR:STAT?") == "IDLE,-1" && err().startsWith("0,"), "scripts: STATe? without a name: IDLE,-1");
    lib.setMayUseOutputs(slow, false);
    ask("QTDMM:SCR:RUN \"slow\"");
    check(waitFor([&] { return ask("QTDMM:SCR:OUTP? \"slow\"").contains("slow"); }, 10000)
            && ask("QTDMM:SCR:STAT? \"slow\"") == "RUN", "scripts: running");
    ask("QTDMM:SCR:RUN \"slow\"");
    check(err().startsWith("-221,"), "scripts: not twice at once");
    // a script's own connection (its token) may not start scripts
    const QString token = scpi.addToken(false);
    ask("QTDMM:REM:TOK \"" + token.toUtf8() + "\"", 32);
    ask("QTDMM:SCR:RUN \"hello\"", 32);
    check(ask("SYST:ERR?", 32).startsWith("-203,"), "scripts: not from a script");
    ask("QTDMM:SCR:STOP \"slow\"");
    check(waitFor([&] { return ask("QTDMM:SCR:STAT? \"slow\"").startsWith("IDLE"); }, 5000), "scripts: STOP");

    // started by an alarm (runApproved()): its outputs, but none since the emergency off
    const QString shows = write(QDir(own), "shows.py", "import os, time\nprint(os.environ['QTDMM_TOKEN'], flush=True)\ntime.sleep(30)\n");
    lib.setMayUseOutputs(shows, true);
    SimRelayNode node;
    ScpiDevice relays;
    relays.setName("relays");
    relays.setRelayCard(node.relayCard());
    scpi.addDevice(&relays);
    for (const bool locked : { false, true })
    {
      if (locked)
        scpi.lockRemote();
      QString why;
      check(service.runApproved(service.find("shows"), std::nullopt, &why) == ScriptService::Start::Started, "alarm script: started " + why);
      ScriptRunner *runner = service.runnerOf(shows);
      check(runner && waitFor([&] { return service.lastOutput(shows).contains('\n'); }, 10000), "alarm script: runs");
      const quintptr client = locked ? 34 : 33;
      ask("QTDMM:REM:TOK \"" + service.lastOutput(shows).trimmed().toUtf8() + "\"", client);
      ask("*CLS", client);
      ask("OUTP ON", client);
      const QString error = ask("SYST:ERR?", client);
      check(node.relayCard()->outputOn(0) == !locked && error.startsWith(locked ? "-203," : "0,"),
            QString("alarm script, %1: %2").arg(locked ? "locked: no outputs" : "its outputs", error));
      node.relayCard()->requestOutput(0, false);
      runner->stop();
      check(waitFor([&] { return !service.runnerOf(shows); }, 5000), "alarm script: stopped");
    }
    scpi.unlockRemote();

    // the emergency off over SCPI: ends the scripts, but for the one that sends it
    const QString other = write(QDir(own), "other.py", "import os, time\nprint(os.environ['QTDMM_TOKEN'], flush=True)\ntime.sleep(30)\n");
    lib.setMayUseOutputs(other, true);
    int stopped = 0;
    QObject::connect(&scpi, &ScpiServer::scriptsStopped, [&stopped](int n) { stopped += n; });
    const auto start = [&](const QString &name, const QString &path)
    {
      check(service.runApproved(service.find(name), std::nullopt) == ScriptService::Start::Started
              && waitFor([&] { return service.lastOutput(path).contains('\n'); }, 10000), "all off: " + name + " runs");
      return service.lastOutput(path).trimmed().toUtf8();
    };
    const QByteArray mine = start("shows", shows), theirs2 = start("other", other);
    ask("QTDMM:REM:TOK \"" + mine + "\"", 41);
    ask("QTDMM:REM:TOK \"" + theirs2 + "\"", 42);
    ask("QTDMM:OUTP:ALL:OFF", 41);
    ask("*CLS", 42);
    ask("OUTP ON", 42);
    check(ask("SYST:ERR?", 42).startsWith("-203,") && !node.relayCard()->outputOn(0), "all off: the other script may switch nothing on");
    check(stopped == 1 && waitFor([&] { return !service.runnerOf(other); }, 5000) && service.runnerOf(shows), "all off: it ends, the sender goes on");
    ask("OUTP ON", 41);
    check(node.relayCard()->outputOn(0), "all off: the sender may switch on again");
    ask("QTDMM:OUTP:ALL:OFF", 43);   // a client in the network
    check(stopped == 2 && !node.relayCard()->outputOn(0) && waitFor([&] { return !service.runnerOf(shows); }, 5000), "all off by a client: every script ends");
  }

  if (failed)
    qWarning() << failed << "check(s) failed";
  else
    qInfo() << "all checks passed";
  return failed ? 1 : 0;
}
