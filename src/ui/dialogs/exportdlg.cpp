// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/dialogs/exportdlg.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

#include "core/settings.h"
#include "recording/recordingfile.h"

// "every" or "grid"; before 27.1 only the CSV had the choice, as a format of its own
static const QString kRowsKey = QStringLiteral("Export/rows");
static const QString kOldEveryReading = QStringLiteral("csv-raw");
// the columns of the recording's CSV and spreadsheets left out (RecordingFile::Columns)
static const QString kColumnsKey = QStringLiteral("Export/columns-off");

namespace
{
// the columns as the dialog names them, in the order of Columns::ids()
QStringList columnTexts()
{
  return { ExportDlg::tr("&Timestamp (date and time)"), ExportDlg::tr("Time in &seconds since the start"),
           ExportDlg::tr("&Unit of each value (else in the header, without SI prefix)"),
           ExportDlg::tr("St&atus of each value (ok, OL, gap ...)"), ExportDlg::tr("&Limit test verdict"),
           ExportDlg::tr("&Meter states (HOLD, REL ...)"), ExportDlg::tr("Mar&ks and their notes") };
}

}

QList<QPair<QString, QString>> ExportDlg::formats(What what)
{
  switch (what)
  {
    case Recording:
      return { { "csv", tr("CSV") }, { "xlsx", tr("Excel (xlsx)") }, { "ods", tr("OpenDocument (ods)") },
               { RecordingFile::kSuffix, tr("QtDMM recording, with the marks") },
               { RecordingFile::kLabPlotProjectSuffix, tr("LabPlot project, with a graph") },
               { RecordingFile::kLabPlotSuffix, tr("CSV for LabPlot, numbers only") } };
    case Table:
      return { { "csv", tr("CSV") }, { "xlsx", tr("Excel (xlsx)") }, { "ods", tr("OpenDocument (ods)") } };
    case Picture:
      return { { "png", tr("PNG image") }, { "svg", tr("SVG vector graphics") }, { "pdf", tr("PDF") },
               { "jpg", tr("JPEG image") } };
  }
  return {};
}

