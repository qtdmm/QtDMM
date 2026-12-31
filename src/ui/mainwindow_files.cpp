// Copyright (c) 2001 Matthias Toussaint
// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// MainWindow: recordings, pictures and tables from and into files.

#include "ui/mainwindow.h"
#include "ui/mainwindow_p.h"

#include "core/photostore.h"
#include "core/projectfolder.h"
#include "core/safefile.h"
#include "core/sampletypes.h"
#include "core/settings.h"
#include "core/workspacefile.h"
#include "device/devicetype.h"
#include "recording/labplotlive.h"
#include "recording/recordingfile.h"
#include "recording/recordingstore.h"
#include "service/devicesession.h"
#include "service/metercontroller.h"
#include "service/profiles.h"
#include "ui/dialogs/exportdlg.h"
#include "ui/frontpanel.h"
#include "ui/graphdisplaygroups.h"
#include "ui/graphmodel.h"
#include "ui/graphview.h"
#include "ui/instancewidget.h"
#include "ui/labplot.h"
#include "ui/plaintext.h"
#include "ui/resultswidget.h"
#include "ui/views/basketwidget.h"
#include "ui/views/graphautofill.h"
#include "ui/views/graphwidget.h"
#include "ui/views/readingswidget.h"
#include "ui/views/resultplot.h"

#include <QMdiSubWindow>
#include <QProgressBar>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QtGui>
#include <QtWidgets>

#include <memory>

void MainWindow::loadIntoGraph(GraphView *view)
{
  if (const QString path = askRecordingPath(); !path.isEmpty())
    loadRecordingInto(view, path);
}

QString MainWindow::askRecordingPath()
{
  return QFileDialog::getOpenFileName(this, tr("Load recording"), m_wid->settings()->getString("QtDMM/LastUsesPath"),
                                      tr("Recordings (*.%1 *.csv *.txt);;All files (*)").arg(RecordingFile::kSuffix));
}

void MainWindow::loadRecordingInto(GraphView *view, const QString &path, const std::function<void(bool)> &done)
{
  m_wid->settings()->setString("QtDMM/LastUsesPath", QDir().absoluteFilePath(path));
  readRecording(view, path, done, {});
}

void MainWindow::readRecording(GraphView *view, const QString &path, const std::function<void(bool)> &done,
                               const std::function<void()> &failed)
{
  if (m_import->running())
  {
    // the one chosen last counts
    m_importNext = [this, graph = QPointer<GraphView>(view), path, done, failed]
    {
      if (graph)
        readRecording(graph, path, done, failed);
    };
    m_import->cancel();
    return;
  }
  m_import->start(path, [this, graph = QPointer<GraphView>(view), path, done, failed, recorded = m_running]
                        (const std::shared_ptr<const RecordingStore::Loaded> &loaded, const QString &error)
  {
    if (const auto next = std::exchange(m_importNext, {}))
    {
      if (done)
        done(false);
      return next();
    }
    // a recording begun meanwhile keeps its graph, as when it ends the look at a file
    const bool late = loaded && m_running && !recorded;
    const bool shown = loaded && graph && !late;
    if (shown)
      graph->showFile(*loaded, path);
    if (done)
      done(shown);
    if (late)
      Q_EMIT m_wid->error(tr("%1 is not shown: a recording was started meanwhile").arg(QFileInfo(path).fileName()));
    else if (!loaded && error.isEmpty())
      Q_EMIT m_wid->error(tr("Loading cancelled"));
    else if (!loaded)
    {
      // after the job has ended, so that "Load 0 %" is gone behind the box
      QTimer::singleShot(0, this, [this, failed, error]
      {
        if (failed)
          failed();
        else
          QMessageBox::warning(this, tr("Load recording"), plainText(error));
      });
    }
  });
  // a load or export cancelled before is over now
  if (const QString shown = m_error->fullText();
      shown == tr("Loading cancelled") || shown == InstanceWidget::tr("Export cancelled"))
    m_error->clear();
}

