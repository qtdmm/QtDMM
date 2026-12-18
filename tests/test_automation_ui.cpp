// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// The editor's tabs: one document per tab, files opened once, a new and
// untouched tab reused, undo per tab.
#include "automation/core/blockregistry.h"
#include "automation/ui/automation.h"
#include "automation/ui/automationwindow.h"

#include <QTabWidget>
#include <QTest>
#include <QUndoGroup>
#include <QUndoStack>

class TestAutomationUi : public QObject
{
  Q_OBJECT
private slots:
  void initTestCase()
  {
    Automation::initResources();
    QVERIFY(Automation::loadBlockSets(m_registry).isEmpty());
  }

  void tabs()
  {
    AutomationWindow w(&m_registry);
    QCOMPARE(w.count(), 1);
    QVERIFY(w.current()->isPristine());

    // the untouched tab takes the first file
    const QString blocks = QFINDTESTDATA("../assets/automation/samples/hello.blocks.json");
    const QString python = QFINDTESTDATA("../tools/qtdmm-py/examples/bode.py");
    QVERIFY(w.openFile(blocks));
    QCOMPARE(w.count(), 1);
    QCOMPARE(w.current()->mode(), AutomationDocument::Mode::Blocks);
    QCOMPARE(w.current()->title(), QStringLiteral("hello.blocks.json"));
    AutomationDocument *first = w.current();

    QVERIFY(w.openFile(python));
    QCOMPARE(w.count(), 2);
    QCOMPARE(w.current()->mode(), AutomationDocument::Mode::Python);

    // open again: its tab, no second one
    QVERIFY(w.openFile(blocks));
    QCOMPARE(w.count(), 2);
    QCOMPARE(w.current(), first);

    auto *tabs = w.findChild<QTabWidget *>();
    QVERIFY(tabs);
    QCOMPARE(tabs->tabText(0), QStringLiteral("hello.blocks.json"));
  }

  void undoPerTab()
  {
    AutomationWindow w(&m_registry);
    QVERIFY(w.openFile(QFINDTESTDATA("../assets/automation/samples/diode_curve.blocks.json")));
    AutomationDocument *a = w.current();
    QVERIFY(w.openFile(QFINDTESTDATA("../assets/automation/samples/hello.blocks.json")));
    AutomationDocument *b = w.current();
    QVERIFY(a != b);
    auto *group = w.findChild<QUndoGroup *>();
    QVERIFY(group);
    QCOMPARE(group->activeStack(), b->undoStack());

    // a change in b: b modified and undoable, a untouched
    b->undoStack()->push(new QUndoCommand("test"));
    QVERIFY(b->isModified());
    QVERIFY(!a->isModified());
    QVERIFY(group->canUndo());
    auto *tabs = w.findChild<QTabWidget *>();
    QCOMPARE(tabs->tabText(tabs->indexOf(b)), QStringLiteral("*hello.blocks.json"));

    tabs->setCurrentWidget(a);
    QCOMPARE(group->activeStack(), a->undoStack());
    QVERIFY(!group->canUndo());
    // the toolbar's undo follows the tab, not just "this is blocks"
    QAction *undo = nullptr;
    for (QAction *act : w.findChildren<QAction *>())
      if (act->shortcut() == QKeySequence::Undo)
        undo = act;
    QVERIFY(undo);
    QVERIFY(!undo->isEnabled());
    tabs->setCurrentWidget(b);
    QVERIFY(undo->isEnabled());
  }

  void convertKeepsName()
  {
    AutomationWindow w(&m_registry);
    QVERIFY(w.openFile(":/automation/samples/hello.blocks.json"));
    QVERIFY(w.current()->fileName().isEmpty());   // a sample has no file
    QVERIFY(w.current()->convertToPython(false));
    QCOMPARE(w.current()->mode(), AutomationDocument::Mode::Python);
    QCOMPARE(w.current()->title(), QStringLiteral("hello.py"));
    QVERIFY(w.current()->isModified());
  }

private:
  BlockRegistry m_registry;
};

QTEST_MAIN(TestAutomationUi)
#include "test_automation_ui.moc"