ExportDlg::ExportDlg(What what, const QString &basket, Settings *cfg, QWidget *parent) :
  QDialog(parent),
  m_cfg(cfg)
{
  setWindowTitle(tr("Export"));
  auto *form = new QFormLayout;
  m_what = new QComboBox(this);
  m_what->addItem(tr("The recording"), Recording);
  m_what->addItem(tr("The readings table"), Table);
  m_what->addItem(tr("A picture of the graph"), Picture);
  m_what->setCurrentIndex(m_what->findData(what));
  form->addRow(tr("&What:"), m_what);
  m_format = new QComboBox(this);
  m_columnsButton = new QPushButton(tr("&Columns..."), this);
  m_columnsButton->setObjectName("ui_exportColumns");
  connect(m_columnsButton, &QPushButton::clicked, this, &ExportDlg::chooseColumns);
  m_columns = RecordingFile::Columns::fromLeftOut(m_cfg->getString(kColumnsKey));
  auto *formatRow = new QHBoxLayout;
  formatRow->addWidget(m_format, 1);
  formatRow->addWidget(m_columnsButton);
  // a label of its own: a row of a layout is no buddy, the "&" would show (C1)
  auto *formatLabel = new QLabel(tr("&Format:"), this);
  formatLabel->setBuddy(m_format);
  form->addRow(formatLabel, formatRow);
  // the recording: every reading at its time, or one row per step of the grid
  m_rows = new QComboBox(this);
  m_rows->setObjectName("ui_exportRows");
  m_rows->addItem(tr("Every reading"), QStringLiteral("every"));
  m_rows->addItem(tr("On the grid, averaged"), QStringLiteral("grid"));
  m_rows->setToolTip(tr("Every reading at its own time, as the graph shows it, or one row per step of the grid set in "
                        "Settings, Recording: the mean of the readings in it"));
  // a CSV chosen before was the one on the grid
  const QString format0 = m_cfg->getString(QString("Export/format-%1").arg(int(Recording)));
  m_rows->setCurrentIndex(m_rows->findData(m_cfg->getString(kRowsKey, format0 == QLatin1String("csv") ? "grid" : "every")));
  form->addRow(tr("&Rows:"), m_rows);
  // every device's values, or the graph's only
  m_values = new QComboBox(this);
  m_values->setObjectName("ui_exportValues");
  m_values->addItem(tr("All devices"), QStringLiteral("all"));
  m_values->addItem(tr("The values of this graph"), QStringLiteral("graph"));
  m_values->setToolTip(tr("This graph: the one used last. The main value of the recording is its time base and is "
                          "always written"));
  m_values->setCurrentIndex(qMax(0, m_values->findData(m_cfg->getString("Export/values", "all"))));
  form->addRow(tr("&Values:"), m_values);
  // a few words on the whole recording, at the head of the file
  m_note = new QPlainTextEdit(this);
  m_note->setObjectName("ui_exportNote");
  m_note->setTabChangesFocus(true);
  m_note->setFixedHeight(fontMetrics().lineSpacing() * 3 + 2 * m_note->frameWidth() + 8);
  m_note->setPlaceholderText(tr("e.g. Battery discharge, cell #47"));
  m_note->setToolTip(tr("A note on the whole recording: at the head of the CSV or the spreadsheet, in a QtDMM recording; "
                        "it stays with the recording for the next export"));
  form->addRow(tr("&Note:"), m_note);

  m_toBasket = new QRadioButton(tr("Into the &project"), this);
  m_toBasket->setEnabled(!basket.isEmpty());
  m_toBasket->setToolTip(basket.isEmpty() ? tr("No project is open") : QDir::toNativeSeparators(basket));
  m_toFile = new QRadioButton(tr("To a f&ile:"), this);
  m_file = new QLineEdit(this);
  m_file->setMinimumWidth(fontMetrics().horizontalAdvance('x') * 40);
  auto *browseButton = new QToolButton(this);
  browseButton->setIcon(QIcon::fromTheme("document-open"));
  browseButton->setToolTip(tr("Choose the file"));
  connect(browseButton, &QToolButton::clicked, this, &ExportDlg::browse);
  auto *fileRow = new QHBoxLayout;
  fileRow->addWidget(m_toFile);
  fileRow->addWidget(m_file, 1);
  fileRow->addWidget(browseButton);
  auto *where = new QVBoxLayout;
  where->addWidget(m_toBasket);
  where->addLayout(fileRow);
  form->addRow(tr("Where to:"), where);
  m_labPlot = new QCheckBox(tr("Then open in &LabPlot"), this);
  m_labPlot->setToolTip(tr("LabPlot (labplot.org) opens the recording as a project with a graph, for analysis: fits, "
                           "statistics, plots"));
  form->addRow(QString(), m_labPlot);

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  buttons->button(QDialogButtonBox::Ok)->setText(tr("&Export"));
  connect(buttons, &QDialogButtonBox::accepted, this, &ExportDlg::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  auto *layout = new QVBoxLayout(this);
  layout->addLayout(form);
  layout->addWidget(buttons);

  // the last choice; the view it was opened from decides what
  fillFormats();
  QString lastFormat = m_cfg->getString(QString("Export/format-%1").arg(int(what)));
  if (lastFormat == kOldEveryReading)
    lastFormat = QStringLiteral("csv");
  const int last = m_format->findData(lastFormat);
  if (last >= 0)
    m_format->setCurrentIndex(last);
  const bool basketLast = m_cfg->getBool("Export/to-basket", true);
  (basketLast && !basket.isEmpty() ? m_toBasket : m_toFile)->setChecked(true);
  // a project open: a file of it goes there too
  const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  const QString dir = !basket.isEmpty() ? basket : m_cfg->getString("Export/dir", documents);
  m_file->setText(QDir::toNativeSeparators(QDir(dir).filePath(tr("export"))));
  connect(m_file, &QLineEdit::textEdited, this, [this] { m_toFile->setChecked(true); });
  connect(m_what, &QComboBox::currentIndexChanged, this, &ExportDlg::fillFormats);
  // LabPlot opens its project: the one goes with the other
  m_labPlot->setChecked(what == Recording && m_cfg->getBool("Export/labplot", false)
                        && format() == QLatin1String(RecordingFile::kLabPlotProjectSuffix));
  m_labPlot->setEnabled(what == Recording);
  m_values->setEnabled(what == Recording);
  m_rows->setEnabled(what == Recording);
  connect(m_what, &QComboBox::currentIndexChanged, this, [this]
  {
    m_labPlot->setEnabled(this->what() == Recording);
    m_values->setEnabled(this->what() == Recording);
    m_rows->setEnabled(this->what() == Recording);
    if (this->what() != Recording)
      m_labPlot->setChecked(false);
  });
  connect(m_labPlot, &QCheckBox::toggled, this, [this](bool on)
  {
    if (on)
      m_format->setCurrentIndex(m_format->findData(QString(RecordingFile::kLabPlotProjectSuffix)));
  });
  connect(m_format, &QComboBox::currentIndexChanged, this, [this]
  {
    if (format() != QLatin1String(RecordingFile::kLabPlotProjectSuffix))
      m_labPlot->setChecked(false);
  });
  connect(m_format, &QComboBox::currentIndexChanged, this, &ExportDlg::updateNote);
  connect(m_what, &QComboBox::currentIndexChanged, this, &ExportDlg::updateNote);
  updateNote();
}

bool ExportDlg::hasColumns() const
{
  const QString f = format();
  return what() == Recording && (f == QLatin1String("csv") || f == QLatin1String("xlsx") || f == QLatin1String("ods"));
}

RecordingFile::Columns ExportDlg::columns() const
{
  return hasColumns() ? m_columns : RecordingFile::Columns();
}

void ExportDlg::setColumns(const RecordingFile::Columns &columns)
{
  m_columns = columns;
  updateNote();
}

void ExportDlg::chooseColumns()
{
  QDialog dlg(this);
  dlg.setWindowTitle(tr("Columns of the export"));
  auto *layout = new QVBoxLayout(&dlg);
  auto *about = new QLabel(tr("The values are always written. Without the timestamp, the time, the unit or the "
                              "status Import does not read the CSV back."), &dlg);
  about->setWordWrap(true);
  about->setObjectName("ui_exportColumnsAbout");
  // a width to wrap at, else its height is taken for a narrower one and the
  // last line is cut off (D1)
  about->setMinimumWidth(about->fontMetrics().averageCharWidth() * 45);
  layout->addWidget(about);
  const QStringList texts = columnTexts();
  const auto switches = RecordingFile::Columns::switches();
  QList<QCheckBox *> boxes;
  for (int i = 0; i < texts.size(); ++i)
  {
    auto *box = new QCheckBox(texts[i], &dlg);
    box->setObjectName("ui_exportColumn_" + RecordingFile::Columns::ids()[i]);
    box->setChecked(m_columns.*switches[i]);
    layout->addWidget(box);
    boxes << box;
  }
  // why OK is off (C3)
  auto *needTime = new QLabel(tr("The timestamp or the time is needed."), &dlg);
  needTime->setObjectName("ui_exportColumnsNeedTime");
  needTime->setVisible(false);
  layout->addWidget(needTime);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, &dlg);
  layout->addWidget(buttons);
  // the rows need a time: the timestamp or the seconds
  auto check = [&boxes, buttons, needTime, &dlg]
  {
    const bool time = boxes[0]->isChecked() || boxes[1]->isChecked();
    buttons->button(QDialogButtonBox::Ok)->setEnabled(time);
    if (needTime->isVisibleTo(&dlg) != !time)
    {
      needTime->setVisible(!time);
      dlg.adjustSize();   // the hint's line, nothing cut off (D1)
    }
  };
  for (QCheckBox *box : std::as_const(boxes))
    connect(box, &QCheckBox::toggled, &dlg, check);
  connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &dlg, [&boxes]
  {
    for (QCheckBox *box : std::as_const(boxes))
      box->setChecked(true);
  });
  connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  if (dlg.exec() != QDialog::Accepted)
    return;
  for (int i = 0; i < boxes.size(); ++i)
    m_columns.*switches[i] = boxes[i]->isChecked();
  updateNote();
}

