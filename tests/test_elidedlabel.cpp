// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ElidedLabel: a long text is cut to the room there is and all of it in the
// tooltip; in a status bar 700 pixels wide it leaves the emergency off,
// two progress bars and a red field beside it in the window.

#include <QApplication>
#include <QHelpEvent>
#include <QMainWindow>
#include <QProgressBar>
#include <QStatusBar>
#include <QToolButton>
#include <QToolTip>

#include "testutil.h"
#include "ui/elidedlabel.h"

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  const QString path = "Exported to /home/somebody/" + QString("a long folder name/").repeated(12) + "recording.csv";

  // as MainWindow has it: two fields, then what must stay in the window
  QMainWindow window;
  QStatusBar *bar = window.statusBar();
  auto *error = new ElidedLabel(bar);
  error->setFrameStyle(QFrame::Panel | QFrame::Sunken);
  bar->addWidget(error, 20);
  auto *info = new ElidedLabel(bar);
  bar->addWidget(info, 10);
  auto *warning = new ElidedLabel(bar);
  warning->setLeast(90);
  warning->setStyleSheet("background: #c82020; color: white; font-weight: bold; padding: 1px 6px;");
  bar->addPermanentWidget(warning);
  for (int i = 0; i < 2; ++i)
  {
    auto *progress = new QProgressBar(bar);
    progress->setMinimumWidth(60);
    progress->setMaximumWidth(140);
    bar->addPermanentWidget(progress);
  }
  auto *stop = new QToolButton(bar);
  stop->setText("E-Stop");
  bar->addPermanentWidget(stop);
  window.resize(700, 300);
  window.show();
  auto inside = [&] { return stop->isVisible() && bar->rect().contains(stop->geometry()); };
  auto settle = [] { waitFor([] { return false; }, 30); };

  error->setFullText("connected");
  settle();
  check(error->text() == "connected" && !error->elided() && inside(), "a short text as it is");
  error->setFullText(path);
  info->setFullText(path);
  settle();
  check(inside() && window.width() == 700, "700 px: the emergency off stays in the window");
  check(error->elided() && error->text().startsWith("Exported to") && error->fullText() == path && error->width() > 60,
        "the message is cut: " + error->text());
  warning->setFullText("NOT CONFIRMED OFF: " + path);
  settle();
  check(inside() && warning->width() >= 90 && warning->text().startsWith("NOT"), "with the red field too: " + warning->text());

  // a status message hides the fields, they come back as they were
  bar->showMessage(path, 100);
  settle();
  check(inside(), "a status message as well");
  check(waitFor([&] { return error->isVisible(); }, 2000) && error->elided(), "the fields are back");

  // all of it in the tooltip, with what is there besides, as plain text
  error->setFullText("<b>" + path);
  error->setToolTip("more of it");
  settle();
  const QPoint at = error->rect().center();
  QHelpEvent help(QEvent::ToolTip, at, error->mapToGlobal(at));
  QApplication::sendEvent(error, &help);
  check(QToolTip::text().contains("recording.csv") && QToolTip::text().contains("more of it") && QToolTip::text().contains("&lt;b&gt;"),
        "the tooltip: " + QToolTip::text());

  // room again
  info->clear();
  warning->clear();
  window.resize(4000, 300);
  settle();
  check(!error->elided() && error->text() == error->fullText(), "a wide window: all of it, " + QString::number(error->width()) + " of " + QString::number(error->sizeHint().width()));
  error->clear();
  check(error->text().isEmpty() && error->fullText().isEmpty(), "cleared");

  if (failed == 0)
    qInfo() << "All elided label tests passed.";
  return failed == 0 ? 0 : 1;
}
