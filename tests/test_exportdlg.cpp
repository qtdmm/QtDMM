// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ExportDlg: formats per kind, where to, the last choice kept.

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QRadioButton>
#include <QTemporaryDir>

#include "core/settings.h"
#include "recording/recordingfile.h"
#include "ui/dialogs/exportdlg.h"
#include "ui/labplot.h"
#include "ui/mnemoniccheck.h"
#include "testutil.h"

int main(int argc, char **argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  Settings cfg("exportdlg", tmp.path());

  check(ExportDlg::formats(ExportDlg::Recording).size() == 6 && ExportDlg::formats(ExportDlg::Table).size() == 3
          && ExportDlg::formats(ExportDlg::Picture).first().first == "png", "formats of each kind");

  {
    // no basket: only a file; the format gives the suffix
    ExportDlg dlg(ExportDlg::Table, QString(), &cfg);
    auto *basket = dlg.findChildren<QRadioButton *>().first();
    check(!basket->isEnabled() && !dlg.toBasket(), "no basket open: a file");
    dlg.findChild<QLineEdit *>()->setText(tmp.path() + "/table");
    auto combos = dlg.findChildren<QComboBox *>();
    combos[1]->setCurrentIndex(1);   // xlsx
    check(dlg.what() == ExportDlg::Table && dlg.file() == tmp.path() + "/table.xlsx", "suffix from the format: " + dlg.file());
    dlg.accept();
  }
  {
    // the last format of the kind comes back; every reading is csv too
    ExportDlg dlg(ExportDlg::Table, tmp.path(), &cfg);
    check(dlg.format() == "xlsx", "last format kept: " + dlg.format());
    // a basket open: the file field is in it too, not in the last folder
    const auto edits = dlg.findChildren<QLineEdit *>();
    check(!edits.isEmpty() && QDir::fromNativeSeparators(edits.first()->text()).startsWith(tmp.path() + '/'),
          "file field in the basket: " + (edits.isEmpty() ? QString() : edits.first()->text()));
    auto combos = dlg.findChildren<QComboBox *>();
    combos[0]->setCurrentIndex(0);   // the recording
    auto *rows = dlg.findChild<QComboBox *>("ui_exportRows");
    check(rows && rows->isEnabled() && dlg.format() == "csv" && dlg.everyReading(), "every reading at first");
    if (rows)
      rows->setCurrentIndex(1);
    check(!dlg.everyReading(), "on the grid when chosen");
    check(!dlg.toBasket(), "a file was chosen last time");
    dlg.findChildren<QRadioButton *>().first()->setChecked(true);
    check(dlg.toBasket() && dlg.file().isEmpty(), "into the basket: no file");
  }

  {
    // the recording's values: all devices at first, this graph's kept as the
    // last choice; nothing for the table
    {
      ExportDlg dlg(ExportDlg::Recording, QString(), &cfg);
      auto *values = dlg.findChild<QComboBox *>("ui_exportValues");
      check(values && values->isEnabled() && !dlg.graphValuesOnly(), "values: all devices at first");
      if (values)
        values->setCurrentIndex(values->findData(QString("graph")));
      dlg.findChild<QLineEdit *>()->setText(tmp.path() + "/rec");
      dlg.accept();
    }
    ExportDlg again(ExportDlg::Recording, QString(), &cfg);
    check(again.graphValuesOnly(), "values: this graph's kept");
    ExportDlg table(ExportDlg::Table, QString(), &cfg);
    check(!table.graphValuesOnly() && !table.findChild<QComboBox *>("ui_exportValues")->isEnabled(),
          "values: not for the table");
    cfg.setString("Export/values", "all");
  }

  {
    // the choices of before 27.1: the CSV on the grid stays on it, the one
    // with every reading is the plain CSV now
    for (const auto &[format, every] : { std::pair(QString("csv"), false), std::pair(QString("csv-raw"), true), std::pair(QString("xlsx"), true) })
    {
      Settings old("exportold" + format, tmp.path());
      old.setString("Export/format-0", format);
      old.save();
      ExportDlg dlg(ExportDlg::Recording, QString(), &old);
      check(dlg.everyReading() == every && dlg.format() == (format == "xlsx" ? "xlsx" : "csv"), "before 27.1: " + format);
    }
  }
  {
    // LabPlot: the checkbox takes the format made for it, another format drops it
    ExportDlg dlg(ExportDlg::Recording, QString(), &cfg);
    auto *labPlot = dlg.findChild<QCheckBox *>();
    auto *fileEdit = dlg.findChild<QLineEdit *>();
    labPlot->setChecked(true);
    check(dlg.openInLabPlot() && dlg.format() == "lml", "LabPlot: its project " + dlg.format());
    fileEdit->setText(tmp.filePath("rec"));
    check(dlg.file() == tmp.filePath("rec.lml"), "the project's suffix: " + dlg.file());
    auto combos = dlg.findChildren<QComboBox *>();
    combos[1]->setCurrentIndex(combos[1]->findData(QString("labplot.csv")));
    check(!dlg.openInLabPlot(), "the CSV for LabPlot: not opened");
    check(dlg.file() == tmp.filePath("rec.labplot.csv"), "two dots: " + dlg.file());
    fileEdit->setText(tmp.filePath("rec.labplot.csv"));
    check(dlg.file() == tmp.filePath("rec.labplot.csv"), "not twice: " + dlg.file());
    labPlot->setChecked(true);
    fileEdit->setText(tmp.filePath("rec"));
    dlg.accept();
    combos[1]->setCurrentIndex(0);
    check(!dlg.openInLabPlot(), "another format: no LabPlot");
    combos[0]->setCurrentIndex(1);   // the table
    check(!labPlot->isEnabled(), "only for the recording");
  }
  {
    ExportDlg dlg(ExportDlg::Recording, QString(), &cfg);
    check(dlg.openInLabPlot(), "LabPlot kept as last choice");
  }
  {
    // the note: shown to edit, trimmed, only for the recording outside LabPlot's formats
    ExportDlg dlg(ExportDlg::Recording, QString(), &cfg);
    auto *note = dlg.findChild<QPlainTextEdit *>("ui_exportNote");
    check(note != nullptr, "a note field");
    dlg.setNote("Cell #47");
    check(note && note->toPlainText() == "Cell #47", "the recording's note shown");
    if (note)
      note->setPlainText("  Cell #48 \n");
    check(dlg.note() == "Cell #48", "the note as edited, trimmed");
    auto *format = dlg.findChildren<QComboBox *>()[1];
    format->setCurrentIndex(format->findData(QString(RecordingFile::kLabPlotSuffix)));
    check(note && !note->isEnabled(), "a CSV for LabPlot: no note");
    format->setCurrentIndex(format->findData(QString("xlsx")));
    check(note && note->isEnabled(), "a spreadsheet: the note");
    dlg.findChildren<QComboBox *>()[0]->setCurrentIndex(1);   // the readings table
    check(note && !note->isEnabled(), "the readings table: no note");
  }
  {
    // the columns: for the CSV and spreadsheets of the recording, kept
    ExportDlg dlg(ExportDlg::Recording, QString(), &cfg);
    auto *button = dlg.findChild<QPushButton *>("ui_exportColumns");
    auto *format = dlg.findChildren<QComboBox *>()[1];
    format->setCurrentIndex(format->findData(QString("csv")));
    check(button && button->isEnabled() && dlg.columns().complete(), "columns: all at first, the button there");
    dlg.setColumns(RecordingFile::Columns::fromLeftOut("unit,status"));
    check(!dlg.columns().unit && button && button->text().contains("2"), "two left out: " + (button ? button->text() : QString()));
    format->setCurrentIndex(format->findData(QString(RecordingFile::kSuffix)));
    check(button && !button->isEnabled() && dlg.columns().complete(), "a QtDMM recording: all columns");
    format->setCurrentIndex(format->findData(QString("ods")));
    dlg.findChild<QLineEdit *>()->setText(tmp.path() + "/cols");
    dlg.findChildren<QRadioButton *>()[1]->setChecked(true);
    dlg.accept();
    ExportDlg again(ExportDlg::Recording, QString(), &cfg);
    check(again.columns().leftOut() == "unit,status", "kept for the next time: " + again.columns().leftOut());
    // its Alt letters: none twice, no label showing its & (C1)
    again.show();
    const QStringList letters = MnemonicCheck::window(&again);
    check(letters.isEmpty(), "export dialog Alt letters: " + letters.join("; "));
    // the columns' own dialog: its letters, and why OK is off (C3, C4)
    QStringList inner;
    bool hint = false;
    bool aboutWhole = false;
    QTimer::singleShot(0, &again, [&inner, &hint, &aboutWhole]
    {
      QWidget *open = QApplication::activeModalWidget();
      if (!open)
        return;
      inner = MnemonicCheck::window(open);
      for (QCheckBox *box : open->findChildren<QCheckBox *>())
        if (box->objectName() == "ui_exportColumn_timestamp" || box->objectName() == "ui_exportColumn_time")
          box->setChecked(false);
      auto *needTime = open->findChild<QLabel *>("ui_exportColumnsNeedTime");
      hint = needTime && needTime->isVisibleTo(open);
      // the text above as high as its lines need at its width (D1)
      QApplication::processEvents();
      auto *about = open->findChild<QLabel *>("ui_exportColumnsAbout");
      aboutWhole = about && about->height() >= about->heightForWidth(about->width());
      static_cast<QDialog *>(open)->reject();
    });
    if (auto *b = again.findChild<QPushButton *>("ui_exportColumns"))
    {
      format = again.findChildren<QComboBox *>()[1];
      format->setCurrentIndex(format->findData(QString("csv")));
      b->click();
    }
    check(inner.isEmpty(), "columns dialog Alt letters: " + inner.join("; "));
    check(hint, "no time: says why OK is off");
    check(aboutWhole, "the columns dialog's text not cut off");
    check(again.columns().leftOut() == "unit,status", "cancelled: the columns as they were");
  }
  // the program set is taken as it is, a missing one is none
  const QString exe = QCoreApplication::applicationFilePath();
  check(LabPlot::command("x.csv", exe) == QStringList({ exe, "x.csv" }), "the program set");
  check(LabPlot::command("x.csv", tmp.filePath("no-labplot")).isEmpty(), "a missing program: none");
  QString why;
  check(!LabPlot::open("x.csv", tmp.filePath("no-labplot"), &why) && !why.isEmpty(), "not found: says so");

  if (failed == 0)
    qInfo() << "All export dialog tests passed.";
  else
    qWarning() << failed << "export dialog test(s) failed.";
  return failed == 0 ? 0 : 1;
}
