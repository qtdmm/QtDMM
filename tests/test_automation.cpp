// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "automation/core/blockdefinition.h"
#include "automation/core/blockmodel.h"
#include "automation/core/blockregistry.h"
#include "automation/core/pythongenerator.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTest>

class TestAutomation : public QObject
{
  Q_OBJECT

private:
  BlockRegistry m_registry;

  QJsonObject sample(const QString &name)
  {
    QFile f(":/automation/samples/" + name);
    if (!f.open(QIODevice::ReadOnly))
      return {};
    return QJsonDocument::fromJson(f.readAll()).object();
  }

  // python3 -c ast.parse: the generated code is valid Python (skipped without python3)
  void checkSyntax(const QString &code)
  {
    const QString python = QStandardPaths::findExecutable("python3");
    if (python.isEmpty())
      return;
    QProcess p;
    p.start(python, {"-I", "-c", "import ast,sys; ast.parse(sys.stdin.read())"});
    p.write(code.toUtf8());
    p.closeWriteChannel();
    QVERIFY(p.waitForFinished(10000));
    QVERIFY2(p.exitCode() == 0, qPrintable(QString::fromUtf8(p.readAllStandardError()) + "\n" + code));
  }

private slots:
  void initTestCase()
  {
    QString error;
    QVERIFY2(m_registry.load(":/automation/blocks/standard.json", &error), qPrintable(error));
    QVERIFY2(m_registry.load(":/automation/blocks/qtdmm.json", &error), qPrintable(error));
  }

  // the fields a host fills with names: devices, alarms
  void suggestions()
  {
    QCOMPARE(m_registry.find("qtdmm_device")->element("NAME")->suggest, QStringLiteral("device"));
    QCOMPARE(m_registry.find("qtdmm_set_alarm")->element("NAME")->suggest, QStringLiteral("alarm"));
    QVERIFY(m_registry.find("qtdmm_device")->element("CHANNEL")->suggest.isEmpty());
  }

  // every {NAME} in a template is a field or input of the block, and the other way round
  void templatesMatchElements()
  {
    static const QRegularExpression re("\\{([A-Z_0-9]+)\\}");
    for (const QString &c : m_registry.categories())
      for (const QString &t : m_registry.types(c))
      {
        const BlockDefinition *d = m_registry.find(t);
        QSet<QString> used;
        for (auto it = re.globalMatch(d->python); it.hasNext();)
        {
          const QString name = it.next().captured(1);
          used << name;
          QVERIFY2(d->element(name) || name == "GLOBALS", qPrintable(t + ": unknown " + name));   // GLOBALS: the generator's own
        }
        for (const auto &row : d->rows)
          for (const auto &e : row)
            if (e.kind != BlockElement::Label)
              QVERIFY2(used.contains(e.name), qPrintable(t + ": unused " + e.name));
      }
  }

  // every block alone in a "when run" stack gives valid Python
  void everyBlockAloneIsValid()
  {
    for (const QString &c : m_registry.categories())
      for (const QString &t : m_registry.types(c))
      {
        BlockModel m(&m_registry);
        Block *start = m.create("program_start");
        Block *b = m.create(t);
        if (b->def->shape == BlockDefinition::Value)
        {
          Block *print = m.create("text_print");
          QVERIFY(m.connectInput(print, "TEXT", b));
          b = print;
        }
        if (b->def->shape == BlockDefinition::Statement)
          QVERIFY(m.connectNext(start, b));
        checkSyntax(PythonGenerator().generate(m));
      }
  }

  void hello()
  {
    BlockModel m(&m_registry);
    QString error;
    QVERIFY2(m.fromJson(sample("hello.blocks.json"), &error), qPrintable(error));
    const QString code = PythonGenerator().generate(m);
    QCOMPARE(code,
             "print(\"Hello, world!\")\n"
             "answer = 42\n"
             "for i in range(int(1), int(3) + 1):\n"
             "    if i > 1:\n"
             "        print(i * answer)\n"
             "    else:\n"
             "        print(\"first round\")\n");
    checkSyntax(code);
  }

