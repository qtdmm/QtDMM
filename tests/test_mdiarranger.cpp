// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for MdiArranger: the automatic layout ("Displays on top") and the
// title bars on a real QMdiArea (offscreen).
#include <QApplication>
#include <QDialog>
#include <QDebug>
#include <QLabel>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QScrollBar>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QToolButton>
#include <QVBoxLayout>
#include <QTest>

#include "ui/mdiarranger.h"
#include "testutil.h"

using R = MdiArranger::Role;

// no two rects overlap, all lie inside the area
static void checkTiling(const QRect &area, const QList<QRect> &rects, const QString &name)
{
  for (int i = 0; i < rects.size(); ++i)
  {
    check(area.contains(rects[i]), QString("%1: rect %2 inside the area").arg(name).arg(i));
    check(rects[i].width() > 50 && rects[i].height() > 50, QString("%1: rect %2 not degenerate").arg(name).arg(i));
    for (int j = i + 1; j < rects.size(); ++j)
      check(!rects[i].intersects(rects[j]), QString("%1: rects %2 and %3 do not overlap").arg(name).arg(i).arg(j));
  }
}

static void testLayout()
{
  const QRect area(0, 0, 1200, 700);

  // the full set: instruments on top, graph below, table on the right
  {
    const QList<QRect> r = MdiArranger::layout(area, { R::Instrument, R::Instrument, R::Graph, R::Table }, 22);
    checkTiling(area, r, "full");
    check(r[0].top() == r[1].top() && r[0].height() == r[1].height(), "full: instruments in one row");
    check(r[0].right() < r[1].left(), "full: first instrument on the left");
    check(r[0].bottom() < r[2].top() && r[1].bottom() < r[3].top(), "full: instruments above graph and table");
    check(r[0].height() <= area.height() * 0.45 + 1, "full: instrument strip at most 45 % high");
    check(r[3].left() > r[2].right() && r[3].width() >= 260, "full: table in a column right of the graph");
    check(r[2].width() > r[3].width(), "full: the graph is the wider one");
  }
  // only a graph: all of it
  {
    const QList<QRect> r = MdiArranger::layout(area, { R::Graph }, 22);
    check(r[0] == area.adjusted(6, 6, -6, -6), "graph alone fills the area");
  }
  // only instruments: the whole height
  {
    const QList<QRect> r = MdiArranger::layout(area, { R::Instrument, R::Instrument }, 22);
    checkTiling(area, r, "instruments");
    check(r[0].height() > area.height() * 0.9, "instruments alone take the whole height");
  }
  // a narrow, tall area: two instruments go into two rows
  {
    const QRect tall(0, 0, 500, 1200);
    const QList<QRect> r = MdiArranger::layout(tall, { R::Instrument, R::Instrument }, 22);
    checkTiling(tall, r, "tall");
    check(r[0].bottom() < r[1].top(), "tall: instruments on top of each other");
  }
  // instrument and table, no graph: the table takes the rest
  {
    const QList<QRect> r = MdiArranger::layout(area, { R::Instrument, R::Table }, 22);
    checkTiling(area, r, "no graph");
    check(r[1].width() == area.width() - 12, "no graph: table full width");
  }
  // a narrow area, instruments on the left: the graph keeps its minimum
  // (its row of buttons), the instruments and the table give way
  {
    const QRect narrow(0, 0, 640, 600);
    QList<QRect> r = MdiArranger::layout(narrow, { R::Instrument, R::Instrument, R::Graph }, 22, 260, true, {}, 450);
    checkTiling(narrow, r, "narrow left");
    check(r[2].width() >= 450, QString("narrow left: graph %1 wide, at least 450").arg(r[2].width()));
    r = MdiArranger::layout(QRect(0, 0, 900, 600), { R::Graph, R::Table }, 22, 260, false, {}, 600);
    check(r[0].width() >= 600 && r[1].width() >= 120, QString("graph and table: graph %1, table %2").arg(r[0].width()).arg(r[1].width()));
    r = MdiArranger::layout(narrow, { R::Instrument, R::Instrument, R::Graph }, 22, 260, true);
    check(r[2].width() < 450, "without a minimum: as before");
  }
}

static void testWindows()
{
  QMdiArea area;
  area.resize(1000, 700);
  MdiArranger arranger(&area);
  QList<QMdiSubWindow *> wins;
  for (const char *name : { "a", "b", "g" })
  {
    QMdiSubWindow *w = area.addSubWindow(new QLabel(name));
    w->setObjectName(name);
    wins << w;
  }
  arranger.addWindow(wins[0], R::Instrument);
  arranger.addWindow(wins[1], R::Instrument);
  arranger.addWindow(wins[2], R::Graph);
  area.show();
  QTest::qWait(50);

  check(arranger.titleBarsHidden(), "title bars hidden in the automatic mode");
  check(MdiArranger::titleBarHidden(wins[0]), "window a has no title bar");
  check(wins[0]->geometry().right() < wins[1]->geometry().left(), "a left of b");
  check(wins[0]->geometry().bottom() < wins[2]->geometry().top(), "instruments above the graph");

  wins[1]->hide();
  QTest::qWait(50);
  check(wins[0]->geometry().width() > 800, "with b hidden a takes the whole strip");

  arranger.setMode(MdiArranger::Free);
  check(!arranger.titleBarsHidden() && !MdiArranger::titleBarHidden(wins[0]), "Free brings the title bars back");
  const QRect before = wins[0]->geometry();
  area.resize(600, 400);
  QTest::qWait(50);
  check(wins[0]->geometry() == before, "Free: a resize does not move the windows");

  arranger.setTitleBarHidden(wins[2], true);
  check(MdiArranger::titleBarHidden(wins[2]) && !MdiArranger::titleBarHidden(wins[0]), "one title bar alone");

  // back to the automatic mode, hide and show a window, then title bars on:
  // every visible window has its title bar again
  arranger.setMode(MdiArranger::DisplaysOnTop);
  wins[1]->show();
  wins[0]->hide();
  QTest::qWait(50);
  wins[0]->show();
  QTest::qWait(50);
  arranger.setTitleBarsHidden(false);
  QTest::qWait(50);
  for (QMdiSubWindow *w : wins)
    check(!(w->windowFlags() & Qt::FramelessWindowHint) && !MdiArranger::titleBarHidden(w),
          QString("title bar back on %1").arg(w->objectName()));
}

// counts the mouse presses and releases a widget gets
class ClickCounter : public QLabel
{
public:
  using QLabel::QLabel;
  int presses = 0;
  int releases = 0;

protected:
  void mousePressEvent(QMouseEvent *e) override { presses++; QLabel::mousePressEvent(e); }
  void mouseReleaseEvent(QMouseEvent *e) override { releases++; QLabel::mouseReleaseEvent(e); }
};

static void sendMouse(QWidget *w, QEvent::Type type, const QPoint &pos, Qt::MouseButtons buttons)
{
  QMouseEvent e(type, pos, w->mapToGlobal(pos), Qt::LeftButton, buttons, Qt::ControlModifier);
  QApplication::sendEvent(w, &e);
}

