// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The script node (qtdmm.node): a Python process computes the node's
// values. Its outputs as the script announces them, a hysteresis with state
// between readings, values in the output's unit, a gap when the script is
// too slow, an error in step() as the node's problem (the script goes on),
// the script ending, restart, stored and read back.
// Without python3 on the machine the test is skipped (exit code 77).

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "core/reading.h"
#include "logic/logicnode.h"
#include "logic/scriptnode.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/noderunner.h"
#include "service/scriptrunner.h"
#include "testutil.h"

namespace
{
// no input, on a clock: 1, 2, 3 ... V
class Counter : public LogicNode
{
public:
  explicit Counter(int periodMs) { setPeriodMs(periodMs); }
  QString type() const override { return "counter"; }
  QList<Output> outputs() const override { return { { "count", "V" } }; }
  Values evaluate(const Context &) override { return { double(++m_n) }; }
  int m_n = 0;
};

QString write(const QDir &dir, const QString &name, const QByteArray &text)
{
  QFile f(dir.filePath(name));
  if (f.open(QIODevice::WriteOnly))
    f.write(text);
  return f.fileName();
}

std::unique_ptr<ScriptNode> nodeFor(const QString &script, const QString &source, int timeoutMs = 2000)
{
  auto node = std::make_unique<ScriptNode>();
  node->setScript(script);
  node->setTimeoutMs(timeoutMs);
  node->setInputs({ ValueRef(0, source) });
  return node;
}
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  if (argc < 2)
  {
    qWarning() << "usage: test_scriptnode <tools/qtdmm-py>";
    return 1;
  }
  if (ScriptRunner::defaultInterpreter().isEmpty())
  {
    qInfo() << "no python3: skipped";
    return 77;
  }
  const QString package = QString::fromLocal8Bit(argv[1]);
  // the script's stderr into the test log: a failing start on a CI runner says why
  ScriptNode::setStarted([](ScriptRunner *r, const QString &) {
    QObject::connect(r, &ScriptRunner::output, [](const QString &text, bool isError) {
      if (isError)
        qInfo().noquote() << "script:" << text.trimmed();
    });
  });
  QTemporaryDir tmp;
  const QDir dir(tmp.path());

  // stored: script, time limit, outputs; created by its type
  {
    ScriptNode n;
    n.setScript("hyst.py");
    n.setTimeoutMs(150);
    n.setOutputs({ { "y1", "W" } });
    std::unique_ptr<LogicNode> back = LogicNode::fromJsonText(n.toJsonText());
    auto *s = dynamic_cast<ScriptNode *>(back.get());
    check(s && s->script() == "hyst.py" && s->timeoutMs() == 150 && s->outputs().size() == 1
            && s->outputs()[0].name == "y1" && s->outputs()[0].unit == "W" && s->takesDevices() && s->deliversLater(),
          "stored and read back as a script node");
  }

  QTemporaryDir cfg;
  DeviceSession session;
  session.setInstanceId("test");
  session.setConfigDir(cfg.path());
  // after the session: its ScriptService sets its own setup, the package
  // next to the program; a test program has none (macOS: none in the build dir)
  ScriptNode::setRunnerSetup([package](ScriptRunner &r, const QString &) { r.setPackageDir(package); return QString(); });
  QString error;
  MeterController *u = session.openNode("u", "Counter", std::make_unique<Counter>(30), &error);
  check(u != nullptr, "the counter: " + error);
  if (!u)
    return 1;