void MainWindow::importRecording()
{
  if (const QString path = askRecordingPath(); !path.isEmpty())
    importRecording(path);
}

GraphView *MainWindow::importGraph() const
{
  // the graph used last, else the first one
  return pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin);
}

void MainWindow::showImported(GraphView *view)
{
  for (QMdiSubWindow *win : graphWindows())
    if (graphViewOf(win) == view)
      showGraphWindow(win);
  // it is the one used now, so Record and Live follow its file
  setPictureGraph(view);
}

void MainWindow::importRecording(const QString &path, const std::function<void(bool)> &done)
{
  GraphView *view = importGraph();
  loadRecordingInto(view, path, [this, done, graph = QPointer<GraphView>(view)](bool shown)
  {
    if (shown && graph)
      showImported(graph);
    if (done)
      done(shown);
  });
}

namespace
{
/// A progress bar that says "Load 33 %" where there is room and else "33 %".
class FileBar : public QProgressBar
{
public:
  FileBar(const QString &format, QWidget *parent) : QProgressBar(parent), m_format(format)
  {
    fit();
    // narrow, two of them say only "33 %": which one, in the tooltip
    connect(this, &QProgressBar::valueChanged, this, [this](int value)
            { setToolTip(QString(m_format).replace(QStringLiteral("%p"), QString::number(value))); });
  }

protected:
  void resizeEvent(QResizeEvent *event) override
  {
    QProgressBar::resizeEvent(event);
    fit();
  }

private:
  void fit()
  {
    QString widest = m_format;
    widest.replace(QStringLiteral("%p"), QStringLiteral("100"));
    setFormat(fontMetrics().horizontalAdvance(widest) + 12 <= width() ? m_format : QStringLiteral("%p %"));
  }

  QString m_format;
};
}   // namespace

void MainWindow::addFileProgress(FileJob *job, const QString &text, const QString &cancelTip)
{
  auto *box = new QWidget(statusBar());
  box->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);   // else it takes the room of the fields a message hides
  auto *row = new QHBoxLayout(box);
  row->setContentsMargins(0, 0, 0, 0);
  auto *bar = new FileBar(text, box);
  bar->setRange(0, 100);
  bar->setMinimumWidth(60);   // two of them and the emergency off in a narrow window
  bar->setMaximumWidth(140);
  auto *cancel = new QToolButton(box);
  cancel->setAutoRaise(true);
  cancel->setIcon(QIcon::fromTheme(QStringLiteral("process-stop")));
  cancel->setToolTip(cancelTip);
  row->addWidget(bar);
  row->addWidget(cancel);
  box->hide();
  statusBar()->addPermanentWidget(box);
  connect(cancel, &QToolButton::clicked, job, &FileJob::cancel);
  connect(job, &FileJob::progressed, bar, &QProgressBar::setValue);
  // a small file is done before anybody could read it
  auto *soon = new QTimer(box);
  soon->setSingleShot(true);
  soon->setInterval(500);
  connect(soon, &QTimer::timeout, box, &QWidget::show);
  connect(job, &FileJob::runningChanged, box, [box, bar, soon](bool running)
  {
    bar->setValue(0);
    box->hide();
    if (running)
      soon->start();
    else
      soon->stop();
  });
}

void MainWindow::savePlotAs(GraphCommon *plot, const QString &name)
{
  const QPointer<GraphCommon> open(plot);   // it may go while the dialog is open
  const QString jpg = tr("JPEG image (*.jpg *.jpeg)"), svg = tr("Scalable vector graphics (*.svg)");
  QStringList filters{ tr("PNG image (*.png)"), jpg };
  if (plot->exportsSvg())
    filters << svg;
  QString filter = filters.first();
  const ProjectFolder::Proposal where(name + ".png", ProjectFolder::Images);
  QString path = QFileDialog::getSaveFileName(this, tr("Save image"), where.path(), filters.join(";;"), &filter);
  if (path.isEmpty() || !open)
    return;
  // a name typed without a suffix follows the chosen filter
  if (QFileInfo(path).suffix().isEmpty())
    path += filter == jpg ? ".jpg" : filter == svg ? ".svg" : ".png";
  if (!open->exportImageFile(path))
    QMessageBox::warning(this, tr("Save image"), tr("Could not save the image."));
}

