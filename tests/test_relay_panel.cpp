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
  check(lcd->current() == 2, "one row: Down stays");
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
  testClicks();
  testStates();
  testSettings();
  if (failed == 0)
    qInfo() << "All relay panel tests passed.";
  else
    qWarning() << failed << "relay panel test(s) failed.";
  return failed == 0 ? 0 : 1;
}