// Free mode: Ctrl+click reaches the widget (multiple selection in the table),
// Ctrl+drag moves the window and still leaves press and release to the widget
static void testCtrlDrag()
{
  QMdiArea area;
  area.resize(1000, 700);
  MdiArranger arranger(&area);
  auto *label = new ClickCounter("t");
  QMdiSubWindow *w = area.addSubWindow(label);
  arranger.addWindow(w, R::Table);
  area.show();
  arranger.setMode(MdiArranger::Free);
  w->setGeometry(50, 50, 300, 200);
  QTest::qWait(50);

  const QPoint p = label->rect().center();
  sendMouse(label, QEvent::MouseButtonPress, p, Qt::LeftButton);
  sendMouse(label, QEvent::MouseButtonRelease, p, Qt::NoButton);
  check(label->presses == 1 && label->releases == 1, "Ctrl+click reaches the widget");
  check(w->pos() == QPoint(50, 50), "Ctrl+click does not move the window");

  // the window follows the cursor, so the widget-local position stays the same
  sendMouse(label, QEvent::MouseButtonPress, p, Qt::LeftButton);
  sendMouse(label, QEvent::MouseMove, p + QPoint(1, 0), Qt::LeftButton);
  check(w->pos() == QPoint(50, 50), "Ctrl+drag waits for the drag distance");
  sendMouse(label, QEvent::MouseMove, p + QPoint(40, 30), Qt::LeftButton);
  check(w->pos() == QPoint(90, 80), QString("Ctrl+drag moves the window (at %1,%2)").arg(w->x()).arg(w->y()));
  sendMouse(label, QEvent::MouseButtonRelease, p, Qt::NoButton);
  check(label->presses == 2 && label->releases == 2, "the drag leaves press and release to the widget");

  // a button under the press: Ctrl+click fires it, Ctrl+drag does not (a
  // meter key would send a command)
  {
    auto *box = new QWidget;
    auto *button = new QToolButton(box);
    button->setText("key");
    (new QVBoxLayout(box))->addWidget(button);
    QMdiSubWindow *bw = area.addSubWindow(box);
    arranger.addWindow(bw, R::Instrument);
    bw->show();
    bw->setGeometry(400, 50, 200, 150);
    QTest::qWait(50);
    QSignalSpy clicked(button, &QToolButton::clicked);
    const QPoint b = button->rect().center();
    sendMouse(button, QEvent::MouseButtonPress, b, Qt::LeftButton);
    sendMouse(button, QEvent::MouseButtonRelease, b, Qt::NoButton);
    check(clicked.size() == 1, "Ctrl+click on a button fires it");
    sendMouse(button, QEvent::MouseButtonPress, b, Qt::LeftButton);
    sendMouse(button, QEvent::MouseMove, b + QPoint(40, 30), Qt::LeftButton);
    sendMouse(button, QEvent::MouseButtonRelease, b, Qt::NoButton);
    check(bw->pos() == QPoint(440, 80), QString("Ctrl+drag on a button moves the window (at %1,%2)").arg(bw->x()).arg(bw->y()));
    check(clicked.size() == 1 && !button->isDown(), "Ctrl+drag on a button does not fire it");
  }

  // in the automatic mode Ctrl+drag does nothing
  arranger.setMode(MdiArranger::DisplaysOnTop);
  QTest::qWait(50);
  const QPoint auto_ = w->pos();
  sendMouse(label, QEvent::MouseButtonPress, p, Qt::LeftButton);
  sendMouse(label, QEvent::MouseMove, p + QPoint(40, 30), Qt::LeftButton);
  sendMouse(label, QEvent::MouseButtonRelease, p + QPoint(40, 30), Qt::NoButton);
  check(w->pos() == auto_, "Displays on top: Ctrl+drag does not move");
}

// ---------------------------------------------------------------- split tree

static void sendAt(QWidget *w, QEvent::Type type, const QPoint &global, Qt::MouseButtons buttons,
                   Qt::KeyboardModifiers mods = Qt::NoModifier)
{
  const QPoint local = w->mapFromGlobal(global);
  QMouseEvent e(type, local, global, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons, mods);
  QApplication::sendEvent(w, &e);
}

static QPoint globalCenter(QWidget *w)
{
  return w->mapToGlobal(w->rect().center());
}

static void testLeft()
{
  const QRect area(0, 0, 1200, 700);
  const QList<QRect> r = MdiArranger::layout(area, { R::Instrument, R::Instrument, R::Graph, R::Table }, 22, 260, true);
  checkTiling(area, r, "left");
  check(r[0].right() < r[2].left() && r[1].right() < r[2].left(), "left: instruments left of the graph");
  check(r[0].left() == r[1].left() && r[0].bottom() < r[1].top(), "left: instruments in one column");
  check(r[0].width() <= area.width() * 0.4 + 1, "left: instrument column at most 40 % wide");
  check(r[3].left() > r[2].right(), "left: table right of the graph");
}

// Displays on the left: a cell no taller than its content can fill (the LCD
// keeps 1.8..3.2), the rest to the analog meter
static void testFit()
{
  const QRect area(0, 0, 1200, 800);
  const QList<R> roles { R::Instrument, R::Instrument, R::Graph, R::Table };
  const QList<MdiArranger::Fit> fits { { 1.8, 3.2, 0, 0 }, { 1.3, 2.2, 0, 0 }, {}, {} };
  const QList<QRect> r = MdiArranger::layout(area, roles, 22, 260, true, fits);
  checkTiling(area, r, "fit");
  check(qAbs(r[0].height() - r[0].width() / 1.8) <= 2,
        QString("fit: LCD cell %1 x %2, as tall as 1.8 allows").arg(r[0].width()).arg(r[0].height()));
  check(r[1].height() > r[0].height() && r[1].bottom() == area.height() - 7, "fit: the meter takes the rest");
  // without fits the column is shared evenly, as before
  const QList<QRect> even = MdiArranger::layout(area, roles, 22, 260, true);
  check(qAbs(even[0].height() - even[1].height()) <= 1, "no fits: an even share");
  // on top: the meter keeps at most 2.2 wide, the LCD gets the rest
  const QList<QRect> top = MdiArranger::layout(QRect(0, 0, 1400, 700), roles, 22, 260, false, fits);
  check(qAbs(top[1].width() - top[1].height() * 2.2) <= 2 && top[0].width() > top[1].width(),
        QString("fit on top: LCD %1, meter %2 x %3").arg(top[0].width()).arg(top[1].width()).arg(top[1].height()));
}