void MainWindow::savePictureToProject(GraphCommon *plot, const QString &name)
{
  const QString png = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Images),
                                             stampedName(name) + ".png");
  if (!plot->exportImageFile(png))
    Q_EMIT m_wid->error(tr("Project: cannot write %1").arg(QDir::toNativeSeparators(png)));
  else
    Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(png).fileName()));
}

void MainWindow::resultsToProject()
{
  const QString csv = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Analysis),
                                             stampedName(m_results->fileBase()) + ".csv");
  QString error;
  if (!m_results->writeTable(csv, &error))
  {
    Q_EMIT m_wid->error(tr("Project: cannot write %1: %2").arg(QDir::toNativeSeparators(csv), error));
    return;
  }
  const QString png = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Images),
                                             QFileInfo(csv).completeBaseName() + ".png");
  if (!m_results->plot()->exportImageFile(png))
    Q_EMIT m_wid->error(tr("Project: cannot write %1").arg(QDir::toNativeSeparators(png)));
  else
    Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(csv).completeBaseName()));
}

// A workspace file (WorkspaceFile): the window's keys, the devices connected,
// a name, a description and a picture.
QString MainWindow::basketName(ProjectFolder::Kind kind, const QString &suffix) const
{
  // "recordings/2026-11-08 0714 Sim A.csv": sorts by time, the folder says what it is
  const QString device = m_session->lead() ? m_session->lead()->deviceName() : QString();
  QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HHmm") + (device.isEmpty() ? "" : " " + device);
  name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  return BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), kind), name + "." + suffix);
}

void MainWindow::graphToBasket()
{
  // the graph used last, else the first one
  graphToBasketOf(pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin));
}

void MainWindow::writeGraphRecording(GraphView *view, const QString &path, bool everyReading,
                                     const RecordingFile::Columns &columns, const std::function<void(bool)> &done)
{
  if (view->showsFile())
    m_wid->exportJob(fileJob(view, path, everyReading, columns), done);   // that recording, all its values
  else
    m_wid->writeRecordingTo(path, everyReading, view->model()->values(), columns, done);
}

std::optional<RecordingExport::Job> MainWindow::fileJob(const GraphView *view, const QString &path, bool everyReading,
                                                        const RecordingFile::Columns &columns)
{
  RecordingStore *store = view ? view->graph()->store() : nullptr;
  if (!store || store->count() == 0)
    return std::nullopt;
  QList<int> extras;
  for (int i = 0; i < store->extraCount(); ++i)
    extras << i;
  RecordingExport::Job job;
  job.snapshot = store->snapshot(everyReading, extras);
  job.path = path;
  job.columns = columns;
  job.add(store);
  return job;
}

void MainWindow::graphToBasketOf(GraphView *view)
{
  if (m_wid->exportBusy())
    return;
  const QString csv = basketName(ProjectFolder::Recordings, "csv");
  const QString png = BasketWidget::freeName(ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Images),
                                             QFileInfo(csv).completeBaseName() + ".png");
  // the picture now, of the same readings; gone again without the recording
  const bool pictured = view->graph()->exportImageFile(png);
  writeGraphRecording(view, csv, true, {}, [this, csv, png, pictured](bool ok)
  {
    if (!ok)
    {
      if (pictured)
        QFile::remove(png);
    }
    else if (!pictured)
      Q_EMIT m_wid->error(tr("Project: cannot write %1").arg(QDir::toNativeSeparators(png)));
    else
      Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(csv).completeBaseName()));
  });
}

