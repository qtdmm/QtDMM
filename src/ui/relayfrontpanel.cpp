// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/relayfrontpanel.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QToolButton>

#include "core/outputregistry.h"
#include "ui/plaintext.h"
#include "ui/views/relaylcdwidget.h"

using SetState = OutputDevice::SetState;

RelayFrontPanel::RelayFrontPanel(RelayCard *card, QWidget *parent)
  : OutputFront(card, kSendInterval, parent)
  , m_card(card)
  , m_display(new RelayLcdWidget(this))
  , m_row(new QHBoxLayout(controls()))
{
  setDisplay(m_display);
  m_display->setMinimumHeight(40);   // the row below keeps its height, see foldsByItself()
  m_row->setContentsMargins(4, 0, 4, 0);
  m_row->setSpacing(8);
  connect(m_display, &RelayLcdWidget::tileActivated, this, &RelayFrontPanel::activate);
  connect(m_display, &RelayLcdWidget::tileRenameRequested, this, [this](int k) { rename(channelOf(k)); });
  if (m_card)
  {
    connect(m_card, &OutputDevice::armedChanged, this, &RelayFrontPanel::showArmed);
    connect(m_card, &OutputDevice::requestFailed, this, [this](int ch, const QString &error)
    {
      const QString text = tr("Relay %1 (%2): %3").arg(QString::number(ch + 1), m_card->name(ch), error);
      m_failures.insert(ch, text);
      Q_EMIT relayFailed(text);
    });
  }
  rebuild();
}

int RelayFrontPanel::channelOf(int k) const
{
  return k >= 0 && k < int(m_shown.size()) ? m_shown[k] : -1;
}

void RelayFrontPanel::rebuild()
{
  removeAllOffKey();
  while (QLayoutItem *item = m_row->takeAt(0))
  {
    delete item->widget();
    delete item;
  }
  m_arm = nullptr;
  m_emergencyStop = nullptr;
  m_shown.clear();
  if (!m_card)
    return;

  m_shown = m_card->shownChannels();
  QList<RelayLcdWidget::Tile> tiles;
  for (int ch : std::as_const(m_shown))
    tiles << RelayLcdWidget::Tile{ ch + 1, m_card->name(ch) };
  m_display->setTiles(tiles);
  m_display->setNoAck(!m_card->readsBack());

  if (hasTerminal())
    m_row->addWidget(makeTerminalKey(controls()));
  if (m_card->confirmOutputOn())
  {
    m_arm = makeArmKey(controls(), tr("ARM: a click switches a relay on without asking. Not kept: off again after "
                                      "disconnecting, the emergency off or another bench."));
    m_row->addWidget(m_arm);
  }
  m_row->addStretch(1);
  QToolButton *allOff = makeAllOffKey();
  allOff->setText(tr("All off"));
  allOff->setToolTip(plainText(tr("Every relay of this card shown off, but for those exempted in their menu")));
  m_row->addWidget(allOff);
  m_emergencyStop = makeEmergencyStopKey(controls());
  m_emergencyStop->setToolTip(plainText(tr("Every relay of this card off at once, the exempted ones too")));
  m_row->addWidget(m_emergencyStop);
  connect(m_emergencyStop, &QToolButton::clicked, this, [this]
  {
    if (m_card)
      OutputRegistry::instance().stop(m_card);
  });
  showArmed(m_card->armed());
  for (int ch : std::as_const(m_shown))
    showState(ch);
  sayHiddenOn();
}

void RelayFrontPanel::showArmed(bool armed)
{
  showArmKey(m_arm, armed);
  m_display->setArmed(armed);
}