// its controls unfolded in a tree the user made: the row grows as far as it needs
static void testMakeRoom()
{
  QMdiArea area;
  area.resize(1000, 700);
  MdiArranger arranger(&area);
  QList<QMdiSubWindow *> wins;
  for (const char *name : { "load", "meter", "g" })
  {
    QMdiSubWindow *w = area.addSubWindow(new QLabel(name));
    w->setObjectName(name);
    wins << w;
    arranger.addWindow(w, w->objectName() == "g" ? R::Graph : R::Instrument);
  }
  area.show();
  QTest::qWait(50);
  const QString low = "V(0.2:H(0.4:load,0.6:meter),0.8:g)";
  auto unfold = [&](int need)
  {
    arranger.setContentAspect(wins[0], 0, 0, 100, need);
    QTest::qWait(20);
    arranger.makeRoom(wins[0]);
    QTest::qWait(20);
    return wins[0]->height();
  };
  check(arranger.setLayoutText(low), "a layout of the user's");
  QTest::qWait(20);
  const int width = wins[0]->width();
  const int before = wins[0]->height();
  check(before < 160, QString("its row is low: %1").arg(before));
  const int after = unfold(300);
  check(qAbs(after - 300) <= 2 && wins[1]->height() == after && wins[0]->width() == width && wins[2]->height() > 300,
        QString("as high as it needs, the widths stay: %1").arg(after));
  check(unfold(250) == after, "high enough: nothing moves");
  check(qAbs(unfold(500) - 500) <= 2, QString("the person wants it: also more than 60 %: %1").arg(wins[0]->height()));
  check(qAbs(unfold(2000) - 0.9 * 682) <= 4, QString("at most 90 %: %1").arg(wins[0]->height()));
  // locked: nothing moves
  arranger.setLayoutText(low);
  QTest::qWait(20);
  arranger.setLocked(true);
  QTest::qWait(20);
  check(unfold(300) < 160, QString("locked: the row stays %1").arg(wins[0]->height()));
  arranger.setLocked(false);
  // Fixed likewise
  arranger.setMode(MdiArranger::Fixed);
  arranger.setLayoutText(low);
  QTest::qWait(20);
  check(qAbs(unfold(300) - 300) <= 2, QString("Fixed: it grows too: %1").arg(wins[0]->height()));
  // beside each other only: no row to take from
  arranger.setLayoutText("H(0.3:load,0.3:meter,0.4:g)");
  QTest::qWait(20);
  const QRect alone = wins[0]->geometry();
  unfold(2000);
  check(wins[0]->geometry() == alone, "nothing above or below: it stays");
}

// more windows below than fit (the area scrolls): the front keeps its height;
// more instruments than fit beside each other: two lines
static void testCrowded()
{
  QMdiArea area;
  area.setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  area.setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  area.resize(1000, 800);
  MdiArranger arranger(&area);
  QList<QMdiSubWindow *> wins;
  auto add = [&](const char *name, R role, const QSize &least)
  {
    auto *content = new QLabel(name);
    content->setMinimumSize(least);
    QMdiSubWindow *w = area.addSubWindow(content);
    w->setObjectName(name);
    wins << w;
    arranger.addWindow(w, role);
    return w;
  };
  QMdiSubWindow *load = add("load", R::Instrument, { 280, 120 });
  QMdiSubWindow *meter = add("meter", R::Instrument, { 200, 100 });
  QMdiSubWindow *graph = add("g", R::Graph, { 300, 200 });
  for (const char *name : { "t1", "t2", "t3" })
    add(name, R::Table, { 200, 250 });
  area.show();
  QTest::qWait(50);
  const int squeezed = load->height();
  check(squeezed < 180, QString("no controls: the row at its minimum: %1").arg(squeezed));
  arranger.setContentAspect(load, 0, 0, 100, 300);
  QTest::qWait(50);
  check(qAbs(load->height() - 300) <= 4 && meter->height() == load->height() && wins[5]->height() >= 250
          && graph->y() > load->geometry().bottom(),
        QString("the front readable, the rest scrolls: %1").arg(load->height()));
  // the user's tree: a row dragged low stays low, unfolded it grows
  check(arranger.setLayoutText("V(0.2:H(0.5:load,0.5:meter),0.8:H(0.6:g,0.4:V(0.34:t1,0.33:t2,0.33:t3)))"), "the user's layout");
  QTest::qWait(50);
  check(load->height() < 180, QString("a row made low stays low: %1").arg(load->height()));
  arranger.makeRoom(load);
  QTest::qWait(50);
  check(qAbs(load->height() - 300) <= 4, QString("unfolded: it grows, crowded or not: %1").arg(load->height()));
  arranger.setLayoutText(QString());
  // too low for it: the front folds its controls (folded and back: no longer
  // what the person wants in any case)
  arranger.setContentAspect(load, 0, 0, 20, 0);
  arranger.setContentAspect(load, 0, 0, 100, 300);
  area.resize(1000, 420);
  QTest::qWait(50);
  check(load->height() < 200, QString("a low window: %1").arg(load->height()));

  // side by side they fit, a third and a fourth do not (in a window this
  // low one line would make them bigger)
  area.resize(1000, 560);
  QMdiSubWindow *third = add("third", R::Instrument, { 300, 100 });
  QMdiSubWindow *fourth = add("fourth", R::Instrument, { 300, 100 });
  third->show();
  fourth->show();
  QTest::qWait(50);
  check(load->y() == meter->y() && third->y() == fourth->y() && third->y() > load->geometry().bottom(), "two lines");
  check(meter->geometry().right() < area.viewport()->width() && fourth->geometry().right() < area.viewport()->width(),
        QString("nothing beyond the right edge: %1 of %2").arg(fourth->geometry().right()).arg(area.viewport()->width()));
  // both lines together would leave the graph less than its 40 %: folded
  check(load->height() < 180 && third->height() < 180 && graph->height() >= 200,
        QString("too much for the graph: low lines %1 and %2").arg(load->height()).arg(third->height()));
  // unfolded by the person it gets its height, the area scrolls
  arranger.makeRoom(load);
  QTest::qWait(50);
  check(qAbs(load->height() - 300) <= 4 && third->height() >= 100 && third->height() < 200 && graph->height() >= 200,
        QString("the person wants it: %1 and %2").arg(load->height()).arg(third->height()));
  // and keeps it when the display is read anew, until it is folded
  arranger.setContentAspect(load, 0, 0, 100, 290);
  QTest::qWait(50);
  check(qAbs(load->height() - 290) <= 4, QString("still wanted: %1").arg(load->height()));
  arranger.setContentAspect(load, 0, 0, 20, 0);
  QTest::qWait(50);
  check(load->height() < 180, QString("folded: low again %1").arg(load->height()));
  arranger.setContentAspect(load, 0, 0, 100, 300);
  QTest::qWait(50);
  check(load->height() < 180, QString("no longer wanted: %1").arg(load->height()));
  // a little more height: both lines fit within the 60 %
  area.resize(1000, 730);
  QTest::qWait(50);
  check(third->y() > load->geometry().bottom() && qAbs(load->height() - 300) <= 4,
        QString("room for both lines: %1 and %2").arg(load->height()).arg(third->height()));
  area.resize(1600, 800);
  QTest::qWait(50);
  check(load->y() == fourth->y(), "room enough: one line again");
}

// a front with controls (a load): the row as high as it asks, the graph keeps 40 %
static void testFrontHeight()
{
  const QList<R> roles { R::Instrument, R::Instrument, R::Graph };
  auto rowHeight = [&](int area, int need)
  {
    MdiArranger::Fit front;
    front.minAspect = 1.2;
    front.maxAspect = 1.9;
    front.extraHeight = 130;
    front.minHeight = need;
    return MdiArranger::layout(QRect(0, 0, 1200, area), roles, 22, 0, false, { {}, front })[1].height();
  };
  const int before = rowHeight(600, 0);
  check(before < 280, QString("a low window: 45 %, %1").arg(before));
  check(qAbs(rowHeight(600, 320) - 320) <= 2, QString("the front's height: %1").arg(rowHeight(600, 320)));
  check(rowHeight(400, 320) <= 400 * 0.6, QString("the graph keeps its share: %1").arg(rowHeight(400, 320)));
  check(rowHeight(900, 320) == rowHeight(900, 0), "room enough: as before");
  // only instruments, two lines: the front's line takes from the other
  MdiArranger::Fit front;
  front.minAspect = 1.2;
  front.maxAspect = 1.9;
  front.extraHeight = 130;
  front.minHeight = 300;
  const QList<QRect> two = MdiArranger::layout(QRect(0, 0, 800, 500), { R::Instrument, R::Instrument, R::Instrument }, 22, 0,
                                               false, { front, {}, {} });
  check(qAbs(two[0].height() - 300) <= 2 && two[2].height() > 150 && two[2].top() > two[0].bottom() && two[2].bottom() < 500,
        QString("two lines: %1 and %2").arg(two[0].height()).arg(two[2].height()));
}

