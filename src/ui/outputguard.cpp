// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/outputguard.h"

#include <QApplication>
#include <QEventLoop>
#include <QKeyEvent>
#include <QPointer>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>

#include <algorithm>

#include "core/applog.h"
#include "core/outputdevice.h"
#include "core/outputregistry.h"
#include "core/relaycard.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/noderunner.h"
#include "service/scpiserver.h"
#include "service/scriptservice.h"
#include "service/servicehost.h"
#include "ui/controlbar.h"
#include "ui/elidedlabel.h"

namespace
{
/// Ctrl+Pause, the emergency off, in whatever window of QtDMM the key comes,
/// also a modal dialog or a menu. (A native file dialog is not QtDMM's.)
class EmergencyKey : public QObject
{
public:
  EmergencyKey(std::function<void()> pressed, QObject *parent) : QObject(parent), m_pressed(std::move(pressed)) {}

protected:
  bool eventFilter(QObject *, QEvent *event) override
  {
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::ShortcutOverride)
      return false;
    const auto *key = static_cast<QKeyEvent *>(event);
    // with Ctrl the key is "Break": Cancel on Windows, no Qt key at all on
    // X11 and Wayland, only the keysym
    constexpr quint32 kXkPause = 0xff13, kXkBreak = 0xff6b;
    const quint32 native = key->nativeVirtualKey();
    if (!(key->modifiers() & Qt::ControlModifier)
        || (key->key() != Qt::Key_Pause && key->key() != Qt::Key_Cancel && native != kXkPause && native != kXkBreak))
      return false;
    event->accept();
    // the press comes to the window first, then to its widgets: taken once
    if (event->type() == QEvent::KeyPress && !key->isAutoRepeat())
      m_pressed();
    return true;
  }

private:
  std::function<void()> m_pressed;
};
}   // namespace

OutputGuard::OutputGuard(DeviceSession *session, QStatusBar *bar)
  : QObject(bar)
  , m_session(session)
  , m_bar(bar)
  , m_button(new QToolButton(bar))
  , m_warning(new ElidedLabel(bar))
{
  // the emergency off: red, at the right, while a device with outputs
  // (power supply, generator, load, relay card) is open; Ctrl+Pause from every window
  m_button->setObjectName("allOffButton");
  // the same word as on the fronts; "All off" there spares exempted relays
  m_button->setText(QCoreApplication::translate("PsuFrontPanel", "E-Stop"));
  m_button->setToolTip(tr("The emergency off (Ctrl+Pause): every output of all power supplies, generators, loads and "
                          "relay cards, also those set by a logic node and relays exempted from “All off”"));
  m_button->setStyleSheet(ControlBar::keyColour(QColor(0xc8, 0x20, 0x20), Qt::white)
                          + QStringLiteral(" QToolButton { font-weight: bold; padding: 1px 8px; }"));
  m_button->setVisible(OutputRegistry::instance().count() > 0);
  connect(m_button, &QToolButton::clicked, this, &OutputGuard::allOff);
  connect(&OutputRegistry::instance(), &OutputRegistry::changed, this,
          [this] { m_button->setVisible(OutputRegistry::instance().count() > 0); });
  // red until the device says so, or is closed: switched off at the device
  m_warning->setLeast(90);
  m_warning->setObjectName("offWarning");
  m_warning->setStyleSheet("background: #c82020; color: white; font-weight: bold; padding: 1px 6px;");
  m_warning->setToolTip(tr("This device did not answer that its output is off: switch it off at the device. QtDMM goes on "
                           "sending the command and takes this away when the device confirms it."));
  m_warning->hide();
  OutputRegistry *outputs = &OutputRegistry::instance();
  connect(outputs, &OutputRegistry::allOffLate, this, [this]
  {
    showPending();
    endMessage();   // not any more: the red field says it
  });
  connect(outputs, &OutputRegistry::allOffConfirmed, this, [this](int n)
  {
    m_warning->hide();
    m_warning->clear();
    // one that never says so is not claimed to be off
    if (const QStringList sent = namesOf(OutputRegistry::instance().unconfirming()); !sent.isEmpty())
      showMessage(tr("Off sent, not confirmed: %1").arg(sent.join(", ")), 10000);
    else
      showMessage(n == 1 ? tr("All outputs off") : tr("All outputs off, %1 devices").arg(n), 6000);
  });
  // the E-Stop on a device's card: said for that device
  connect(outputs, &OutputRegistry::stopConfirmed, this, [this](QObject *device)
  {
    const QString name = namesOf({ device }).value(0);
    if (OutputRegistry::instance().unconfirming().contains(device))
      showMessage(tr("Off sent, not confirmed: %1").arg(name), 10000);
    else
      showMessage(tr("%1: all outputs off").arg(name), 6000);
  });
  connect(outputs, &OutputRegistry::switchedOn, this, [this] { endMessage(); });
  // one of several confirmed, closed or switched on again: no longer named
  auto refresh = [this]
  {
    if (!m_warning->isHidden())
      showPending();
  };
  connect(outputs, &OutputRegistry::changed, this, refresh);
  connect(outputs, &OutputRegistry::offPendingChanged, this, refresh);
  // what a SCPI client that left had switched on: also said to be off only once it is
  const ScpiServer *scpi = session->host()->scpi();
  connect(scpi, &ScpiServer::remoteOutputsGoing, this, [this](int n)
          { showMessage(tr("A script disconnected: switching %n output(s) it switched on off ...", nullptr, n), 8000, true); });
  connect(scpi, &ScpiServer::remoteOutputsOff, this, [this](int n)
  {
    if (m_remote)   // not over what the emergency off said meanwhile
      showMessage(tr("A script disconnected: %n output(s) it switched on are off", nullptr, n), 8000, true);
  });
  connect(scpi, &ScpiServer::remoteOutputsLate, this, [this]
  {
    showPending();
    endMessage();
  });
  connect(scpi, &ScpiServer::scriptsStopped, this, [this](int n)
          { Q_EMIT scriptsStopped(tr("Emergency off: %n script(s) stopped", nullptr, n)); });
  // no shortcut: Qt blocks those of a window behind a modal dialog (R26-08)
  qApp->installEventFilter(new EmergencyKey([this] { allOff(); }, this));
}