void RelayFrontPanel::showState(int ch)
{
  if (!m_card)
    return;
  if (ch < 0)
  {
    for (int c : std::as_const(m_shown))
      showState(c);
    return;
  }
  if (m_failures.contains(ch) && m_card->state(ch).relay.state != SetState::Failed)
    Q_EMIT relayFailureOver(m_failures.take(ch));
  sayHiddenOn();
  const int k = int(m_shown.indexOf(ch));
  if (k < 0)
    return;
  const RelayCard::ChannelState st = m_card->state(ch);
  const RelayCard::ChannelSettings s = m_card->settings(ch);
  using State = RelayLcdWidget::State;
  m_display->setState(k, !st.connected || !st.known() ? State::Unknown : st.output ? State::On : State::Off);
  m_display->setPending(k, st.relay.state == SetState::Pending);
  m_display->setError(k, st.relay.state == SetState::Failed ? st.relay.error : QString());
  m_display->setExempt(k, s.stays);
  // an off asked while the card is away goes when it is back (R33 C1)
  m_display->setHeldBy(k, m_card->heldOffBy(ch));
  m_display->setOffWaiting(k, !st.connected && m_card->offPendingChannels().contains(ch));
}

void RelayFrontPanel::sayHiddenOn()
{
  // not on the front, but on: said in the status bar while it lasts (R31 B1)
  QStringList names;
  for (int ch = 0; m_card && ch < m_card->channelCount(); ++ch)
    if (!m_shown.contains(ch) && m_card->outputOn(ch))
      names << tr("relay %1 (%2)").arg(QString::number(ch + 1), m_card->name(ch));
  const QString text = names.isEmpty() ? QString()
                                       : tr("Hidden and on: %1. “Show all relays” in a relay's menu shows it again").arg(names.join(", "));
  if (text == m_hiddenOn)
    return;
  if (!m_hiddenOn.isEmpty())
    Q_EMIT relayFailureOver(m_hiddenOn);
  m_hiddenOn = text;
  if (!text.isEmpty())
    Q_EMIT relayFailed(text);
}

void RelayFrontPanel::activate(int k)
{
  const int ch = channelOf(k);
  if (!m_card || ch < 0)
    return;
  m_display->setCurrent(k);
  // off never asks; on asks unless ARMed or told not to
  if (m_card->state(ch).output)
  {
    m_card->requestOutput(ch, false);
    return;
  }
  if (m_card->needsStart())
  {
    askStart(ch);   // also ARMed: a wrong guess switches relays
    return;
  }
  if (!m_card->asksBeforeOn(ch) || m_card->armed())
  {
    m_card->requestOutput(ch, true, true);
    return;
  }
  auto *question = new QMessageBox(QMessageBox::Question, tr("Relay on"),
                                   plainText(tr("Switch relay %1 “%2” on?").arg(ch + 1).arg(m_card->name(ch))),
                                   QMessageBox::Yes | QMessageBox::No, window());
  question->setDefaultButton(QMessageBox::No);
  ask(ch, question, [this, ch](int answer)
  {
    if (answer == QMessageBox::Yes && m_card)
      m_card->requestOutput(ch, true, true);
  });
}

void RelayFrontPanel::askStart(int ch)
{
  auto *question = new QMessageBox(QMessageBox::Question, tr("Start the relay card"),
                                   plainText(tr("Switch relay %1 “%2” on? The other relays go off.\n\nWas the card "
                                                "plugged in just now? It does not say so itself.")
                                               .arg(ch + 1).arg(m_card->name(ch))),
                                   QMessageBox::Cancel, window());
  // no names in it, so its markup is safe
  question->setInformativeText(tr("<b>In doubt “Already running”.</b> A wrong “Just plugged in” switches relays on for a "
                                  "moment. Nothing clicks: plug the card in anew, connect again and choose “Just plugged in”."));
  QPushButton *fresh = question->addButton(tr("&Just plugged in"), QMessageBox::AcceptRole);
  QPushButton *running = question->addButton(tr("&Already running"), QMessageBox::AcceptRole);
  fresh->setObjectName("ui_relayFresh");
  running->setObjectName("ui_relayRunning");
  question->setDefaultButton(QMessageBox::Cancel);
  ask(ch, question, [this, ch, question, fresh, running](int)
  {
    const QAbstractButton *clicked = question->clickedButton();
    if (!m_card || (clicked != fresh && clicked != running))
      return;
    m_card->start(clicked == fresh);
    m_card->requestOutput(ch, true, true);
  });
}