// four displays over a graph: a second line only for clearly bigger ones (R1)
static void testSecondLine()
{
  const QList<R> roles { R::Instrument, R::Instrument, R::Instrument, R::Instrument, R::Graph };
  auto lines = [](const QList<QRect> &r) { return r[3].top() > r[0].bottom() ? 2 : 1; };
  auto at = [&](int width) { return lines(MdiArranger::layout(QRect(0, 0, width, 915), roles, 22)); };
  check(at(1200) == 1 && at(1120) == 1, "7 % or 14 % bigger: one line");
  check(at(1000) == 2, "28 % bigger: two lines");
  const QList<R> alone = roles.first(4);
  check(lines(MdiArranger::layout(QRect(0, 0, 1200, 560), alone, 22)) == 2, "no graph to take from: two lines");
}

// the width a line has too much: alike beside every window; a front whose
// controls are folded for want of height may be as wide as without them
static void testSpare()
{
  MdiArranger::Fit load;
  load.maxAspect = 1.5;
  load.extraHeight = 100;
  load.minHeight = 250;
  load.foldHeight = 80;
  load.leastHeight = 100;
  MdiArranger::Fit lcd;
  lcd.maxAspect = 3;
  const QList<R> roles { R::Instrument, R::Instrument, R::Graph };
  auto top = [&](int width, int height)
  {
    return MdiArranger::layout(QRect(0, 0, width, height), roles, 22, 0, false, { load, lcd, {} });
  };
  // a load: all alike, its controls shown, folded for want of height or by the person
  const QList<QRect> wide = top(1800, 612);
  check(wide[0].height() >= 250 && qAbs(wide[0].width() - wide[1].width()) <= 1,
        QString("beside a load: %1 and %2").arg(wide[0].width()).arg(wide[1].width()));
  const QList<QRect> low = top(1200, 412);
  check(low[0].height() < 200 && qAbs(low[0].width() - low[1].width()) <= 1,
        QString("too low for its controls: %1 and %2").arg(low[0].width()).arg(low[1].width()));
  load.minHeight = load.foldHeight = 0;
  load.front = true;
  const QList<QRect> folded = top(1800, 612);
  check(qAbs(folded[0].width() - folded[1].width()) <= 1, QString("folded: %1 and %2").arg(folded[0].width()).arg(folded[1].width()));
  // meters only: as wide as each can fill, the rest beside both
  load.front = false;
  const QList<QRect> plain = top(1800, 612);
  const double capLoad = (plain[0].height() - 100) * 1.5;
  const double capLcd = plain[1].height() * 3;
  check(qAbs((plain[0].width() - capLoad) - (plain[1].width() - capLcd)) <= 4 && plain[1].width() > plain[0].width() + 100,
        QString("meters: %1 and %2").arg(plain[0].width()).arg(plain[1].width()));
  // never narrower than its minimum
  load.leastWidth = 900;
  check(top(1800, 612)[0].width() >= 900, QString("its minimum: %1").arg(top(1800, 612)[0].width()));
}

// tables that do not fit beside the graph stand below it
static void testBelow()
{
  const QList<R> roles { R::Instrument, R::Graph, R::Table, R::Table, R::Table };
  auto fit = [](int width)
  {
    MdiArranger::Fit f;
    f.leastWidth = width;
    return f;
  };
  const QList<MdiArranger::Fit> fits { fit(280), fit(400), fit(340), fit(340), fit(440) };
  auto at = [&](int width, bool left)
  {
    return MdiArranger::layout(QRect(0, 0, width, 800), roles, 22, 440, left, fits, 400);
  };
  // on top: 400 + 6 + 440 and the edges
  QList<QRect> r = at(860, false);
  check(r[2].left() > r[1].right() && r[4].top() > r[2].bottom(), "room for both: a column on the right");
  r = at(856, false);
  check(r[2].top() > r[1].bottom() && r[1].width() == 844, "too narrow: below the graph, which has the whole width");
  check(r[3].top() == r[2].top() && r[3].left() > r[2].right() && r[4].top() > r[2].bottom(), "two beside each other, the widest below");
  // on the left the column counts too; it keeps its minimum
  r = at(1160, true);
  check(r[2].left() > r[1].right() && r[0].width() >= 280, QString("left, room for all: the column %1").arg(r[0].width()));
  r = at(1140, true);
  check(r[2].top() > r[1].bottom() && r[1].left() > r[0].right() && r[0].width() >= 280,
        QString("left, too narrow: below the graph, the column %1").arg(r[0].width()));
  // many instruments in a low area: the column would be narrower than they can be
  QList<R> many(5, R::Instrument);
  QList<MdiArranger::Fit> manyFits(5, fit(280));
  many << R::Graph << R::Table;
  manyFits << fit(400) << fit(440);
  r = MdiArranger::layout(QRect(0, 0, 1140, 500), many, 22, 440, true, manyFits, 400);
  check(r[0].width() >= 279, QString("left, low: the column keeps its minimum, %1").arg(r[0].width()));
}

// the scroll bar that comes with one arrangement and goes with the other:
// it settles, at every width. Five tables beside the graph are higher than the
// area, in two lines below it they are not
static void testSettles()
{
  QMdiArea area;
  area.setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  area.setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  area.resize(900, 760);
  MdiArranger arranger(&area);
  QList<QMdiSubWindow *> wins;
  for (const auto &[role, least] : { std::pair<R, QSize>{ R::Instrument, { 280, 100 } }, { R::Graph, { 400, 200 } },
                                     { R::Table, { 195, 150 } }, { R::Table, { 195, 150 } }, { R::Table, { 195, 150 } },
                                     { R::Table, { 195, 150 } }, { R::Table, { 195, 150 } } })
  {
    auto *content = new QLabel;
    content->setMinimumSize(least);
    QMdiSubWindow *w = area.addSubWindow(content);
    wins << w;
    arranger.addWindow(w, role);
  }
  area.show();
  bool beside = false;
  bool below = false;
  for (int width = 610; width <= 650; width += 2)
  {
    area.resize(width, 760);
    // until it is still (a slow runner, TSan: R32 N2), at most a second
    QRect last = wins[2]->geometry();
    for (int still = 0, t = 0; still < 3 && t < 1000; t += 10)
    {
      QTest::qWait(10);
      still = wins[2]->geometry() == last ? still + 1 : 0;
      last = wins[2]->geometry();
    }
    const QRect first = wins[2]->geometry();
    int moved = 0;
    for (int i = 0; i < 5; ++i)
    {
      QTest::qWait(5);
      moved += wins[2]->geometry() != first;
    }
    check(moved == 0, QString("settled at %1").arg(width));
    const bool under = first.top() > wins[1]->geometry().bottom();
    (under ? below : beside) = true;
    check(!under || wins[1]->height() >= 0.4 * 740, QString("the graph keeps its share over the tables: %1").arg(wins[1]->height()));
    check(!area.horizontalScrollBar()->isVisible(), QString("no horizontal scroll bar at %1").arg(width));
  }
  check(beside && below, "both arrangements seen");
}