// The dialog of a graph's picture, with its last place
void MainWindow::exportGraphImage(GraphView *view)
{
  auto word = [](const char *text) { return QCoreApplication::translate("GraphWidget", text); };
  Settings *cfg = m_wid->settings();
  const QFileInfo last(cfg->getString("QtDMM/LastImagePath"));
  const QStringList suffixes = { "svg", "pdf", "png", "jpg" };
  const QString suffix = suffixes.contains(last.suffix().toLower()) ? last.suffix().toLower() : "svg";
  const QString name = last.baseName().isEmpty() ? QString("graph") : last.absolutePath() + "/" + last.baseName();
  const QString svgFilter = word("Scalable vector graphics (*.svg)"), pdfFilter = word("PDF (*.pdf)"),
                pngFilter = word("PNG image (*.png)"), jpgFilter = word("JPEG image (*.jpg)");
  QString filter = suffix == "pdf" ? pdfFilter : suffix == "png" ? pngFilter : suffix == "jpg" ? jpgFilter : svgFilter;
  const ProjectFolder::Proposal where(name + "." + suffix, ProjectFolder::Images);
  QString path = QFileDialog::getSaveFileName(this, word("Export image"), where.path(),
                                              svgFilter + ";;" + pdfFilter + ";;" + pngFilter + ";;" + jpgFilter, &filter);
  if (path.isEmpty())
    return;
  // a name typed without a suffix follows the chosen filter
  if (!suffixes.contains(QFileInfo(path).suffix().toLower()))
    path += "." + QString(filter == pdfFilter ? "pdf" : filter == pngFilter ? "png" : filter == jpgFilter ? "jpg" : "svg");
  cfg->setString("QtDMM/LastImagePath", QDir().absoluteFilePath(path));
  if (!view->graph()->exportImageFile(path))
    Q_EMIT m_wid->error(word("Could not write %1").arg(QDir::toNativeSeparators(path)));
}

void MainWindow::exportDialog(int view)
{
  exportDialogFor(view, pictureGraph() ? pictureGraph() : graphViewOf(m_graphWin));
}

void MainWindow::exportDialogFor(int view, GraphView *graphView)
{
  // before the dialog is filled in for nothing
  if (view == ExportDlg::Recording && m_wid->exportBusy())
    return;
  ExportDlg dlg(static_cast<ExportDlg::What>(view), m_basket->folder(), m_wid->settings(), this);
  // the recording that is written (as writeGraphRecording(), writeRecordingTo()):
  // a file shown, else the leading meter's; its note to edit
  const GraphView *fileView = graphView && graphView->showsFile() ? graphView
                              : pictureGraph() && pictureGraph()->showsFile() ? pictureGraph() : nullptr;
  const QPointer<MeterController> lead = m_session->lead();
  // it may go while the dialog is open: a SCPI client closes its device
  const QPointer<RecordingStore> store = fileView ? fileView->graph()->store() : lead ? lead->recorder() : nullptr;
  if (store)
    dlg.setNote(store->note());
  if (dlg.exec() != QDialog::Accepted)
    return;
  if (store && dlg.what() == ExportDlg::Recording && dlg.note() != store->note())
    store->setNote(dlg.note());
  QString path = dlg.file();
  if (dlg.toBasket())
    path = basketName(dlg.what() == ExportDlg::Picture ? ProjectFolder::Images
                      : dlg.format() == QLatin1String(RecordingFile::kLabPlotProjectSuffix) ? ProjectFolder::Analysis
                                                        : ProjectFolder::Recordings, dlg.format());
  auto exported = [this, path, open = dlg.openInLabPlot()]
  {
    QString error;
    if (open && !LabPlot::open(path, m_wid->settings()->getString("Programs/labplot"), &error))
      Q_EMIT m_wid->error(error);
    else
      Q_EMIT m_wid->fileMessage(tr("Exported to %1").arg(QFileInfo(path).fileName()), path);
  };
  bool ok = false;
  QString error;
  switch (dlg.what())
  {
    case ExportDlg::Recording:
    {
      // in the background; says itself why not
      auto done = [exported](bool written)
      {
        if (written)
          exported();
      };
      if (graphView && (dlg.graphValuesOnly() || graphView->showsFile()))
        writeGraphRecording(graphView, path, dlg.everyReading(), dlg.columns(), done);
      else
        m_wid->writeRecordingTo(path, dlg.everyReading(), {}, dlg.columns(), done);
      return;
    }
    case ExportDlg::Table:
      ok = m_readings->log()->writeAny(path, &error);
      break;
    case ExportDlg::Picture:
      ok = graphView && graphView->graph()->exportImageFile(path);
      break;
  }
  if (ok)
    exported();
  else
    Q_EMIT m_wid->error(tr("Export failed: %1").arg(error.isEmpty() ? QDir::toNativeSeparators(path) : error));
}