void RelayFrontPanel::changeSettings(int ch, const std::function<void(RelayCard::ChannelSettings &)> &change)
{
  if (!m_card)
    return;
  RelayCard::ChannelSettings s = m_card->settings(ch);
  change(s);
  m_card->setSettings(ch, s);
}

void RelayFrontPanel::rename(int ch)
{
  if (!m_card || ch < 0)
    return;
  bool ok = false;
  const QString name = QInputDialog::getText(this, tr("Rename relay"),
                                             tr("Name of relay %1 (empty: %2):").arg(ch + 1).arg(m_card->ownName(ch)),
                                             QLineEdit::Normal, m_card->settings(ch).name, &ok);
  if (ok)
    changeSettings(ch, [&name](RelayCard::ChannelSettings &s) { s.name = name.trimmed(); });
}

QMenu *RelayFrontPanel::makeTileMenu(int k, QWidget *parent)
{
  const int ch = channelOf(k);
  if (!m_card || ch < 0)
    return nullptr;
  auto *menu = new QMenu(parent);
  const RelayCard::ChannelSettings s = m_card->settings(ch);
  menu->addSection(tr("Relay %1: %2").arg(ch + 1).arg(m_card->name(ch)));
  QAction *rename = menu->addAction(tr("&Rename..."));
  rename->setObjectName("ui_relayRename");
  connect(rename, &QAction::triggered, this, [this, ch] { this->rename(ch); });
  QAction *stays = menu->addAction(tr("&Exempt from “All off”"));
  stays->setObjectName("ui_relayStays");
  stays->setCheckable(true);
  stays->setChecked(s.stays);
  stays->setToolTip(tr("“All off” leaves it as it is (a fan); the emergency off switches it off all the same"));
  connect(stays, &QAction::toggled, this, [this, ch](bool on)
  {
    changeSettings(ch, [on](RelayCard::ChannelSettings &c) { c.stays = on; });
  });
  QAction *ask = menu->addAction(tr("&Ask before on"));
  ask->setObjectName("ui_relayAsk");
  ask->setCheckable(true);
  ask->setChecked(s.ask);
  ask->setEnabled(m_card->confirm());   // the card asks at all (its settings)
  connect(ask, &QAction::toggled, this, [this, ch](bool on)
  {
    changeSettings(ch, [on](RelayCard::ChannelSettings &c) { c.ask = on; });
  });
  QAction *hide = menu->addAction(tr("&Hide"));
  hide->setObjectName("ui_relayHide");
  // one stays shown; an on relay is switched off first (R31-01)
  hide->setEnabled(m_shown.size() > 1 && !m_card->outputOn(ch));
  hide->setToolTip(tr("Gone from the front, the values and “All off”; the settings show it again"));
  connect(hide, &QAction::triggered, this, [this, ch]
  {
    changeSettings(ch, [](RelayCard::ChannelSettings &c) { c.shown = false; });
  });
  // a real card has no table of its relays in its settings: back from here
  QAction *showAll = menu->addAction(tr("&Show all relays"));
  showAll->setObjectName("ui_relayShowAll");
  showAll->setEnabled(m_shown.size() < m_card->channelCount());
  connect(showAll, &QAction::triggered, this, [this]
  {
    for (int c = 0; m_card && c < m_card->channelCount(); ++c)
      changeSettings(c, [](RelayCard::ChannelSettings &s) { s.shown = true; });
  });
  return menu;
}

bool RelayFrontPanel::tileMenu(const QPoint &pos)
{
  const int k = m_display->tileAt(pos);
  QMenu *menu = makeTileMenu(k, this);
  if (!menu)
    return false;
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->popup(m_display->mapToGlobal(pos));
  return true;
}