void OutputGuard::allOff()
{
  // a script in a loop would switch on again: it ends too, and until it has
  // it may switch off only
  ScriptService *scripts = m_session->host()->scripts();
  const int running = int(scripts->running().size());
  m_session->host()->scpi()->revokeOutputs();
  if (OutputRegistry::instance().count() > 0)
    m_session->host()->scpi()->lockRemote();   // nor may a client in the network
  scripts->stopAll();
  if (OutputRegistry::instance().allOff() > 0 && !OutputRegistry::instance().offPending().isEmpty())
    showMessage(tr("Switching all outputs off ..."), 6000);
  if (running > 0)
    Q_EMIT scriptsStopped(tr("Emergency off: %n script(s) stopped", nullptr, running));
}

bool OutputGuard::waitUntil(const std::function<bool()> &done, int ms)
{
  if (done())
    return true;
  QEventLoop loop;
  QTimer look, timeout;
  QObject::connect(&look, &QTimer::timeout, &loop, [&] { if (done()) loop.quit(); });
  QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
  timeout.setSingleShot(true);
  look.start(20);
  timeout.start(ms);
  loop.exec(QEventLoop::ExcludeUserInputEvents);
  return done();
}

QStringList OutputGuard::offBeforeClose(const QList<MeterController *> &devices, bool everyOne)
{
  struct Asked
  {
    QString name;
    QPointer<OutputDevice> device;
    bool pending() const { return device && device->offPending(); }
  };
  QList<Asked> asked;
  for (const MeterController *ctl : devices)
  {
    OutputDevice *device = ctl->outputDevice();
    if (!device)
      continue;
    // one that is away and was off when last seen has nothing to confirm;
    // a hidden output that is on counts too (R31-05)
    const QList<int> shown = device->shownChannels();
    bool reach = false;
    for (int ch = 0; ch < device->channelCount() && !reach; ++ch)
      reach = device->offReaches(ch) && (device->outputOn(ch) || (shown.contains(ch) && device->isConnected(ch)));
    if (!reach)
      continue;
    asked << Asked{ ctl->deviceName(), device };
    device->allOff(everyOne);
  }
  waitUntil([&asked] { return std::none_of(asked.cbegin(), asked.cend(), [](const Asked &a) { return a.pending(); }); }, kWaitMs);
  QStringList names;
  for (const Asked &a : std::as_const(asked))
    if (a.pending() && !names.contains(a.name))
      names << a.name;
  return names;
}