static void testText()
{
  const QStringList names { "display", "meter", "graph", "readings" };
  using Node = MdiArranger::Node;
  const Node rule = MdiArranger::ruleTree(QRect(0, 0, 1200, 700), { R::Instrument, R::Instrument, R::Graph, R::Table },
                                          false, 22);
  const QString text = MdiArranger::toText(rule, names);
  check(text.startsWith("V(") && text.contains("H(") && text.contains("display") && text.contains("readings"),
        "text: " + text);
  Node back;
  check(MdiArranger::fromText(text, names, back) && MdiArranger::toText(back, names) == text, "text round trip");
  QList<QRect> a, b;
  MdiArranger::applyTree(rule, QRect(0, 0, 1000, 600), a);
  MdiArranger::applyTree(back, QRect(0, 0, 1000, 600), b);
  check(a == b, "text round trip: same rects");
  // ratios are normalised
  check(MdiArranger::fromText("H(2:display,2:meter)", names, back) && back.ratios[0] == 0.5, "text: ratios normalised");
  for (const char *bad : { "", "H(0.5:display)", "H(0.5:display,0.5:foo)", "H(0.5:display,0.5:display)",
                           "V(0.5:display,0.5:meter", "display,meter", "H(x:display,1:meter)", "H(0:display,1:meter)" })
    check(!MdiArranger::fromText(bad, names, back), QString("text rejected: '%1'").arg(bad));
}

// Sarah's hand-made example from the UI demo: two meters on top (offset a
// little), two graphs on the left below (one indented), the table on the
// right not reaching the edges
static void testDerive()
{
  const QList<QRect> rects { QRect(10, 10, 480, 250), QRect(505, 22, 480, 240), QRect(30, 290, 560, 200),
                             QRect(10, 505, 580, 190), QRect(620, 280, 330, 380) };
  using Node = MdiArranger::Node;
  const Node t = MdiArranger::deriveTree(rects, 40);
  check(!t.isLeaf() && t.orient == Qt::Vertical && t.kids.size() == 2, "derive: two rows");
  if (!t.isLeaf() && t.kids.size() == 2)
  {
    check(t.kids[0].orient == Qt::Horizontal && MdiArranger::leaves(t.kids[0]) == QList<int>({ 0, 1 }),
          "derive: the meters side by side on top");
    const Node &bottom = t.kids[1];
    check(bottom.orient == Qt::Horizontal && bottom.kids.size() == 2, "derive: bottom split into columns");
    if (bottom.kids.size() == 2)
    {
      check(bottom.kids[0].orient == Qt::Vertical && MdiArranger::leaves(bottom.kids[0]) == QList<int>({ 2, 3 }),
            "derive: the graphs on top of each other");
      check(bottom.kids[1].isLeaf() && bottom.kids[1].leaf == 4, "derive: the table on the right");
    }
  }
  // removing a leaf: the neighbours share its space
  Node n = t;
  check(MdiArranger::removeLeaf(n, 3), "remove leaf");
  QList<int> left = MdiArranger::leaves(n);
  check(left == QList<int>({ 0, 1, 2, 4 }), "remove leaf: the others stay");
  QList<QRect> r;
  MdiArranger::applyTree(n, QRect(0, 0, 1000, 700), r);
  check(r[2].bottom() == 699, "remove leaf: the graph above takes the space");
  MdiArranger::addAtEdge(n, 3, false);
  MdiArranger::applyTree(n, QRect(0, 0, 1000, 700), r);
  check(r[3].bottom() == 699 && r[3].width() == 1000, "add at edge: a new row at the bottom");
}

// no cell below its windows' minimum: the others give way; when they
// cannot, the cells go beyond the area (it scrolls)
static void testMinimum()
{
  using Node = MdiArranger::Node;
  Node row;
  row.orient = Qt::Horizontal;
  for (int i = 0; i < 3; ++i)
  {
    Node leaf;
    leaf.leaf = i;
    row.kids.push_back(leaf);
  }
  row.ratios = { 0.6, 0.2, 0.2 };
  // leaf 1 needs 300 of 1000: from the others' room above their 100
  auto mins = [](int need) { return [need](const Node &n, Qt::Orientation, int) { return n.leaf == 1 ? need : 100; }; };
  QList<QRect> r;
  MdiArranger::applyTree(row, QRect(0, 0, 1000, 400), r, nullptr, mins(300));
  check(r[1].width() >= 300 && r[0].width() >= 100 && r[2].width() >= 100 && r[2].right() <= 999,
        QString("leaf 1 its 300 (%1), the others give way within the area (end %2)").arg(r[1].width()).arg(r[2].right()));
  check(r[0].width() > r[2].width(), "the larger one gives more but stays larger");
  // more than there is: each its least, beyond the area
  MdiArranger::applyTree(row, QRect(0, 0, 400, 400), r, nullptr, mins(300));
  check(r[0].width() == 100 && r[1].width() == 300 && r[2].width() == 100 && r[2].right() > 399,
        QString("too little room: each its least, the last ends at %1").arg(r[2].right()));
  // without minimums: the ratios as before
  MdiArranger::applyTree(row, QRect(0, 0, 1000, 400), r);
  check(r[1].width() < 300, "no minimums: the ratios");
}