  void diodeCurve()
  {
    BlockModel m(&m_registry);
    QString error;
    QVERIFY2(m.fromJson(sample("diode_curve.blocks.json"), &error), qPrintable(error));
    const QString code = PythonGenerator().generate(m);
    QCOMPARE(code,
             "import qtdmm\n"
             "\n"
             "with qtdmm.connect() as qd:\n"
             "    psu = qd.device(\"SPM6103\").channel(1)\n"
             "    dmm = qd.device(\"UT61E\").channel(1)\n"
             "    table = qd.results([\"U[V]\", \"I[A]\"], name=\"1N4148\")\n"
             "    psu.current = 0.05\n"
             "    try:\n"
             "        psu.output = True\n"
             "        for u in qtdmm.sweep(0, 0.8, 41, log=False):\n"
             "            psu.voltage = u\n"
             "            table.add(u, dmm.wait_stable(0.0005, 1))\n"
             "    finally:\n"
             "        psu.output = False\n");
    checkSyntax(code);
  }

  // every line of the code names the block it came from: imports and blank
  // lines none, an empty body's "pass" its own block
  void lineBlocks()
  {
    for (const char *name : { "hello.blocks.json", "diode_curve.blocks.json", "meter_log.blocks.json" })
    {
      BlockModel m(&m_registry);
      QString error;
      QVERIFY2(m.fromJson(sample(name), &error), qPrintable(error));
      PythonGenerator gen;
      const QStringList lines = gen.generate(m).split('\n');
      const QVector<int> ids = gen.lineBlocks();
      QCOMPARE(ids.size(), lines.size() - 1);   // the code ends with a newline
      QSet<int> known;
      for (const Block *b : m.blocks())
        known << b->id;
      for (int i = 0; i < ids.size(); ++i)
      {
        const bool code = !lines[i].isEmpty() && !lines[i].startsWith("import ");
        QVERIFY2(code ? known.contains(ids[i]) : ids[i] == 0, qPrintable(QString("%1 line %2: %3").arg(name).arg(i + 1).arg(lines[i])));
      }
    }
    // hello: the print in the else branch is the second print block
    BlockModel m(&m_registry);
    QVERIFY(m.fromJson(sample("hello.blocks.json")));
    PythonGenerator gen;
    gen.generate(m);
    const QVector<int> ids = gen.lineBlocks();
    QCOMPARE(ids.size(), 7);
    QVERIFY(ids[2] != ids[0] && ids[3] != ids[2]);   // for, if: blocks of their own
    QCOMPARE(ids[3], ids[5]);   // if ... else: one block
    QVERIFY(ids[4] != ids[6]);
    // an empty body: "pass" belongs to its block
    BlockModel empty(&m_registry);
    Block *loop = empty.create("controls_repeat", QPointF(0, 0));
    QVERIFY(loop);
    PythonGenerator gen2;
    QVERIFY(gen2.generate(empty).contains("pass"));
    QVERIFY(!gen2.lineBlocks().isEmpty());
    for (int id : gen2.lineBlocks())
      QCOMPARE(id, loop->id);
  }

  // the form block: argparse before connect(), and QtDMM's describe run sees the arguments
  void form()
  {
    BlockModel m(&m_registry);
    QString error;
    QVERIFY2(m.fromJson(sample("meter_log.blocks.json"), &error), qPrintable(error));
    const QString code = PythonGenerator().generate(m);
    QCOMPARE(code,
             "import argparse\n"
             "import qtdmm\n"
             "import time\n"
             "\n"
             "p = argparse.ArgumentParser(description=\"Log a meter into the results table\")\n"
             "qtdmm.add_device(p, \"--meter\", kind=\"meter\", label=\"Meter\", required=True)\n"
             "qtdmm.add_option(p, \"--count\", label=\"Readings\", type=int, default=10)\n"
             "qtdmm.add_option(p, \"--interval\", label=\"Interval [s]\", type=float, default=1)\n"
             "args = p.parse_args()\n"
             "with qtdmm.connect() as qd:\n"
             "    dmm = qd.device(args.meter).channel(1)\n"
             "    table = qd.results([\"n\", \"value\"], name=\"Meter log\")\n"
             "    for i in range(int(1), int(args.count) + 1):\n"
             "        table.add(i, dmm.read(avg=1))\n"
             "        time.sleep(args.interval)\n");
    checkSyntax(code);

    // QTDMM_PY: the qtdmm package directory (tools/qtdmm-py); without it this part is skipped
    const QString pkg = qEnvironmentVariable("QTDMM_PY");
    const QString python = QStandardPaths::findExecutable("python3");
    if (pkg.isEmpty() || python.isEmpty())
      QSKIP("QTDMM_PY not set");
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("QTDMM_DESCRIBE", "1");
    env.insert("PYTHONPATH", pkg);
    p.setProcessEnvironment(env);
    p.start(python, {"-c", code});
    QVERIFY(p.waitForFinished(10000));
    const QString out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    QVERIFY2(out.startsWith("QTDMM-ARGS:"), qPrintable(out + QString::fromUtf8(p.readAllStandardError())));
    const QJsonObject form = QJsonDocument::fromJson(out.mid(11).toUtf8()).object();
    const QJsonArray args = form.value("arguments").toArray();
    QCOMPARE(args.size(), 3);
    QCOMPARE(args.at(0).toObject().value("kind").toString(), QString("device"));
    QCOMPARE(args.at(0).toObject().value("device").toString(), QString("meter"));
    QCOMPARE(args.at(1).toObject().value("kind").toString(), QString("int"));
    QCOMPARE(args.at(2).toObject().value("label").toString(), QString("Interval [s]"));
  }

