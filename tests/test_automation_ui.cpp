// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// The editor's tabs: one document per tab, files opened once, a new and
// untouched tab reused, undo per tab.
#include "automation/core/blockregistry.h"
#include "automation/ui/automation.h"
#include "automation/ui/automationwindow.h"

#include "automation/core/blockmodel.h"
#include "automation/ui/blockitem.h"
#include "automation/ui/findbar.h"
#include "automation/ui/workspaceview.h"
#include "automation/ui/codeedit.h"

#include <QCompleter>
#include <QLineEdit>
#include <QTabWidget>
#include <QToolTip>
#include <QToolButton>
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
    if (!undo)
      QFAIL("no undo action");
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

  // the Python of a block tab: its button "Edit as Python"; a Python tab:
  // QtDMM's CodeEdit and the find bar, which a block tab hides
  void pythonTab()
  {
    AutomationWindow w(&m_registry);
    w.show();
    QVERIFY(w.openFile(":/automation/samples/hello.blocks.json"));
    AutomationDocument *blocks = w.current();
    auto *editAsPython = blocks->findChild<QToolButton *>("editAsPython");
    QVERIFY(editAsPython);
    QVERIFY(editAsPython->isVisibleTo(&w));

    QVERIFY(w.openFile(QFINDTESTDATA("../tools/qtdmm-py/examples/bode.py")));
    AutomationDocument *python = w.current();
    QVERIFY(python->pythonEdit()->isVisibleTo(&w));
    QVERIFY(python->pythonEdit()->toPlainText().contains("import qtdmm"));

    QAction *find = nullptr;
    for (QAction *a : w.findChildren<QAction *>())
      if (a->shortcut() == QKeySequence::Find)
        find = a;
    if (!find)
      QFAIL("no find action");
    QVERIFY(find->isEnabled());
    find->trigger();
    auto *bar = w.findChild<FindBar *>();
    QVERIFY(bar && bar->isVisible());

    auto *tabs = w.findChild<QTabWidget *>();
    tabs->setCurrentWidget(blocks);
    QVERIFY(!find->isEnabled());
    QVERIFY(bar->isHidden());
  }

  void pythonZoom()
  {
    AutomationWindow w(&m_registry);
    QVERIFY(w.openFile(QFINDTESTDATA("../tools/qtdmm-py/examples/bode.py")));
    CodeEdit *edit = w.current()->pythonEdit();
    const qreal before = edit->font().pointSizeF();
    w.current()->zoomBy(1.2);
    QVERIFY(edit->font().pointSizeF() > before);
    w.current()->zoomBy(0);
    QCOMPARE(edit->font().pointSizeF(), before);
  }

  // a field with "suggest": a click offers the host's names, a pick sets it
  // a traceback's block: selected and in view; an id that is not there: false
  void showBlock()
  {
    AutomationWindow w(&m_registry);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.openFile(":/automation/samples/hello.blocks.json"));
    WorkspaceView *view = w.current()->workspace();
    const QVector<Block *> blocks = view->model()->blocks();
    QVERIFY(blocks.size() > 2);
    Block *target = blocks.last();
    QVERIFY(view->showBlock(target->id));
    QVERIFY(view->itemFor(target)->isSelected());
    QVERIFY(!view->itemFor(blocks.first())->isSelected());
    QVERIFY(!view->showBlock(0));
    QVERIFY(!view->showBlock(99999));
  }

  // the round buttons above the trash: zoom out, in, back to 100 %
  void zoomButtons()
  {
    AutomationWindow w(&m_registry);
    w.resize(900, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    WorkspaceView *view = w.current()->workspace();
    const QRect v = view->viewport()->rect();
    // bottom up from the trash (44 + 18 from the corner): out, in, reset
    const int x = v.right() - 18 - 22;
    const auto at = [&](int button) { return QPoint(x, v.bottom() - 18 - 44 - 16 - button * 40 - 16); };
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, at(1));
    QVERIFY(view->transform().m11() > 1.1);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, at(2));
    QCOMPARE(view->transform().m11(), 1.0);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, at(0));
    QVERIFY(view->transform().m11() < 0.9);
  }

  // a block dragged onto the trash is deleted (undoable)
  void dragToTrash()
  {
    AutomationWindow w(&m_registry);
    w.resize(900, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    AutomationDocument *doc = w.current();
    WorkspaceView *view = doc->workspace();
    Block *block = view->model()->create("text_print", QPointF(40, 40));
    QApplication::processEvents();
    BlockItem *item = view->itemFor(block);
    QVERIFY(item);
    const QPoint from = view->mapFromScene(item->mapToScene(QPointF(6, 6)));
    const QRect v = view->viewport()->rect();
    const QPoint to(v.right() - 18 - 22, v.bottom() - 18 - 22);
    const auto send = [&](QEvent::Type type, QPoint pos, Qt::MouseButtons buttons)
    {
      QMouseEvent e(type, pos, view->viewport()->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
      QApplication::sendEvent(view->viewport(), &e);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= 10; ++i)
      send(QEvent::MouseMove, from + (to - from) * i / 10, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, to, Qt::NoButton);
    QApplication::processEvents();
    QVERIFY(!view->model()->blocks().contains(block));
    QVERIFY(doc->undoStack()->canUndo());
    // a click on the trash deletes nothing, it says what the trash is for
    const int count = int(view->model()->blocks().size());
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, to);
    QCOMPARE(int(view->model()->blocks().size()), count);
    QTRY_VERIFY(QToolTip::isVisible());
    QCOMPARE(QToolTip::text(), WorkspaceView::trashTip());
  }

  void suggestedNames()
  {
    AutomationWindow w(&m_registry);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    AutomationDocument *doc = w.current();
    QStringList asked;
    doc->setSuggestions([&](const QString &kind)
    {
      asked << kind;
      return kind == "device" ? QStringList{ "SPM6103", "UT61E" } : QStringList();
    });
    WorkspaceView *view = doc->workspace();
    Block *block = view->model()->create("qtdmm_device", QPointF(40, 40));
    QApplication::processEvents();
    BlockItem *item = view->itemFor(block);
    QVERIFY(item);
    QRectF field;
    for (const auto &part : item->parts())
      if (part.element && part.element->name == "NAME")
        field = part.rect;
    QVERIFY(!field.isEmpty());
    const QPoint at = view->mapFromScene(item->mapToScene(field.center()));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, at);
    QTRY_COMPARE(asked, QStringList{ "device" });
    auto *edit = view->viewport()->findChild<QLineEdit *>();
    QVERIFY(edit && edit->completer());
    QCOMPARE(edit->completer()->model()->rowCount(), 2);
    emit edit->completer()->activated(QStringLiteral("SPM6103"));
    QTRY_COMPARE(block->field("NAME"), QStringLiteral("SPM6103"));
  }

private:
  BlockRegistry m_registry;
};

QTEST_MAIN(TestAutomationUi)
#include "test_automation_ui.moc"