void ExportDlg::updateNote()
{
  // LabPlot's files have numbers only; the readings table and a picture no note
  const QString f = format();
  m_note->setEnabled(what() == Recording && f != QLatin1String(RecordingFile::kLabPlotSuffix)
                     && f != QLatin1String(RecordingFile::kLabPlotProjectSuffix));
  // the columns of a CSV or spreadsheet; the button says which are left out
  m_columnsButton->setEnabled(hasColumns());
  QStringList out;
  const QStringList texts = columnTexts();
  const auto switches = RecordingFile::Columns::switches();
  for (int i = 0; i < texts.size(); ++i)
    if (!(m_columns.*switches[i]))
      out << QString(texts[i]).remove('&');
  m_columnsButton->setText(out.isEmpty() ? tr("&Columns...") : tr("&Columns (%n left out)...", nullptr, int(out.size())));
  // greyed: says why (C5)
  m_columnsButton->setToolTip(what() != Recording ? tr("Columns to choose for the recording only")
                              : !hasColumns()     ? tr("A QtDMM recording always has all columns, LabPlot's formats their own")
                              : out.isEmpty()     ? tr("Which columns the CSV or spreadsheet has: all")
                                                  : tr("Left out: %1").arg(out.join(", ")));
}

void ExportDlg::setNote(const QString &note)
{
  m_note->setPlainText(note);
}

