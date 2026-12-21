// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/exportwaitdlg.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include "core/outputregistry.h"
#include "recording/recordingexport.h"
#include "ui/controlbar.h"

ExportWaitDialog::ExportWaitDialog(RecordingExport *exporter, QWidget *parent)
  : QDialog(parent), m_cancel(new QPushButton(tr("&Cancel export"), this)), m_stop(new QToolButton(this))
{
  setWindowTitle(tr("QtDMM: Export"));
  setWindowModality(Qt::ApplicationModal);
  auto *bar = new QProgressBar(this);
  bar->setRange(0, 100);
  bar->setValue(exporter->percent());
  bar->setMinimumWidth(300);
  connect(exporter, &RecordingExport::progressed, bar, &QProgressBar::setValue);

  // Enter, pressed for the question before, must not cancel
  m_cancel->setAutoDefault(false);
  connect(m_cancel, &QPushButton::clicked, this, [this, exporter]
  {
    exporter->cancel();
    m_cancel->setEnabled(false);
  });

  m_stop->setText(QCoreApplication::translate("PsuFrontPanel", "E-Stop"));
  m_stop->setToolTip(tr("Every output of all devices off at once (Ctrl+Pause)"));
  m_stop->setStyleSheet(ControlBar::keyColour(QColor(0xc8, 0x20, 0x20), Qt::white)
                        + QStringLiteral(" QToolButton { font-weight: bold; padding: 1px 8px; }"));
  OutputRegistry &outputs = OutputRegistry::instance();
  m_stop->setVisible(outputs.count() > 0);
  connect(&outputs, &OutputRegistry::changed, m_stop, [this] { m_stop->setVisible(OutputRegistry::instance().count() > 0); });
  connect(m_stop, &QToolButton::clicked, this, &ExportWaitDialog::emergencyOff);

  auto *keys = new QHBoxLayout;
  keys->addWidget(m_cancel);
  keys->addStretch(1);
  keys->addWidget(m_stop);
  auto *all = new QVBoxLayout(this);
  all->addWidget(new QLabel(tr("Writing the recording ..."), this));
  all->addWidget(bar);
  all->addLayout(keys);
}

void ExportWaitDialog::closeEvent(QCloseEvent *event)
{
  event->ignore();
}