static void testArranged()
{
  QMdiArea area;
  area.resize(1000, 700);
  MdiArranger arranger(&area);
  arranger.setPreviewTime(0);
  QList<QMdiSubWindow *> wins;
  QList<ClickCounter *> labels;
  for (const char *name : { "a", "b", "g" })
  {
    auto *label = new ClickCounter(name);
    QMdiSubWindow *w = area.addSubWindow(label);
    w->setObjectName(name);
    wins << w;
    labels << label;
  }
  arranger.addWindow(wins[0], R::Instrument);
  arranger.addWindow(wins[1], R::Instrument);
  arranger.addWindow(wins[2], R::Graph);
  area.show();
  QTest::qWait(50);
  const QRect ra = wins[0]->geometry(), rb = wins[1]->geometry();
  check(arranger.layoutText().isEmpty(), "the rule: nothing to save");

  // Ctrl+drag a onto b: they swap
  QWidget *la = labels[0];
  sendAt(la, QEvent::MouseButtonPress, globalCenter(la), Qt::LeftButton, Qt::ControlModifier);
  const QPoint target = globalCenter(wins[1]);
  sendAt(la, QEvent::MouseMove, target, Qt::LeftButton, Qt::ControlModifier);
  sendAt(la, QEvent::MouseButtonRelease, target, Qt::NoButton, Qt::ControlModifier);
  QTest::qWait(50);
  check(wins[0]->geometry() == rb && wins[1]->geometry() == ra,
        QString("Ctrl+drag onto another window swaps them (a at %1,%2)").arg(wins[0]->x()).arg(wins[0]->y()));
  check(labels[0]->presses == 1 && labels[0]->releases == 1 && labels[1]->presses == 0, "the swap is no click");
  check(arranger.layoutText().contains("b") && arranger.layoutText().indexOf('b') < arranger.layoutText().indexOf('a'),
        "a swap is kept: " + arranger.layoutText());

  // at the title bar, when there is one: the same swap back
  arranger.setTitleBarsHidden(false);
  QTest::qWait(50);
  {
    const QRect before0 = wins[0]->geometry(), before1 = wins[1]->geometry();
    const QPoint title = wins[0]->mapToGlobal(QPoint(wins[0]->width() / 2, 14));
    const QPoint to = globalCenter(wins[1]);
    sendAt(wins[0], QEvent::MouseMove, title, Qt::NoButton);   // hovering the title bar first, as a mouse does
    sendAt(wins[0], QEvent::MouseButtonPress, title, Qt::LeftButton);
    sendAt(wins[0], QEvent::MouseMove, title + QPoint(10, 0), Qt::LeftButton);
    sendAt(wins[0], QEvent::MouseMove, to, Qt::LeftButton);
    sendAt(wins[0], QEvent::MouseButtonRelease, to, Qt::NoButton);
    QTest::qWait(50);
    check(wins[0]->geometry() == before1 && wins[1]->geometry() == before0,
          QString("dragged at the title bar onto another window: swapped (a at %1,%2)").arg(wins[0]->x()).arg(wins[0]->y()));
    // and back, so the rest of the test sees the swap made with Ctrl
    const QPoint title2 = wins[0]->mapToGlobal(QPoint(wins[0]->width() / 2, 14));
    const QPoint to2 = globalCenter(wins[1]);
    sendAt(wins[0], QEvent::MouseMove, title2, Qt::NoButton);
    sendAt(wins[0], QEvent::MouseButtonPress, title2, Qt::LeftButton);
    sendAt(wins[0], QEvent::MouseMove, title2 + QPoint(10, 0), Qt::LeftButton);
    sendAt(wins[0], QEvent::MouseMove, to2, Qt::LeftButton);
    sendAt(wins[0], QEvent::MouseButtonRelease, to2, Qt::NoButton);
    QTest::qWait(50);
  }
  arranger.setTitleBarsHidden(true);
  QTest::qWait(50);

  // dropped outside any window: back to its cell
  sendAt(la, QEvent::MouseButtonPress, globalCenter(la), Qt::LeftButton, Qt::ControlModifier);
  const QPoint nowhere = area.viewport()->mapToGlobal(QPoint(-50, -50));
  sendAt(la, QEvent::MouseMove, nowhere, Qt::LeftButton, Qt::ControlModifier);
  sendAt(la, QEvent::MouseButtonRelease, nowhere, Qt::NoButton, Qt::ControlModifier);
  QTest::qWait(50);
  check(wins[0]->geometry() == rb, "dropped outside: back to its cell");

  // the divider between the strip and the graph: drag it 60 px down (at
  // x = 500, where it meets the one between a and b)
  QWidget *vp = area.viewport();
  const int gapY = (wins[0]->geometry().bottom() + wins[2]->geometry().top()) / 2;
  const QPoint gap = vp->mapToGlobal(QPoint(500, gapY));
  const int graphTop = wins[2]->geometry().top();
  sendAt(vp, QEvent::MouseButtonPress, gap, Qt::LeftButton);
  sendAt(vp, QEvent::MouseMove, gap + QPoint(0, 60), Qt::LeftButton);
  sendAt(vp, QEvent::MouseButtonRelease, gap + QPoint(0, 60), Qt::NoButton);
  QTest::qWait(50);
  check(qAbs(wins[2]->geometry().top() - (graphTop + 60)) <= 1,
        QString("divider dragged: graph top %1, expected %2").arg(wins[2]->geometry().top()).arg(graphTop + 60));
  // the ratio stays when the area grows
  const double share = double(wins[0]->height()) / vp->height();
  area.resize(1000, 900);
  QTest::qWait(50);
  check(qAbs(double(wins[0]->height()) / vp->height() - share) < 0.02, "the dragged ratio scales with the area");
  // taken into the window a few pixels, too
  const int gap2 = (wins[0]->geometry().bottom() + wins[2]->geometry().top()) / 2;
  const QPoint inGraph = vp->mapToGlobal(QPoint(500, wins[2]->geometry().top() + 2));
  const int top2 = wins[2]->geometry().top();
  sendAt(labels[2], QEvent::MouseButtonPress, inGraph, Qt::LeftButton);
  sendAt(labels[2], QEvent::MouseMove, inGraph - QPoint(0, 30), Qt::LeftButton);
  sendAt(labels[2], QEvent::MouseButtonRelease, inGraph - QPoint(0, 30), Qt::NoButton);
  QTest::qWait(50);
  check(qAbs(wins[2]->geometry().top() - (top2 - 30)) <= 1 && labels[2]->presses == 0,
        QString("divider taken inside the window edge (gap at %1)").arg(gap2));

  // a dialog of a window (Preferences) lying over the divider: its mouse is
  // its own - no split cursor, no divider drag, no Ctrl+drag of the window
  {
    auto *dialog = new QDialog(labels[2]);
    auto *inside = new ClickCounter("dialog", dialog);
    inside->resize(200, 100);
    dialog->resize(200, 100);
    const QPoint overGap = vp->mapToGlobal(QPoint(500, (wins[0]->geometry().bottom() + wins[2]->geometry().top()) / 2));
    dialog->move(overGap - QPoint(100, 50));
    dialog->show();
    QTest::qWait(50);
    const QRect graphBefore = wins[2]->geometry();
    sendAt(inside, QEvent::MouseMove, overGap, Qt::NoButton);
    check(QApplication::overrideCursor() == nullptr, "no split cursor over a dialog");
    sendAt(inside, QEvent::MouseButtonPress, overGap, Qt::LeftButton);
    sendAt(inside, QEvent::MouseMove, overGap + QPoint(0, 40), Qt::LeftButton);
    sendAt(inside, QEvent::MouseButtonRelease, overGap + QPoint(0, 40), Qt::NoButton);
    sendAt(inside, QEvent::MouseButtonPress, overGap, Qt::LeftButton, Qt::ControlModifier);
    sendAt(inside, QEvent::MouseMove, overGap + QPoint(40, 30), Qt::LeftButton, Qt::ControlModifier);
    sendAt(inside, QEvent::MouseButtonRelease, overGap + QPoint(40, 30), Qt::NoButton, Qt::ControlModifier);
    QTest::qWait(50);
    check(wins[2]->geometry() == graphBefore && inside->presses == 2,
          "a press in a dialog over the divider stays in the dialog");
    delete dialog;
  }

  // saved and taken back by another arranger
  const QString saved = arranger.layoutText();
  const QRect graphBefore = wins[2]->geometry();
  {
    MdiArranger other(&area);
    for (int i = 0; i < 3; ++i)
      other.addWindow(wins[i], i == 2 ? R::Graph : R::Instrument);
    check(other.setLayoutText(saved), "layout text taken back");
    const int levels = 200000;   // a bench file of someone else (R25-07)
    check(!other.setLayoutText(QString("H(1:").repeated(levels)) && other.setLayoutText(saved),
          "a layout nested without end: refused, no crash");
    QTest::qWait(50);
    check(wins[2]->geometry() == graphBefore && wins[0]->geometry().left() > wins[1]->geometry().left(),
          "layout text: same layout again");
    check(!other.setLayoutText("V(0.5:a,0.5:zz)"), "layout text with an unknown window refused");
  }
  arranger.arrange();
  QTest::qWait(50);

  // another window set: the rule again
  wins[1]->hide();
  QTest::qWait(50);
  check(arranger.layoutText().isEmpty() && wins[0]->width() > 900, "a window less: back to the rule");
  wins[1]->show();
  QTest::qWait(50);

  // Displays on the left
  arranger.setMode(MdiArranger::DisplaysOnLeft);
  QTest::qWait(50);
  check(wins[0]->geometry().right() < wins[2]->geometry().left(), "Displays on the left");

  // Fixed from Free: the grid from the positions
  arranger.setMode(MdiArranger::Free);
  wins[0]->setGeometry(20, 20, 400, 250);
  wins[1]->setGeometry(450, 30, 400, 240);
  wins[2]->setGeometry(30, 300, 800, 300);
  arranger.setMode(MdiArranger::Fixed);
  QTest::qWait(50);
  check(arranger.titleBarsHidden(), "Fixed: title bars hidden");
  check(wins[0]->geometry().top() == wins[1]->geometry().top() && wins[0]->geometry().right() < wins[1]->geometry().left()
          && wins[2]->geometry().top() > wins[0]->geometry().bottom() && wins[2]->geometry().width() > 900,
        "Fixed from Free: meters side by side, graph below across");
  const QString fixedText = arranger.layoutText();
  check(!fixedText.isEmpty(), "Fixed: the tree is saved");
  const QRect placeOfB = wins[1]->geometry();
  wins[1]->hide();
  QTest::qWait(50);
  check(wins[0]->width() > 900, "Fixed: a hidden window leaves its space to its neighbour");
  wins[1]->show();
  QTest::qWait(50);
  check(wins[1]->geometry() == placeOfB, "Fixed: a window shown again gets its place back");

  // closed for good, and back under its name: the tree stays, in one go and
  // with the arranger working between
  auto reopen = [&](QMdiSubWindow *old)
  {
    const QString name = old->objectName();
    delete old;
    QMdiSubWindow *w = area.addSubWindow(new QLabel(name));
    w->setObjectName(name);
    w->show();
    arranger.addWindow(w, R::Instrument);
    return w;
  };
  wins[1] = reopen(wins[1]);
  QTest::qWait(50);
  check(wins[1]->geometry() == placeOfB, "Fixed: reopened at once, it stands where it stood");
  const QString name = wins[1]->objectName();
  delete wins[1];
  arranger.arrange();
  QTest::qWait(50);
  check(wins[0]->width() > 900 && wins[2]->width() > 900, "Fixed: a closed window leaves its space");
  wins[1] = area.addSubWindow(new QLabel(name));
  wins[1]->setObjectName(name);
  wins[1]->show();
  arranger.addWindow(wins[1], R::Instrument);
  QTest::qWait(50);
  check(wins[1]->geometry() == placeOfB, "Fixed: added again later, it stands where it stood");

  // both gone, both back: whichever comes first
  wins[0]->hide();
  wins[1]->hide();
  QTest::qWait(50);
  wins[1]->show();
  wins[0]->show();
  QTest::qWait(50);
  check(wins[1]->geometry() == placeOfB && wins[0]->geometry().right() < wins[1]->geometry().left(),
        "Fixed: two windows back at once, each in its place");

  // one after the other, back in the same order: not swapped
  const QRect placeOfA = wins[0]->geometry();
  for (int i : { 0, 1 })
  {
    wins[i]->hide();
    QTest::qWait(50);
  }
  for (int i : { 0, 1 })
  {
    wins[i]->show();
    QTest::qWait(50);
  }
  check(wins[0]->geometry() == placeOfA && wins[1]->geometry() == placeOfB,
        "Fixed: gone one by one and back in that order, each in its place");
  // closed one by one, too
  for (int i : { 0, 1 })
  {
    const QString gone = wins[i]->objectName();
    delete wins[i];
    wins[i] = area.addSubWindow(new QLabel(gone));
    wins[i]->setObjectName(gone);
    wins[i]->hide();
    arranger.arrange();
    QTest::qWait(50);
  }
  for (int i : { 0, 1 })
  {
    wins[i]->show();
    arranger.addWindow(wins[i], R::Instrument);
    QTest::qWait(50);
  }
  check(wins[0]->geometry() == placeOfA && wins[1]->geometry() == placeOfB,
        "Fixed: closed one by one and added back in that order, each in its place");

  // a new instrument stands beside the others, not below the graph
  QMdiSubWindow *fresh = area.addSubWindow(new QLabel("new"));
  fresh->setObjectName("new");
  fresh->show();
  arranger.addWindow(fresh, R::Instrument);
  QTest::qWait(50);
  check(fresh->geometry().top() == wins[1]->geometry().top() && fresh->geometry().left() > wins[1]->geometry().left()
          && fresh->geometry().bottom() < wins[2]->geometry().top(),
        "Fixed: a new instrument joins the row of instruments");
  delete fresh;
  arranger.arrange();
  QTest::qWait(50);
  // a new table (the project's window) goes to the right, as in the rule
  // layout, not below the graph
  QMdiSubWindow *table = area.addSubWindow(new QLabel("table"));
  table->setObjectName("table");
  table->show();
  arranger.addWindow(table, R::Table);
  QTest::qWait(50);
  check(table->geometry().left() > wins[2]->geometry().right() && table->geometry().top() <= wins[1]->geometry().top()
          && table->geometry().bottom() >= wins[2]->geometry().bottom(),
        "Fixed: a new table stands at the right over the whole height");
  delete table;
  arranger.arrange();
  QTest::qWait(50);
  // hidden, a new one, another hidden, both back: each gets a place (R19-04)
  {
    auto overlapFree = [&wins](QMdiSubWindow *extra)
    {
      QList<QMdiSubWindow *> shown{ wins[0], wins[1], wins[2], extra };
      for (int a = 0; a < shown.size(); ++a)
        for (int b = a + 1; b < shown.size(); ++b)
          if (shown[a]->geometry().intersects(shown[b]->geometry()))
            return false;
      return true;
    };
    wins[1]->hide();
    QTest::qWait(50);
    QMdiSubWindow *later = area.addSubWindow(new QLabel("later"));
    later->setObjectName("later");
    later->show();
    arranger.addWindow(later, R::Graph);
    QTest::qWait(50);
    wins[2]->hide();
    QTest::qWait(50);
    wins[1]->show();
    QTest::qWait(50);
    check(!wins[1]->geometry().intersects(later->geometry()) && !wins[1]->geometry().intersects(wins[0]->geometry()),
          "Fixed: hidden before a new window came, shown again: a place of its own");
    wins[2]->show();
    QTest::qWait(50);
    check(overlapFree(later), "Fixed: and the other one back too: no window over another");
    // all away, a new one alone, one back: the new one keeps its place
    for (QMdiSubWindow *w : { wins[0], wins[1], wins[2], later })
    {
      w->hide();
      QTest::qWait(50);
    }
    QMdiSubWindow *alone = area.addSubWindow(new QLabel("alone"));
    alone->setObjectName("alone");
    alone->show();
    arranger.addWindow(alone, R::Graph);
    QTest::qWait(50);
    wins[0]->show();
    QTest::qWait(50);
    check(!wins[0]->geometry().intersects(alone->geometry()),
          "Fixed: all away, a new one alone, one back: side by side, got " + arranger.layoutText());
    delete alone;
    delete later;
    wins[1]->show();
    wins[2]->show();
    arranger.arrange();
    QTest::qWait(50);
  }
  // held: the windows stay where they are, let go they are arranged again
  {
    const QRect before = wins[2]->geometry();
    arranger.setHeld(true);
    wins[2]->setGeometry(10, 10, 50, 50);
    area.resize(area.width() + 20, area.height());
    QTest::qWait(50);
    check(wins[2]->geometry() == QRect(10, 10, 50, 50), "held: nothing arranged");
    arranger.setHeld(false);
    area.resize(area.width() - 20, area.height());
    QTest::qWait(50);
    check(wins[2]->geometry() == before, "let go: arranged again");
  }
  // a resize keeps the proportions
  const double gShare = double(wins[2]->height()) / vp->height();
  area.resize(900, 700);
  QTest::qWait(50);
  check(qAbs(double(wins[2]->height()) / vp->height() - gShare) < 0.02, "Fixed: the cells scale with the area");

  // the first instrument of a tree without any: at the start, above the graph
  {
    MdiArranger::Node tree;
    tree.leaf = 0;
    MdiArranger::addAtEdge(tree, 1, false, true);
    check(tree.kids.size() == 2 && tree.kids[0].leaf == 1 && tree.kids[1].leaf == 0, "addAtEdge first: before the rest");
  }
}

