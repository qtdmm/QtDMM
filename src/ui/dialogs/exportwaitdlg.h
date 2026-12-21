// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDialog>

class QPushButton;
class QToolButton;
class RecordingExport;

/// Up while something waits for the export under way (quitting, Clear): how
/// far it is, and a key to cancel it. The window behind takes no clicks
/// meanwhile, so the emergency off is here too while outputs are open.
/// Closed only by its owner: Esc and the window's X do nothing.
class ExportWaitDialog : public QDialog
{
  Q_OBJECT
public:
  explicit ExportWaitDialog(RecordingExport *exporter, QWidget *parent = nullptr);
  void reject() override {}

  QPushButton *cancelKey() const { return m_cancel; }
  /// Shown while an output is open.
  QToolButton *emergencyStopKey() const { return m_stop; }

Q_SIGNALS:
  void emergencyOff();

protected:
  void closeEvent(QCloseEvent *event) override;

private:
  QPushButton *m_cancel;
  QToolButton *m_stop;
};