  // the start block "when an alarm raises": a script QtDMM starts as an
  // alarm's action reads the alarm from its environment
  void alarmStart()
  {
    BlockModel m(&m_registry);
    QString error;
    QVERIFY2(m.fromJson(sample("alarm_cutoff.blocks.json"), &error), qPrintable(error));
    const QString code = PythonGenerator().generate(m);
    QCOMPARE(code,
             "import os\n"
             "import qtdmm\n"
             "\n"
             "if os.environ.get(\"QTDMM_ALARM_STATE\") == \"raised\":\n"
             "    print(str(os.environ.get(\"QTDMM_ALARM\", \"\")) + str(float(os.environ.get(\"QTDMM_ALARM_VALUE\") or \"nan\")))\n"
             "    with qtdmm.connect() as qd:\n"
             "        qd.device(\"PSU\").channel(1).output = False\n");
    checkSyntax(code);

    // when the alarm clears the body is skipped: no output, no connection
    // (never to a QtDMM that runs here)
    const QString pkg = qEnvironmentVariable("QTDMM_PY");
    const QString python = QStandardPaths::findExecutable("python3");
    if (pkg.isEmpty() || python.isEmpty())
      QSKIP("QTDMM_PY not set");
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONPATH", pkg);
    env.insert("QTDMM_ALARM", "hot");
    env.insert("QTDMM_ALARM_STATE", "cleared");
    p.setProcessEnvironment(env);
    p.start(python, {"-c", code});
    QVERIFY(p.waitForFinished(10000));
    QVERIFY2(p.exitCode() == 0, qPrintable(QString::fromUtf8(p.readAllStandardError())));
    QCOMPARE(p.readAllStandardOutput(), QByteArray());
  }

  // the start block "logic node": a script for a script node; the
  // variables are globals of its step, so they last from one reading to the next
  void nodeStart()
  {
    BlockModel m(&m_registry);
    QString error;
    QVERIFY2(m.fromJson(sample("node_count.blocks.json"), &error), qPrintable(error));
    const QString code = PythonGenerator().generate(m);
    QCOMPARE(code,
             "import qtdmm.node as node\n"
             "\n"
             "_outputs = {}\n"
             "_outputs[\"count\"] = \"\"\n"
             "count = 0\n"
             "@node.step\n"
             "def _step(_v, _t):\n"
             "    global count\n"
             "    _y = {}\n"
             "    if _v.value(1, 1) > 5:\n"
             "        count += 1\n"
             "    _y[\"count\"] = count\n"
             "    return _y\n"
             "node.run(outputs=_outputs)\n");
    checkSyntax(code);

    // run as a script node runs it: one line in, one answer out
    const QString pkg = qEnvironmentVariable("QTDMM_PY");
    const QString python = QStandardPaths::findExecutable("python3");
    if (pkg.isEmpty() || python.isEmpty())
      QSKIP("QTDMM_PY not set");
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONPATH", pkg);
    env.insert("QTDMM_NODE", "1");
    p.setProcessEnvironment(env);
    p.start(python, {"-c", code});
    p.write("{\"seq\": 1, \"t\": 0, \"v\": {\"v1\": 6}}\n{\"seq\": 2, \"t\": 1, \"v\": {\"v1\": 7}}\n"
            "{\"seq\": 3, \"t\": 2, \"v\": {\"v1\": 1}}\n");
    p.closeWriteChannel();
    QVERIFY(p.waitForFinished(10000));
    QVERIFY2(p.exitCode() == 0, qPrintable(QString::fromUtf8(p.readAllStandardError())));
    const QList<QByteArray> lines = p.readAllStandardOutput().trimmed().split('\n');
    QCOMPARE(lines.size(), 4);
    QCOMPARE(QJsonDocument::fromJson(lines[0]).object()["outputs"].toArray().at(0).toArray().at(0).toString(), QString("count"));
    QCOMPARE(QJsonDocument::fromJson(lines[3]).object()["y"].toObject()["count"].toDouble(), 2.0);
  }

