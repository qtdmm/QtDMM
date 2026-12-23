// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// LoadFrontPanel and LoadLcdWidget on the simulated load: the mode keys
// send the mode and the knob follows it (range, unit), a turn is sent and
// shown as the setpoint, IN and E-Stop switch the input, EXT locks knob and
// keys; a load that asks gets ARM, one with two channels All IN off, a mode
// the channel lacks no key. The display's parts stay in their blocks.
// QTDMM_SHOT_DIR set: a picture of the front.

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QToolButton>

#include "core/electronicload.h"
#include "logic/simloadnode.h"
#include "logic/simpsunode.h"
#include "ui/psufrontpanel.h"
#include "ui/dialogs/simloadnodedlg.h"
#include "ui/loadfrontpanel.h"
#include "ui/mnemoniccheck.h"
#include "ui/rotaryknob.h"
#include "ui/views/loadlcdwidget.h"
#include "testutil.h"

namespace
{
using Mode = ElectronicLoad::Mode;
using Value = ElectronicLoad::Value;

/// Two channels without CP, asking before the input goes on.
class TwoLoads : public ElectronicLoad
{
public:
  TwoLoads()
  {
    channelsChanged();
    confirmValue(0, Value::Mode, int(Mode::CC));   // read back, as from a device
    confirmValue(1, Value::Mode, int(Mode::CC));
  }
  int channelCount() const override { return 2; }
  ChannelInfo channel(int ch) const override
  {
    ChannelInfo info;
    info.name = QStringLiteral("CH%1").arg(ch + 1);
    info.modes = 1 << int(Mode::CC) | 1 << int(Mode::CV) | 1 << int(Mode::CR);
    return info;
  }
  bool confirmOutputOn() const override { return true; }

protected:
  void sendValue(int ch, Value v, double value) override { confirmValue(ch, v, value); }
  void sendOutput(int ch, bool on) override { confirmOutput(ch, on); }
};

/// One that can be away: then nothing it is sent is confirmed.
class AwayLoad : public TwoLoads
{
public:
  void away(bool gone) { setConnected(!gone); }

protected:
  void sendOutput(int ch, bool on) override
  {
    if (isConnected(ch))
      confirmOutput(ch, on);
  }
};
}

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);

  {
    SimLoadNode node;
    ElectronicLoad *load = node.electronicLoad();
    LoadFrontPanel panel(load);
    panel.resize(520, 520);
    panel.show();
    RotaryKnob *knob = panel.knob(0);
    check(knob && panel.display()->channelCount() == 1, "one channel: one block, one knob");
    check(panel.modeKey(0, Mode::CC)->isChecked() && !panel.modeKey(0, Mode::CR)->isChecked()
            && knob->maximum() == SimLoadNode::kMaxCurrent,
          "CC at first, the knob for the current");
    check(panel.emergencyStopKey() && !panel.armKey() && !panel.allOffKey(), "one channel, simulated: E-Stop, no ARM");
    // one channel: its name on the LCD only (L4)
    bool tagShown = false;
    for (QLabel *l : panel.findChildren<QLabel *>())
      tagShown = tagShown || (l->text() == "CH1" && l->isVisibleTo(&panel));
    check(!tagShown, "one channel: no name tag below the LCD");
    // the mode keys: the mode sent, the knob for it
    panel.modeKey(0, Mode::CR)->click();
    check(load->state(0).mode() == Mode::CR && panel.modeKey(0, Mode::CR)->isChecked()
            && !panel.modeKey(0, Mode::CC)->isChecked() && knob->maximum() == SimLoadNode::kMaxResistance
            && knob->decades(),
          "CR: sent, its key pressed, the knob for ohms in decades");
    panel.modeKey(0, Mode::CV)->click();
    check(node.mode() == Mode::CV && knob->maximum() == SimLoadNode::kMaxVoltage, "CV: the knob for volts");
    // a turn: sent, on the LCD
    Q_EMIT knob->turned(10.5);
    check(waitFor([&node] { return node.setpoint(Mode::CV) == 10.5; }), "a turn sent: CV 10.5 V");
    check(panel.display()->text(0, 3) == "10.500", "the setpoint on the LCD: " + panel.display()->text(0, 3));
    // IN and E-Stop
    panel.inputKey(0)->click();
    check(node.input() && load->state(0).output, "IN: the input on, without a question (simulated)");
    node.evaluate(LogicNode::Context());
    check(panel.display()->text(0, 0) == "10.500" && panel.display()->text(0, 1) == "3.000",
          "U and I on the LCD: " + panel.display()->text(0, 0) + " " + panel.display()->text(0, 1));
    panel.emergencyStopKey()->click();
    check(!node.input(), "E-Stop: the input off");
    // set from outside: knob and keys locked
    int owner = 0;
    load->claimExternal(0, &owner, "Ramp");
    check(!knob->isEnabled() && !panel.modeKey(0, Mode::CC)->isEnabled() && knob->toolTip().contains("Ramp")
            && panel.modeKey(0, Mode::CC)->toolTip().contains("Ramp") && panel.modeKey(0, Mode::CP)->toolTip().contains("Ramp"),
          "EXT: knob and mode keys locked, by whom");
    load->releaseExternal(0, &owner);
    check(knob->isEnabled() && !knob->toolTip().contains("Ramp"), "released: the knob back with its tooltip");
    // the display's parts in their block
    bool inside = true;
    for (const LoadLcdWidget::Block &b : panel.display()->layout())
      for (const QRectF &r : { b.uText, b.iText, b.pText, b.setText, b.flags })
        inside = inside && b.cell.adjusted(-1, -1, 1, 1).contains(r);
    const LoadLcdWidget::Block b = panel.display()->layout().value(0);
    check(inside && !b.pText.intersects(b.setText) && b.uText.bottom() <= b.iText.top() + 1, "nothing outside or on top");
    if (const QString shots = qEnvironmentVariable("QTDMM_SHOT_DIR"); !shots.isEmpty())
    {
      panel.modeKey(0, Mode::CC)->click();
      Q_EMIT panel.knob(0)->turned(2);
      waitFor([&node] { return node.setpoint(Mode::CC) == 2; });
      panel.inputKey(0)->click();
      node.evaluate(LogicNode::Context());
      QApplication::processEvents();
      panel.grab().save(QDir(shots).filePath("load_panel.png"));
    }
  }

  {
    // a window too low for the controls: folded by itself, their room still asked for (L1)
    SimLoadNode node;
    LoadFrontPanel low(node.electronicLoad());
    low.resize(400, 120);
    low.show();
    QApplication::processEvents();
    check(!low.controlsShown() && !low.isFolded() && low.controlsHeight() > 30,
          "too low: folded by itself, the controls' height asked for: " + QString::number(low.controlsHeight()));
    const QWidget &widget = low;
    const int wide = widget.minimumSizeHint().width();
    check(low.foldHeight() > 30 && low.foldHeight() < low.controlsHeight(), "the part that folds: all but the handle");
    low.setFolded(true);
    check(low.controlsHeight() < 30 && low.foldHeight() == 0, "folded by the person: only the handle");
    // folded by itself it keeps the controls' width, by the person not (R1)
    check(widget.minimumSizeHint().width() < wide,
          QString("folded by the person: narrower, %1 of %2").arg(widget.minimumSizeHint().width()).arg(wide));
  }
  {
    // the supply likewise: one channel, no name tag below the LCD (L4)
    SimPsuNode psuNode;
    PsuFrontPanel psu(psuNode.powerSupply());
    bool tag = false;
    for (QLabel *l : psu.findChildren<QLabel *>())
      tag = tag || (l->text() == "CH1" && l->isVisibleTo(&psu));
    check(!tag, "supply, one channel: no name tag below the LCD");
  }

  {
    TwoLoads load;
    LoadFrontPanel panel(&load);
    check(panel.display()->channelCount() == 2 && panel.allOffKey() && !panel.emergencyStopKey() && panel.armKey(),
          "two channels, asking: All IN off and ARM");
    check(panel.modeKey(0, Mode::CP)->isHidden() && !panel.modeKey(0, Mode::CR)->isHidden(), "no CP: no key for it");
    panel.armKey()->click();
    check(load.armed(), "ARM switches the load's ARM");
    panel.inputKey(1)->click();
    check(load.state(1).output, "ARMed: IN without a question");
    panel.allOffKey()->click();
    check(!load.state(1).output && !load.armed(), "All IN off: off, ARM off");
    // two channels: the name tags are there
    int tags = 0;
    for (QLabel *l : panel.findChildren<QLabel *>())
      tags += l->text().startsWith("CH") && l->isVisibleTo(&panel) ? 1 : 0;
    check(tags == 2, "two channels: two name tags");
    // a real load drawing asks before another mode (L2)
    panel.show();
    load.setArmed(true);
    panel.inputKey(0)->click();
    load.setArmed(false);
    panel.modeKey(0, Mode::CV)->click();
    QMessageBox *ask = nullptr;
    for (QWidget *w : QApplication::topLevelWidgets())
      if (auto *box = qobject_cast<QMessageBox *>(w); box && box->isVisible())
        ask = box;
    check(ask && load.state(0).mode() == Mode::CC && panel.modeKey(0, Mode::CC)->isChecked(),
          "input on: asked first, the mode as it was");
    if (ask)
      ask->button(QMessageBox::Yes)->click();
    check(load.state(0).mode() == Mode::CV, "yes: the mode changed");
    load.setArmed(true);
    panel.modeKey(0, Mode::CR)->click();
    check(load.state(0).mode() == Mode::CR, "ARMed: no question");
    // the emergency off closes a question: no Yes after it
    load.allOff();
    panel.inputKey(0)->click();
    auto asking = []
    {
      int n = 0;
      for (QWidget *w : QApplication::topLevelWidgets())
        n += qobject_cast<QMessageBox *>(w) && w->isVisible() ? 1 : 0;
      return n;
    };
    check(asking() == 1, "IN: asked");
    load.allOff();
    check(asking() == 0 && !load.state(0).output, "the emergency off: the question gone, off");
  }

  {
    // the settings: the source there and back, Alt letters once each
    SimLoadNode stored;
    stored.setSource({ 24, 0.2 });
    NodeDlg dlg(new SimLoadNodeEditor, "Electronic load");
    auto *editor = static_cast<SimLoadNodeEditor *>(dlg.editor());
    editor->load("Bench load", stored);
    std::unique_ptr<SimLoadNode> made = editor->node();
    check(made->source() == SimLoadNode::Source{ 24, 0.2 } && editor->name() == "Bench load"
            && editor->model() == "QtDMM Electronic load" && editor->valid(),
          "the settings: source, name, model");
    dlg.show();
    const QStringList letters = MnemonicCheck::window(&dlg);
    check(letters.isEmpty(), "settings Alt letters: " + letters.join("; "));
  }

  {
    // the display: what tripped in place of ERR, the load's own mode lit
    // where CC CV CR CP are - and not as an error
    LoadLcdWidget lcd;
    lcd.setChannels({ LoadLcdWidget::Channel{ "CH1", Qt::red } });
    lcd.resize(400, 260);
    lcd.show();
    check(lcd.lastFlag(0) == "SET" && lcd.modeFlag(0) == "CC", "the display at first: SET, CC");
    lcd.setChannelError(0, "OCP", "OCP");
    check(lcd.lastFlag(0) == "OCP", "tripped: OCP, not ERR: " + lcd.lastFlag(0));
    lcd.setChannelError(0, "out of range");
    check(lcd.lastFlag(0) == "ERR", "another error: ERR");
    lcd.setChannelError(0, QString(), "OCP");
    check(lcd.lastFlag(0) == "SET", "no error: SET, whatever the code");
    lcd.setMode(0, std::nullopt);
    lcd.setOtherMode(0, "LIST");
    check(lcd.modeFlag(0) == "LIST" && lcd.lastFlag(0) == "SET", "a list runs: LIST, no ERR");
    lcd.grab();   // painted with it
    lcd.setMode(0, LoadLcdWidget::Mode::CR);
    check(lcd.modeFlag(0) == "CR", "a mode set again: CR");
  }

  // R33 C1: IN while the load is away: the off waits, and says so
  {
    AwayLoad l;
    l.away(false);
    LoadFrontPanel front(&l);
    front.show();
    l.setArmed(true);
    check(l.requestOutput(0, true) && l.outputOn(0) && l.requestOutput(1, true) && l.outputOn(1), "away: both IN on first");
    l.away(true);
    QToolButton *in = front.inputKey(0);
    check(in && in->isEnabled(), "away: IN free while on");
    if (in)
    {
      in->click();
      check(l.offPending() && in->toolTip().contains("as soon as the device is back"), "away: the off waits, said: " + in->toolTip());
      // a second channel off while the first still waits: said as well
      if (QToolButton *in2 = front.inputKey(1))
      {
        in2->click();
        check(in2->toolTip().contains("as soon as the device is back"), "away: the second off waits, said too: " + in2->toolTip());
      }
      l.away(false);
      l.holdOff(0, "Alarm Empty");
      check(in->toolTip().contains("Alarm Empty"), "held off by an alarm: said on the key: " + in->toolTip());
      check(waitFor([&] { return !l.offPending() && !l.outputOn(0); }, 4000) && !in->toolTip().contains("device is back"),
            "back: the off went, the tooltip as before: " + in->toolTip());
    }
  }

  if (failed == 0)
    qInfo() << "All load panel tests passed.";
  else
    qWarning() << failed << "load panel test(s) failed.";
  return failed == 0 ? 0 : 1;
}