QString ExportDlg::note() const
{
  return m_note->toPlainText().trimmed();
}

void ExportDlg::fillFormats()
{
  m_format->clear();
  for (const auto &[suffix, text] : formats(what()))
    m_format->addItem(text, suffix);
}

ExportDlg::What ExportDlg::what() const
{
  return static_cast<What>(m_what->currentData().toInt());
}

QString ExportDlg::format() const
{
  return m_format->currentData().toString();
}

bool ExportDlg::everyReading() const
{
  return what() == Recording && m_rows->currentData().toString() == QLatin1String("every");
}

bool ExportDlg::toBasket() const
{
  return m_toBasket->isChecked();
}

QString ExportDlg::file() const
{
  QString path = QDir::fromNativeSeparators(m_file->text().trimmed());
  if (path.isEmpty() || toBasket())
    return {};
  // the format decides the suffix ("x.labplot.csv" has two dots)
  if (!path.endsWith("." + format(), Qt::CaseInsensitive))
    path += "." + format();
  return path;
}

bool ExportDlg::openInLabPlot() const
{
  return m_labPlot->isChecked();
}

void ExportDlg::browse()
{
  const QString path = QFileDialog::getSaveFileName(this, tr("Export"), file().isEmpty() ? m_file->text() : file(),
                                                    QString("%1 (*.%2)").arg(m_format->currentText(), format()));
  if (path.isEmpty())
    return;
  m_file->setText(QDir::toNativeSeparators(path));
  m_toFile->setChecked(true);
}

void ExportDlg::accept()
{
  if (!toBasket() && file().isEmpty())
    return;
  if (!toBasket() && QFileInfo::exists(file())
      && QMessageBox::question(this, tr("Export"), tr("%1 exists already. Replace it?")
                                                     .arg(QDir::toNativeSeparators(file())))
           != QMessageBox::Yes)
    return;
  m_cfg->setString(QString("Export/format-%1").arg(int(what())), m_format->currentData().toString());
  m_cfg->setBool("Export/to-basket", toBasket());
  if (what() == Recording)
  {
    m_cfg->setString("Export/values", m_values->currentData().toString());
    m_cfg->setString(kRowsKey, m_rows->currentData().toString());
    m_cfg->setString(kColumnsKey, m_columns.leftOut());
  }
  if (what() == Recording)
    m_cfg->setBool("Export/labplot", openInLabPlot());
  if (!toBasket())
    m_cfg->setString("Export/dir", QFileInfo(file()).absolutePath());
  m_cfg->save();   // set only stages it, get reads the file
  QDialog::accept();
}

bool ExportDlg::graphValuesOnly() const
{
  return what() == Recording && m_values->currentData().toString() == QLatin1String("graph");
}