QStringList OutputGuard::closeDevice(const QString &id, QList<int> *channels)
{
  // looked up each time: it may go while we wait
  auto pending = [this, &id]
  {
    const MeterController *ctl = m_session->controller("device:" + id);
    return ctl && ctl->offPending();
  };
  QStringList notOff;
  if (!waitUntil([&pending] { return !pending(); }, kWaitMs))
  {
    const MeterController *ctl = m_session->controller("device:" + id);
    notOff << ctl->deviceName();
    if (channels)
      *channels = ctl->offPendingChannels();
  }
  m_session->close(id);
  return notOff;
}

QStringList OutputGuard::endRemoteControl()
{
  ScriptService *scripts = m_session->host()->scripts();
  // an alarm that raises while we wait switches nothing on any more
  m_session->host()->scpi()->lockRemote();
  // a stopped script gets its time for `finally`, then it is ended
  scripts->stopAll();
  waitUntil([scripts] { return scripts->running().isEmpty(); }, 3000);
  m_session->host()->scpi()->releaseOutputs();
  // what an alarm switched on: nothing watches over it without QtDMM
  for (const MeterController *ctl : m_session->controllers())
    if (OutputDevice *device = ctl->outputDevice())
      for (int ch : device->onByAlarm())
        device->switchOff(ch);
  auto pending = [] { return OutputRegistry::instance().offPending(); };
  if (waitUntil([&pending] { return pending().isEmpty(); }, kWaitMs))
    return {};
  QStringList names;
  for (const QObject *device : pending())
    for (const MeterController *ctl : m_session->controllers())
      if (ctl->outputDevice() == device)
        names << ctl->deviceName();
  return names;
}

QStringList OutputGuard::onNames(const MeterController *ctl)
{
  const OutputDevice *device = ctl ? ctl->outputDevice() : nullptr;
  if (!device)
    return {};
  QStringList names;
  const QList<int> goingOff = ctl->offPendingChannels();
  const QList<int> shown = device->shownChannels();
  const auto *card = qobject_cast<const RelayCard *>(device);
  // every channel: one hidden while on goes on without QtDMM too, and it is
  // not on the front (R31-05, R31 B2)
  for (int ch = 0; ch < device->channelCount(); ++ch)
    if (device->outputOn(ch) && !goingOff.contains(ch))
    {
      const QString name = card ? card->name(ch) : tr("CH%1").arg(ch + 1);
      names << (shown.contains(ch) ? name : tr("%1 (hidden)").arg(name));
    }
  return names;
}

QStringList OutputGuard::namesOf(const QList<QObject *> &devices) const
{
  // the names as in the sidebar
  QStringList names;
  for (const QObject *device : devices)
    for (const MeterController *ctl : m_session->controllers())
      if (NodeRunner::outputsOf(ctl) == device)   // a simulated one's too
        names << ctl->deviceName();
  return names;
}

void OutputGuard::showMessage(const QString &text, int ms, bool remote)
{
  m_message = text;
  m_remote = remote;
  m_bar->showMessage(text, ms);
}

void OutputGuard::endMessage()
{
  if (!m_message.isEmpty() && m_bar->currentMessage() == m_message)
    m_bar->clearMessage();
}

void OutputGuard::showPending()
{
  // who has not said "off"
  const QStringList names = namesOf(OutputRegistry::instance().offPending());
  m_warning->setVisible(!names.isEmpty());
  const QString text = tr("NOT CONFIRMED OFF: %1").arg(names.join(", "));
  if (names.isEmpty())
    m_warning->clear();   // the next time it is logged again
  if (names.isEmpty() || text == m_warning->fullText())
    return;
  m_warning->setFullText(text);
  AppLog::warning("app", "outputs not confirmed off: " + names.join(", "));
}
