// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The front of a relay card (RelayFrontPanel, RelayLcdWidget): the grid by
// the number of relays, a click on a tile switches (on asks unless ARMed or
// told not to, off never), the keyboard, the states that must not be taken
// for off (unknown, sent, failed), the exempted relays with ALL OFF and
// E-Stop, a tile's menu; the settings (RelayChannelsEditor,
// SimRelayNodeEditor).

#include <QApplication>
#include <QHelpEvent>
#include <QSignalSpy>
#include <QToolTip>
#include <QCheckBox>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTest>
#include <QToolButton>

#include "core/relaycard.h"
#include "logic/simrelaynode.h"
#include "ui/dialogs/simrelaynodedlg.h"
#include "ui/mnemoniccheck.h"
#include "ui/relaychannelseditor.h"
#include "ui/relayfrontpanel.h"
#include "ui/views/relaylcdwidget.h"
#include "testutil.h"

namespace
{
using State = RelayLcdWidget::State;

/// Answers when told, at once or never.
class TestCard : public RelayCard
{
public:
  TestCard() { channelsChanged(); }
  int  channelCount() const override { return 3; }
  bool silent = false;
  void answer(int ch, bool on) { confirmRelay(ch, on); }
  void refuse(int ch, const QString &why) { failRelay(ch, why); }
  void lose() { setConnected(false); }
  void back() { setConnected(true); }

protected:
  void sendRelay(int ch, bool on) override
  {
    if (!silent)
      confirmRelay(ch, on);
  }
};

QMessageBox *question(QWidget *panel)
{
  for (QMessageBox *box : panel->window()->findChildren<QMessageBox *>())
    if (box->isVisible())
      return box;
  return nullptr;
}

QAction *action(QMenu *menu, const char *name)
{
  return menu->findChild<QAction *>(name);
}

void testGrid()
{
  const QList<std::pair<int, QSize>> grids = { { 1, { 1, 1 } }, { 4, { 4, 1 } }, { 5, { 4, 2 } }, { 8, { 4, 2 } },
                                               { 9, { 4, 3 } }, { 12, { 4, 3 } }, { 13, { 5, 4 } }, { 20, { 5, 4 } } };
  for (const auto &[n, g] : grids)
    check(RelayLcdWidget::grid(n) == g, QString("%1 relays: %2 x %3").arg(n).arg(RelayLcdWidget::grid(n).width()).arg(RelayLcdWidget::grid(n).height()));

  // 20 tiles: each within the LCD, none over another; names only where they fit
  RelayLcdWidget lcd;
  QList<RelayLcdWidget::Tile> tiles;
  for (int k = 0; k < 20; ++k)
    tiles << RelayLcdWidget::Tile{ k + 1, QString("Relay %1").arg(k + 1) };
  lcd.setTiles(tiles);
  lcd.resize(lcd.minimumSizeHint());
  lcd.show();
  bool inside = true;
  for (int k = 0; k < 20; ++k)
  {
    inside = inside && QRectF(lcd.rect()).contains(lcd.tileRect(k));
    for (int j = k + 1; j < 20; ++j)
      inside = inside && !lcd.tileRect(k).intersects(lcd.tileRect(j));
  }
  check(inside, "20 tiles at the smallest size: inside, apart");
  check(!lcd.namesShown(), "20 small tiles: no names, the tooltip has them");
  lcd.resize(1400, 700);
  check(lcd.namesShown(), "20 large tiles: the names");
  check(lcd.tileAt(lcd.tileRect(7).center()) == 7 && lcd.tileAt(QPointF(1, 1)) == -1, "the tile under the mouse");
  lcd.grab();   // painted with every state

  // 4 tiles: a row where the display is wide, two by two where it is narrow
  RelayLcdWidget four;
  four.setTiles(tiles.first(4));
  four.resize(900, 180);
  check(four.grid() == QSize(4, 1), "4 relays, wide: one row");
  const double row = four.tileRect(0).height();
  four.resize(300, 180);
  check(four.grid() == QSize(2, 2) && four.tileRect(0).height() < row && QRectF(four.rect()).contains(four.tileRect(3))
          && four.tileRect(3).top() > four.tileRect(1).bottom(),
        "4 relays, narrow: two by two, inside");
  check(four.tileRect(0).width() > 120, QString("and the tiles wider than in a row: %1").arg(four.tileRect(0).width()));
  four.setCurrent(0);
  QTest::keyClick(&four, Qt::Key_Down);
  check(four.current() == 2, "Down goes to the row below");
  four.setTiles(tiles.first(2));
  check(four.grid() == QSize(2, 1), "2 relays: always a row");

  // one exempted tile: the state's font is the same in all
  four.resize(360, 200);
  four.setTiles(tiles.first(4));
  const double before = four.stateFontPx();
  four.setExempt(1, true);
  check(four.stateFontPx() <= before && four.stateFontPx() > 6, "an exempted relay: one font for every tile");
  QSignalSpy rename(&four, &RelayLcdWidget::tileRenameRequested);
  four.setCurrent(3);
  QTest::keyClick(&four, Qt::Key_F2);
  check(rename.size() == 1 && rename.first().first().toInt() == 3, "F2: rename the tile with the focus");
}

// what is lit in the tile, in ink pixels: the dot of a small tile
int inkIn(RelayLcdWidget &lcd, int k)
{
  const QImage image = lcd.grab().toImage();
  const QRect r = lcd.tileRect(k).toRect().adjusted(3, 3, -3, -3);
  const QColor face = image.pixelColor(r.center().x(), r.top());
  int n = 0;
  for (int y = r.top(); y <= r.bottom(); ++y)
    for (int x = r.center().x(); x <= r.right(); ++x)
      n += qAbs(image.pixelColor(x, y).lightness() - face.lightness()) > 60 ? 1 : 0;
  return n;
}

void testSmallTiles()
{
  RelayLcdWidget lcd;
  QList<RelayLcdWidget::Tile> tiles;
  for (int k = 0; k < 20; ++k)
    tiles << RelayLcdWidget::Tile{ k + 1, QString("Relay %1").arg(k + 1) };
  lcd.setTiles(tiles);
  lcd.resize(360, 220);
  lcd.show();
  for (int k = 0; k < 20; ++k)
    lcd.setState(k, RelayLcdWidget::State::Off);
  lcd.setState(4, RelayLcdWidget::State::On);
  const int off = inkIn(lcd, 3);
  const int on = inkIn(lcd, 4);
  check(!lcd.namesShown() && off > 12, QString("20 small tiles: off is a ring that can be seen, %1 pixels").arg(off));
  lcd.setTiles(tiles.first(12));
  lcd.resize(420, 260);
  check(lcd.namesShown() && inkIn(lcd, 3) > off, QString("12 tiles: with their names, the ring at the right, %1 pixels").arg(inkIn(lcd, 3)));
  check(on > off * 3 / 2, QString("on is filled: %1 against %2").arg(on).arg(off));
}

void testMessages()
{
  TestCard card;
  card.silent = true;
  card.setConfirmTimeout(60);
  RelayFrontPanel panel(&card);
  panel.resize(600, 360);
  panel.show();
  RelayCard::ChannelSettings pump = card.settings(1);
  pump.name = "Pump";
  card.setSettings(1, pump);
  QSignalSpy failedSpy(&panel, &RelayFrontPanel::relayFailed);
  card.requestOutput(1, true);
  card.refuse(1, "relay stuck");
  card.refuse(1, "relay stuck");
  check(failedSpy.size() == 1 && failedSpy.first().first().toString() == "Relay 2 (Pump): relay stuck",
        "a refusal for the status bar, once: " + failedSpy.value(0).value(0).toString());
  card.requestOutput(1, true);
  check(waitFor([&] { return failedSpy.size() == 2; }, 2000) && failedSpy.last().first().toString().contains("No answer"),
        "no answer: a new request, a new message");
  QSignalSpy overSpy(&panel, &RelayFrontPanel::relayFailureOver);
  card.requestOutput(0, true);
  check(overSpy.isEmpty(), "another relay asked: the message stays");
  const QString said = failedSpy.last().first().toString();
  card.requestOutput(1, true);
  check(overSpy.size() == 1 && overSpy.first().first().toString() == said, "asked again: the message is over");
  check(waitFor([&] { return failedSpy.last().first().toString() == said && card.state(1).relay.state == OutputDevice::SetState::Failed; }, 2000),
        "no answer again");

  // the tooltip of the tile says why as well
  RelayLcdWidget *lcd = panel.display();
  const QPoint at = lcd->tileRect(1).center().toPoint();
  QHelpEvent help(QEvent::ToolTip, at, lcd->mapToGlobal(at));
  QApplication::sendEvent(lcd, &help);
  check(QToolTip::text().contains("Pump") && QToolTip::text().contains("No answer"), "the tooltip: " + QToolTip::text());
  QToolTip::hideText();
}

// R31 B1: a relay hidden while on is said in the status bar while it lasts
void testHiddenOn()
{
  TestCard card;
  card.setConfirm(false);
  RelayFrontPanel panel(&card);
  panel.show();
  QSignalSpy failedSpy(&panel, &RelayFrontPanel::relayFailed);
  QSignalSpy overSpy(&panel, &RelayFrontPanel::relayFailureOver);
  card.answer(2, true);
  check(failedSpy.isEmpty(), "shown and on: nothing said");
  RelayCard::ChannelSettings lamp = card.settings(2);
  lamp.name = "Lamp";
  lamp.shown = false;
  card.setSettings(2, lamp);
  check(failedSpy.size() == 1 && failedSpy.last().first().toString().startsWith("Hidden and on: relay 3 (Lamp)"),
        "hidden and on: said: " + failedSpy.value(0).value(0).toString());
  card.answer(2, false);
  check(overSpy.size() == 1 && overSpy.first().first().toString() == failedSpy.last().first().toString(), "off: over");
}

// R33 C1: an off asked while the card is away: the tile says so until it went
void testOffWaiting()
{
  TestCard card;
  card.setConfirm(false);
  card.back();
  RelayFrontPanel panel(&card);
  panel.resize(600, 360);
  panel.show();
  card.requestOutput(0, true);
  card.silent = true;   // away: nothing it is sent is confirmed
  card.lose();
  card.setConfirmTimeout(60);
  QSignalSpy failures(&panel, &RelayFrontPanel::relayFailed);
  panel.display()->setCurrent(0);
  card.requestOutput(0, false);
  RelayLcdWidget *lcd = panel.display();
  auto tip = [lcd]
  {
    const QPoint at = lcd->tileRect(0).center().toPoint();
    QHelpEvent help(QEvent::ToolTip, at, lcd->mapToGlobal(at));
    QApplication::sendEvent(lcd, &help);
    const QString text = QToolTip::text();
    QToolTip::hideText();
    return text;
  };
  check(card.offPending() && tip().contains("as soon as the card is back"), "away: the off waits, said on the tile: " + tip());
  // it waits, it has not failed: no ERR with every repetition (D1)
  waitFor([] { return false; }, 1300);
  check(card.offPending() && card.state(0).relay.state != OutputDevice::SetState::Failed && failures.isEmpty(),
        QString("away: waits on, no failure (%1 said)").arg(failures.size()));
  // and the tile blinks as long as it waits, on the picture too
  waitFor([] { return false; }, 3500);   // longer than a request blinks
  QSet<QByteArray> pictures;
  check(waitFor([&]
  {
    const QImage image = panel.display()->grab().toImage();
    pictures.insert(QByteArray(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes()));
    return pictures.size() == 2;
  }, 2000), "away: the tile's picture blinks, also seconds later");
  card.silent = false;
  card.back();
  check(waitFor([&] { return !card.offPending(); }, 3000) && !tip().contains("card is back"), "back: the off went, nothing said: " + tip());
  card.holdOff(0, "Alarm Hot");
  check(tip().contains("Alarm Hot"), "held off by an alarm: said on the tile: " + tip());
  card.requestOutput(0, true);
  check(!tip().contains("Alarm Hot"), "switched on by a person: not held any more: " + tip());
}

void testClicks()
{
  SimRelayNode node;
  RelayCard *card = node.relayCard();
  RelayFrontPanel panel(card);
  panel.resize(600, 360);
  panel.show();
  RelayLcdWidget *lcd = panel.display();
  check(lcd->channelCount() == 4 && !panel.armKey() && panel.allOffKey() && panel.emergencyStopKey(),
        "four tiles; a simulation asks nothing: no ARM, ALL OFF and E-Stop");
  check(lcd->stateText(0) == "OFF" && lcd->statusText().isEmpty(), "all off at first, the status row empty");

  // a click switches, both ways, without a question
  QTest::mouseClick(lcd, Qt::LeftButton, {}, lcd->tileRect(1).center().toPoint());
  check(card->outputOn(1) && lcd->stateText(1) == "ON" && !question(&panel), "a click: on, no question");
  QTest::mouseClick(lcd, Qt::LeftButton, {}, lcd->tileRect(1).center().toPoint());
  check(!card->outputOn(1) && lcd->stateText(1) == "OFF", "again: off");

  // the keyboard: the arrows move the focus frame, Space switches
  lcd->setFocus();
  lcd->setCurrent(0);
  QTest::keyClick(lcd, Qt::Key_Right);
  QTest::keyClick(lcd, Qt::Key_Right);
  QTest::keyClick(lcd, Qt::Key_Space);
  check(lcd->current() == 2 && card->outputOn(2), "Right, Right, Space: relay 3 on");
  QTest::keyClick(lcd, Qt::Key_Down);
  check(lcd->current() == 2, "the last row: Down stays");
  QTest::keyClick(lcd, Qt::Key_Space);
  check(!card->outputOn(2), "Space again: off");

  // asked before on: a question, No leaves it off, Yes switches; off never asks
  card->setConfirm(true);
  check(panel.armKey() != nullptr, "the card asks: ARM");
  panel.activate(0);
  QMessageBox *box = question(&panel);
  check(box && box->text().contains("relay 1") && !card->outputOn(0), "on asks first: " + (box ? box->text() : QString()));
  if (box)
    box->button(QMessageBox::No)->click();
  check(!card->outputOn(0), "No: still off");
  panel.activate(0);
  box = question(&panel);
  if (box)
    box->button(QMessageBox::Yes)->click();
  check(card->outputOn(0), "Yes: on");
  panel.activate(0);
  check(!card->outputOn(0) && !question(&panel), "off: no question");
  // the emergency off closes the question: no Yes after it
  panel.activate(0);
  check(question(&panel) != nullptr, "asked again");
  check(!question(&panel)->isModal(), "the window takes clicks while it asks");
  panel.emergencyStopKey()->click();
  check(!question(&panel) && !card->outputOn(0), "E-Stop: the question gone, off");
  panel.activate(0);
  panel.activate(2);
  int asking = 0;
  for (const QMessageBox *b : panel.window()->findChildren<QMessageBox *>())
    asking += b->isVisible() ? 1 : 0;
  check(asking == 1 && question(&panel)->text().contains("relay 3"), "another question: the one before is gone");
  card->requestOutput(2, true);
  check(!question(&panel) && card->outputOn(2), "switched by an alarm meanwhile: nothing left to ask");
  card->requestOutput(2, false);
  // ARMed: no question; a relay told not to ask: none either
  panel.armKey()->click();
  check(card->armed() && lcd->statusText() == "ARM", "ARM in the status row");
  panel.activate(0);
  check(card->outputOn(0) && !question(&panel), "ARMed: on at once");
  card->requestOutput(0, false);
  card->setArmed(false);
  RelayCard::ChannelSettings lamp = card->settings(3);
  lamp.ask = false;
  card->setSettings(3, lamp);
  panel.activate(3);
  check(card->outputOn(3) && !question(&panel), "a relay not asked for: on at once");

  // exempted: ⊘, ALL OFF leaves it, E-Stop does not
  RelayCard::ChannelSettings fan = card->settings(1);
  fan.stays = true;
  fan.name = "Fan";
  card->setSettings(1, fan);
  card->setArmed(true);
  panel.activate(1);
  check(lcd->stateText(1) == "\u2298 ON" && lcd->statusText().contains("\u2298 1"), "exempted: ⊘ on the tile and in the status row");
  panel.allOffKey()->click();
  check(card->outputOn(1) && !card->outputOn(3), "ALL OFF: the fan stays, the lamp goes");
  panel.emergencyStopKey()->click();
  check(!card->outputOn(1), "E-Stop: the fan too");
}

void testLostWhileAsking()
{
  TestCard card;
  for (int ch = 0; ch < 2; ++ch)
    card.answer(ch, false);
  RelayFrontPanel panel(&card);
  panel.show();
  panel.activate(0);
  check(question(&panel) != nullptr, "asked");
  card.lose();
  check(!question(&panel), "the connection lost: the question gone");
}

void testLowWindow()
{
  // 9 relays where there is hardly room: E-Stop stays, the LCD is smaller
  SimRelayNode node;
  node.setCount(9);
  RelayFrontPanel panel(node.relayCard());
  panel.resize(300, 170);
  panel.show();
  QCoreApplication::processEvents();
  QToolButton *stop = panel.emergencyStopKey();
  const QRect key(stop->mapTo(&panel, QPoint()), stop->size());
  check(stop->isVisible() && stop->height() >= stop->sizeHint().height() && panel.rect().contains(key),
        QString("a low window: E-Stop whole and inside, %1 high at %2").arg(key.height()).arg(key.top()));
  check(panel.display()->height() >= 40 && !panel.display()->geometry().intersects(QRect(panel.emergencyStopKey()->parentWidget()->geometry())),
        QString("the LCD above it, %1 high").arg(panel.display()->height()));
  check(static_cast<QWidget &>(panel).minimumSizeHint().height() >= panel.display()->minimumSizeHint().height() + stop->sizeHint().height(),
        "the window's smallest height has room for both");
  panel.resize(300, 110);
  QCoreApplication::processEvents();
  check(stop->isVisible() && stop->height() >= stop->sizeHint().height(), "lower still: E-Stop is not folded away");
  panel.setFolded(true);
  check(!stop->isVisible(), "folded by hand: gone");
}

void testStates()
{
  TestCard card;
  card.silent = true;
  RelayFrontPanel panel(&card);
  panel.resize(600, 360);
  panel.show();
  RelayLcdWidget *lcd = panel.display();
  check(lcd->stateText(0) == "?", "never read: not known, not off");
  card.answer(0, false);
  check(lcd->stateText(0) == "OFF", "read: off");
  card.setArmed(true);
  panel.activate(0);
  check(lcd->blinking(0) && lcd->stateText(0) == "OFF", "sent, not confirmed: blinking, still off");
  card.answer(0, true);
  check(!lcd->blinking(0) && lcd->stateText(0) == "ON", "confirmed: on, steady");
  card.requestOutput(1, true);
  card.refuse(1, "relay stuck");
  check(lcd->stateText(1) == "ERR" && lcd->statusText().contains("ERR 1"), "failed: ERR on the tile and in the status row");
  lcd->grab();

  // the tile's menu: exempt, hide; one relay stays shown
  QMenu *menu = panel.makeTileMenu(0, &panel);
  check(menu && action(menu, "ui_relayStays") && action(menu, "ui_relayAsk")->isEnabled(), "a tile's menu");
  action(menu, "ui_relayStays")->toggle();
  check(card.settings(0).stays, "exempted by the menu");
  delete menu;
  menu = panel.makeTileMenu(2, &panel);
  action(menu, "ui_relayHide")->trigger();
  delete menu;
  check(!card.settings(2).shown && lcd->channelCount() == 2 && panel.channelOf(1) == 1, "hidden: one tile fewer");
  menu = panel.makeTileMenu(1, &panel);
  action(menu, "ui_relayHide")->trigger();
  delete menu;
  menu = panel.makeTileMenu(0, &panel);
  check(lcd->channelCount() == 1 && !action(menu, "ui_relayHide")->isEnabled(), "the last one cannot be hidden");
  delete menu;
}

void testSettings()
{
  SimRelayNodeEditor editor;
  editor.load("Bench relays", SimRelayNode());
  RelayChannelsEditor *rows = editor.relays();
  check(rows->rowCount() == 4 && !rows->askBox(0)->isEnabled(), "four rows; the card does not ask: per relay neither");
  editor.findChild<QCheckBox *>("ui_simRelayConfirm")->setChecked(true);
  check(rows->askBox(0)->isEnabled(), "the card asks: per relay too");
  rows->nameEdit(0)->setText("Pump");
  rows->staysBox(1)->setChecked(true);
  rows->askBox(2)->setChecked(false);
  editor.findChild<QSpinBox *>("ui_simRelayCount")->setValue(6);
  check(rows->rowCount() == 6 && rows->nameEdit(0)->text() == "Pump" && rows->staysBox(1)->isChecked(), "six: the rows as edited stay");
  for (int k = 0; k < 5; ++k)
    rows->shownBox(k)->setChecked(false);
  check(!rows->shownBox(5)->isEnabled(), "the last shown cannot be unticked");
  rows->shownBox(4)->setChecked(true);
  const std::unique_ptr<SimRelayNode> node = editor.node();
  RelayCard *card = node->relayCard();
  check(node->count() == 6 && card->confirm() && card->name(0) == "Pump" && card->settings(1).stays && !card->asksBeforeOn(2)
          && card->asksBeforeOn(4) && card->shownChannels() == QList<int>({ 4, 5 }) && editor.model() == "QtDMM Relay card",
        "the card as set: " + node->toJsonText());

  // the free height goes below the rows, the head stays on top
  RelayChannelsEditor tall;
  tall.load(card);
  tall.resize(500, 700);
  tall.show();
  check(tall.nameEdit(0)->y() < 80 && tall.nameEdit(5)->y() < 320,
        QString("a tall page: the rows at the top, %1 and %2").arg(tall.nameEdit(0)->y()).arg(tall.nameEdit(5)->y()));

  NodeDlg dlg(new SimRelayNodeEditor, "Relay card");
  dlg.show();
  const QStringList letters = MnemonicCheck::window(&dlg);
  check(letters.isEmpty(), "settings Alt letters: " + letters.join("; "));
}
}   // namespace

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  testGrid();
  testSmallTiles();
  testMessages();
  testHiddenOn();
  testOffWaiting();
  testClicks();
  testStates();
  testLowWindow();
  testLostWhileAsking();
  testSettings();
  if (failed == 0)
    qInfo() << "All relay panel tests passed.";
  else
    qWarning() << failed << "relay panel test(s) failed.";
  return failed == 0 ? 0 : 1;
}