  // a hysteresis: on above 5, off below 3; state kept between readings;
  // the output in mW: the script's 1 W is 1000 mW
  {
    const QString script = write(dir, "hyst.py",
      "import qtdmm.node as node\n"
      "state = {'on': False, 'calls': 0}\n"
      "@node.step\n"
      "def step(v, t):\n"
      "    state['calls'] += 1\n"
      "    print('step', v.v1)\n"
      "    if v.v1 > 5: state['on'] = True\n"
      "    if v.v1 < 3: state['on'] = False\n"
      "    return {'y1': 1.0 if state['on'] else 0.0, 'calls': state['calls']}\n"
      "node.run(outputs={'y1': 'mW', 'calls': ''})\n");
    MeterController *h = session.openNode("h", "Hysteresis", nodeFor(script, "device:u"), &error);
    check(h != nullptr, "the script node opens: " + error);
    if (!h)
      return 1;
    QList<Reading> got;
    QObject::connect(h, &MeterController::reading, [&got](const Reading &r) { got << r; });
    // on a slow runner the start of python takes long and inputs get skipped:
    // wait for the count, not for a time
    const auto lastOf = [&got](int id) { double v = 0; for (const Reading &r : got) if (r.id == id) v = r.value; return v; };
    check(waitFor([&] { return lastOf(0) > 0.5 && lastOf(1) >= 5; }, 30000), "the output goes on above 5");
    auto *node = static_cast<ScriptNode *>(NodeRunner::of(h)->node());
    check(node->outputs().size() == 2 && node->outputs()[0].name == "y1" && node->outputs()[0].unit == "mW",
          "the outputs as the script announced them");
    double y1 = 0;
    double calls = 0;
    for (const Reading &r : got)
    {
      if (r.id == 0)
        y1 = r.value;
      if (r.id == 1)
        calls = r.value;
    }
    check(qAbs(y1 - 1.0) < 1e-9, QString("1 W from the script is 1000 mW, 1 W as the reading's base value: %1").arg(y1));
    check(calls >= 5, QString("its state stays between the calls: %1").arg(calls));
    QString callsText;
    for (const Reading &r : got)
      if (r.id == 1)
        callsText = r.text;
    check(!callsText.isEmpty() && !callsText.contains('.'), "a whole number without a unit: shown as it is (R3-2): " + callsText);
    check(node->problem().isEmpty() && node->isAlive() && node->checked("alive"), "no problem, the LED lit: " + node->problem());
    session.close("h");
  }

  // too slow: a gap and the time limit as the problem; it goes on
  {
    const QString script = write(dir, "slow.py",
      "import time, qtdmm.node as node\n"
      "@node.step\n"
      "def step(v, t):\n"
      "    time.sleep(0.5)\n"
      "    return {'y1': 1}\n"
      "node.run(outputs={'y1': 'V'})\n");
    MeterController *s = session.openNode("s", "Slow", nodeFor(script, "device:u", 100), &error);
    check(s != nullptr, "the slow node opens: " + error);
    auto *node = s ? static_cast<ScriptNode *>(NodeRunner::of(s)->node()) : nullptr;
    check(node && waitFor([&] { return node->problem().contains("100 ms"); }, 30000), "too slow: the time limit as its problem");
    session.close("s");
  }

  // an error in step(): the problem, the script goes on; it ending: said too; restart
  {
    const QString script = write(dir, "fail.py",
      "import sys, qtdmm.node as node\n"
      "n = [0]\n"
      "@node.step\n"
      "def step(v, t):\n"
      "    n[0] += 1\n"
      "    if n[0] == 8: sys.exit(3)\n"
      "    if n[0] >= 2: raise ValueError('two')\n"
      "    return {'y1': n[0]}\n"
      "node.run(outputs={'y1': 'V'})\n");
    MeterController *f = session.openNode("f", "Fail", nodeFor(script, "device:u"), &error);
    check(f != nullptr, "the failing node opens: " + error);
    auto *node = f ? static_cast<ScriptNode *>(NodeRunner::of(f)->node()) : nullptr;
    if (!node)
      return 1;
    QStringList seen;   // the problems one after the other: a step() error lasts only until the exit
    const auto saw = [&](const QString &text) {
      return waitFor([&] {
        if (seen.isEmpty() || seen.last() != node->problem())
          seen << node->problem();
        return !seen.filter(text).isEmpty();
      }, 30000);
    };
    check(saw("ValueError: two"), "an error in step(): its problem: " + seen.join(" | "));
    check(saw("exit code 3") && !node->isAlive(),
          "the script ended: said, the LED off: " + node->problem());
    node->press("restart");
    check(waitFor([&] { return node->isAlive(); }, 30000), "restart: it runs again");
    session.close("f");
  }

  // no script there: the problem says so
  {
    MeterController *m = session.openNode("m", "Missing", nodeFor(dir.filePath("nope.py"), "device:u"), &error);
    auto *node = m ? static_cast<ScriptNode *>(NodeRunner::of(m)->node()) : nullptr;
    check(node && node->problem().contains("nope.py"), "a script that is not there: " + (node ? node->problem() : error));
    // said on the device too, not "waiting for data" (R3-1)
    check(m && waitFor([&] { return m->errorString().contains("nope.py"); }, 10000), "its problem on the device: " + (m ? m->errorString() : QString()));
    check(m && m->errorBrief() == "Script missing", "on the display in a few words (R4-1): " + (m ? m->errorBrief() : QString()));
  }
  return failed ? 1 : 0;
}