  // the form's parameter names: declared by the parameter blocks, picked by the getters
  void parameterNames()
  {
    BlockModel m(&m_registry);
    QVERIFY(m.fromJson(sample("meter_log.blocks.json")));
    QCOMPARE(m.declaredNames("parameter"), QStringList({"meter", "count", "interval"}));
    m.renameReferences("parameter", "count", "readings");
    const QString code = PythonGenerator().generate(m);
    QVERIFY(code.contains("int(args.readings)"));
    QVERIFY(code.contains("time.sleep(args.interval)"));
  }

  void roundTrip()
  {
    BlockModel a(&m_registry), b(&m_registry);
    QVERIFY(a.fromJson(sample("diode_curve.blocks.json")));
    const QJsonObject json = a.toJson();
    QVERIFY(b.fromJson(json));
    QCOMPARE(b.toJson(), json);
    QCOMPARE(PythonGenerator().generate(b), PythonGenerator().generate(a));
  }

  // nested operators keep their grouping: (a + b) * c, not a + b * c
  void precedence()
  {
    BlockModel m(&m_registry);
    Block *print = m.create("text_print");
    Block *mul = m.create("math_arithmetic");
    m.setField(mul, "OP", "*");
    Block *add = m.create("math_arithmetic");
    Block *cmp = m.create("logic_compare");
    QVERIFY(m.connectInput(mul, "A", add));
    QVERIFY(m.connectInput(cmp, "A", mul));
    QVERIFY(m.connectInput(print, "TEXT", cmp));
    QCOMPARE(PythonGenerator().generate(m), QString("print(((0 + 0) * 0) == 0)\n"));
  }

  // R31-03: a dropdown takes only its own values, a number field no inf
  // or nan (R31 N1); a foreign .blocks file brings no code
  void foreignFields()
  {
    BlockModel m(&m_registry);
    Block *print = m.create("text_print");
    Block *num = m.create("math_number");
    m.setField(num, "NUM", "inf");
    QVERIFY(m.connectInput(print, "TEXT", num));
    Block *mul = m.create("math_arithmetic");
    m.setField(mul, "OP", "+ __import__('os').system('x') +");
    Block *print2 = m.create("text_print");
    QVERIFY(m.connectInput(print2, "TEXT", mul));
    const QString code = PythonGenerator().generate(m);
    QVERIFY2(!code.contains("inf") && !code.contains("import"), qPrintable(code));
    QVERIFY2(code.contains("print(0)") && code.contains("print(0 + 0)"), qPrintable(code));
    m.setField(num, "NUM", "nan");
    QVERIFY(!PythonGenerator().generate(m).contains("nan"));
  }

  // R31 N4: a dropdown value not its own keeps the default when loaded
  void foreignDropdownLoaded()
  {
    BlockModel m(&m_registry);
    const QByteArray json = R"({"format": 1, "blocks": [{"type": "controls_break", "x": 0, "y": 0, "fields": {"FLOW": "pass\nimport os"}}]})";
    QVERIFY(m.fromJson(QJsonDocument::fromJson(json).object()));
    QCOMPARE(m.toJson().value("blocks").toArray().at(0).toObject().value("fields").toObject().value("FLOW").toString(), QString("break"));
  }

  void typeCheck()
  {
    BlockModel m(&m_registry);
    Block *iff = m.create("controls_if");
    Block *num = m.create("math_number");
    Block *cmp = m.create("logic_compare");
    QVERIFY(!m.connectInput(iff, "COND", num));   // Number into a Boolean input
    QVERIFY(m.connectInput(iff, "COND", cmp));
    Block *read = m.create("qtdmm_read");
    QVERIFY(!m.connectInput(read, "DEV", m.create("text")));
    QVERIFY(m.connectInput(read, "DEV", m.create("qtdmm_device")));
  }