// A graph new to a kept arrangement goes below the last graph, not beside it
static void testNewGraph()
{
  QMdiArea area;
  area.resize(1200, 700);
  MdiArranger arranger(&area);
  QList<QMdiSubWindow *> wins;
  for (const char *name : { "a", "g", "t" })
  {
    QMdiSubWindow *w = area.addSubWindow(new QLabel(name));
    w->setObjectName(name);
    wins << w;
  }
  arranger.addWindow(wins[0], R::Instrument);
  arranger.addWindow(wins[1], R::Graph);
  arranger.addWindow(wins[2], R::Table);
  area.show();
  arranger.setMode(MdiArranger::Fixed);
  QTest::qWait(50);
  const QRect before = wins[1]->geometry();
  check(before.width() > before.height(), "new graph: the first one is wider than tall");
  QMdiSubWindow *g2 = area.addSubWindow(new QLabel("g2"));
  g2->setObjectName("g2");
  arranger.addWindow(g2, R::Graph);
  g2->show();
  QTest::qWait(50);
  const QRect g = wins[1]->geometry(), n = g2->geometry();
  check(n.top() > g.bottom() && n.left() == g.left() && n.width() == g.width() && g.width() == before.width(),
        QString("new graph: below the first, as wide: %1,%2 %3x%4 and %5,%6 %7x%8")
          .arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()).arg(n.x()).arg(n.y()).arg(n.width()).arg(n.height()));
}