void MainWindow::labPlotLive()
{
  const QString program = m_wid->settings()->getString("Programs/labplot");
  QString error;
  if (m_live && m_live->isRunning())   // again: the same project
  {
    if (!LabPlot::open(m_live->projectPath(), program, &error))
      Q_EMIT m_wid->error(error);
    return;
  }
  QPointer<MeterController> lead = m_session->lead();
  if (!lead || lead->recorder()->state() != RecordingStore::Record)
  {
    Q_EMIT m_wid->error(tr("Live in LabPlot: start a recording first"));
    return;
  }
  QString dir = ProjectFolder::dirFor(m_basket->folder(), ProjectFolder::Analysis);
  const bool inProject = !dir.isEmpty();
  if (!inProject)
  {
    dir = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath("QtDMM");
    QDir().mkpath(dir);
  }
  // "analysis/2026-11-09 1030 Sim A.csv" and ".lml" beside it, both new;
  // outside a project "... Sim A live.csv"
  QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HHmm") + " " + lead->deviceName();
  if (!inProject)
    name += " " + tr("live");
  name.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  QString base = name;
  auto taken = [&dir](const QString &b)
  {
    return QFileInfo::exists(QDir(dir).filePath(b + ".csv")) || QFileInfo::exists(QDir(dir).filePath(b + ".lml"));
  };
  for (int n = 2; taken(base); ++n)
    base = QString("%1 (%2)").arg(name).arg(n);
  if (m_live)
    m_live->deleteLater();
  m_live = new LabPlotLive([lead] { return lead ? lead->recording() : Recording(); },
                           [lead] { return lead && lead->recorder()->state() == RecordingStore::Record; }, this);
  connect(m_live, &LabPlotLive::stopped, this, [this, csv = QDir(dir).filePath(base + ".csv")]
  {
    if (m_live->writeFailed())
      Q_EMIT m_wid->error(tr("Live in LabPlot: cannot write %1, stopped").arg(QDir::toNativeSeparators(csv)));
    else
      Q_EMIT m_wid->error(tr("Live in LabPlot: the recording ended, the file has all of it"));
    updateRecorderActions();
  });
  const QString csv = QDir(dir).filePath(base + ".csv"), project = QDir(dir).filePath(base + ".lml");
  if (!m_live->start(csv, project, &error))
  {
    Q_EMIT m_wid->error(tr("Live in LabPlot: %1").arg(error));
    return;
  }
  if (!LabPlot::open(project, program, &error))
    Q_EMIT m_wid->error(error);
  else
    Q_EMIT m_wid->error(tr("Live in LabPlot: %1").arg(QDir::toNativeSeparators(csv)));
}

void MainWindow::tableToBasket()
{
  const QString csv = basketName(ProjectFolder::Recordings, "csv");
  QString error;
  if (!m_readings->log()->write(csv, &error))
    Q_EMIT m_wid->error(tr("Project: cannot write %1: %2").arg(QDir::toNativeSeparators(csv), error));
  else
    Q_EMIT m_wid->error(tr("Into the project: %1").arg(QFileInfo(csv).fileName()));
}