  // a block cannot go into its own subtree
  void noCycles()
  {
    BlockModel m(&m_registry);
    Block *outer = m.create("controls_while");
    Block *inner = m.create("controls_while");
    QVERIFY(m.connectStatement(outer, "DO", inner));
    m.detach(outer, {});
    QVERIFY(!m.connectStatement(inner, "DO", outer));
    QVERIFY(!m.connectNext(inner, outer));
  }

  // inserting into a stack keeps the blocks that were there
  void insertKeepsChain()
  {
    BlockModel m(&m_registry);
    Block *a = m.create("procedures_call");
    Block *b = m.create("procedures_call");
    Block *c = m.create("procedures_call");
    QVERIFY(m.connectNext(a, c));
    QVERIFY(m.connectNext(a, b));
    QCOMPARE(a->next, b);
    QCOMPARE(b->next, c);
    QCOMPARE(m.roots().size(), 1);
  }

  void identifiersAndText()
  {
    QVERIFY(PythonGenerator::isIdentifier("u_1"));
    QVERIFY(!PythonGenerator::isIdentifier("1u"));
    QVERIFY(!PythonGenerator::isIdentifier("my var"));
    QVERIFY(!PythonGenerator::isIdentifier("for"));
    QCOMPARE(PythonGenerator::quote("a\"b\\c\nd"), QString("\"a\\\"b\\\\c\\nd\""));

    BlockModel m(&m_registry);
    Block *set = m.create("variables_set");
    m.setField(set, "VAR", "not valid");   // the editor refuses it; the generator falls back
    QCOMPARE(PythonGenerator().generate(m), QString("x = None\n"));
  }

  void variables()
  {
    BlockModel m(&m_registry);
    QVERIFY(m.fromJson(sample("hello.blocks.json")));
    QCOMPARE(m.variables(), QStringList({"answer", "i"}));
    m.renameVariable("answer", "result");
    QCOMPARE(m.variables(), QStringList({"i", "result"}));
    const QString code = PythonGenerator().generate(m);
    QVERIFY(code.contains("result = 42\n"));
    QVERIFY(code.contains("print(i * result)\n"));
    QVERIFY(!code.contains("answer"));
  }

  // as in Blockly: a declared variable stays without users; deleting it takes its blocks
  void variablesLiveInTheModel()
  {
    BlockModel m(&m_registry);
    Block *set = m.create("variables_set");
    m.setField(set, "VAR", "speed");
    m.adoptUsedVariables();
    QVERIFY(m.addVariable("unused"));
    QVERIFY(!m.addVariable("unused"));
    QVERIFY(!m.addVariable("not valid"));
    m.remove(set);
    QCOMPARE(m.variables(), QStringList({"speed", "unused"}));

    BlockModel copy(&m_registry);
    QVERIFY(copy.fromJson(m.toJson()));
    QCOMPARE(copy.variables(), QStringList({"speed", "unused"}));

    Block *start = m.create("program_start");
    Block *a = m.create("variables_set");
    Block *b = m.create("text_print");
    Block *get = m.create("variables_get");
    m.setField(a, "VAR", "speed");
    m.setField(get, "VAR", "speed");
    QVERIFY(m.connectNext(start, a));
    QVERIFY(m.connectNext(a, b));
    QVERIFY(m.connectInput(b, "TEXT", get));
    QCOMPARE(m.variableUses("speed"), 2);
    m.deleteVariable("speed");
    QCOMPARE(m.variables(), QStringList({"unused"}));
    QCOMPARE(start->next, b);   // the print below the deleted block moved up
    QVERIFY(!b->inputs.value("TEXT"));
  }

  void unknownTypeIsReported()
  {
    BlockModel m(&m_registry);
    QString error;
    const QJsonObject doc{{"format", 1}, {"blocks", QJsonArray{QJsonObject{{"type", "no_such_block"}}}}};
    QVERIFY(!m.fromJson(doc, &error));
    QVERIFY(error.contains("no_such_block"));
    QVERIFY(m.isEmpty());
  }
};

QTEST_GUILESS_MAIN(TestAutomation)
#include "test_automation.moc"