// Locked: no title bars, no Ctrl+drag, no swapping, no divider; unlocked,
// each window's title bar as it was, the mode the same
static void testLocked()
{
  QMdiArea area;
  area.resize(1000, 700);
  MdiArranger arranger(&area);
  arranger.setPreviewTime(0);
  QList<QMdiSubWindow *> wins;
  QList<ClickCounter *> labels;
  for (const char *name : { "a", "b", "g" })
  {
    auto *label = new ClickCounter(name);
    QMdiSubWindow *w = area.addSubWindow(label);
    w->setObjectName(name);
    wins << w;
    labels << label;
  }
  arranger.addWindow(wins[0], R::Instrument);
  arranger.addWindow(wins[1], R::Instrument);
  arranger.addWindow(wins[2], R::Graph);
  area.show();
  arranger.setTitleBarsHidden(false);
  arranger.setTitleBarHidden(wins[1], true);   // one by hand
  QTest::qWait(50);

  arranger.setLocked(true);
  QTest::qWait(50);
  check(arranger.locked(), "locked");
  check(MdiArranger::titleBarHidden(wins[0]) && MdiArranger::titleBarHidden(wins[2]), "locked: no title bars");
  check(!arranger.titleBarsHidden(), "locked: the setting is still the one before");
  const QRect ra = wins[0]->geometry(), rb = wins[1]->geometry(), rg = wins[2]->geometry();

  // Ctrl+drag a onto b: nothing moves, the widget gets its press as a click
  QWidget *la = labels[0];
  sendAt(la, QEvent::MouseButtonPress, globalCenter(la), Qt::LeftButton, Qt::ControlModifier);
  sendAt(la, QEvent::MouseMove, globalCenter(wins[1]), Qt::LeftButton, Qt::ControlModifier);
  sendAt(la, QEvent::MouseButtonRelease, globalCenter(wins[1]), Qt::NoButton, Qt::ControlModifier);
  QTest::qWait(50);
  check(wins[0]->geometry() == ra && wins[1]->geometry() == rb, "locked: Ctrl+drag swaps nothing");
  check(labels[0]->presses == 1, "locked: the press reaches the widget");

  // the divider between the strip and the graph does not move
  QWidget *vp = area.viewport();
  const QPoint gap = vp->mapToGlobal(QPoint(500, (wins[0]->geometry().bottom() + wins[2]->geometry().top()) / 2));
  sendAt(vp, QEvent::MouseMove, gap, Qt::NoButton);
  check(QApplication::overrideCursor() == nullptr, "locked: no split cursor over a divider");
  sendAt(vp, QEvent::MouseButtonPress, gap, Qt::LeftButton);
  sendAt(vp, QEvent::MouseMove, gap + QPoint(0, 60), Qt::LeftButton);
  sendAt(vp, QEvent::MouseButtonRelease, gap + QPoint(0, 60), Qt::NoButton);
  QTest::qWait(50);
  check(wins[2]->geometry() == rg, "locked: a divider does not drag");
  check(arranger.layoutText().isEmpty(), "locked: the layout stays the rule's");

  // Free while locked: frameless, so no title bar to move it by
  arranger.setMode(MdiArranger::Free);
  QTest::qWait(50);
  check(MdiArranger::titleBarHidden(wins[0]), "locked in Free: still no title bar");

  arranger.setLocked(false);
  QTest::qWait(50);
  check(!arranger.locked() && arranger.mode() == MdiArranger::Free, "unlocked: the mode stays");
  check(!MdiArranger::titleBarHidden(wins[0]) && !MdiArranger::titleBarHidden(wins[1]), "unlocked: Free's title bars");

  // locked and unlocked in one mode: each window's title bar as it was
  arranger.setTitleBarHidden(wins[1], true);
  arranger.setLocked(true);
  QTest::qWait(50);
  arranger.setLocked(false);
  QTest::qWait(50);
  check(!MdiArranger::titleBarHidden(wins[0]) && MdiArranger::titleBarHidden(wins[1]) && !MdiArranger::titleBarHidden(wins[2]),
        "unlocked: each title bar as before");

  // F10 while locked changes what comes back, not what shows
  arranger.setLocked(true);
  arranger.setTitleBarsHidden(true);
  check(MdiArranger::titleBarHidden(wins[0]) && arranger.titleBarsHidden(), "locked: title bars set for later");
  arranger.setLocked(false);
  QTest::qWait(50);
  check(MdiArranger::titleBarHidden(wins[0]) && MdiArranger::titleBarHidden(wins[2]), "unlocked: the title bars set while locked");
}

int main(int argc, char **argv)
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testLayout();
  testWindows();
  testCtrlDrag();
  testLeft();
  testFit();
  testFrontHeight();
  testMakeRoom();
  testCrowded();
  testSecondLine();
  testSpare();
  testBelow();
  testSettles();
  testText();
  testDerive();
  testMinimum();
  testArranged();
  testNewGraph();
  testLocked();
  if (failed)
    qWarning() << failed << "check(s) failed";
  else
    qInfo() << "all checks passed";
  return failed ? 1 : 0;
}
