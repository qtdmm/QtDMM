// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/resultswidget.h"

#include "core/projectfolder.h"
#include "recording/resulttable.h"
#include "ui/views/resultplot.h"

#include <QAbstractTableModel>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSplitter>
#include <QStyle>
#include <QResizeEvent>
#include <QStandardPaths>
#include <QTableView>

/// The rows of a ResultTable for the view; rows come at the end only.
class ResultsModel : public QAbstractTableModel
{
public:
  ResultsModel(ResultTable *table, QObject *parent) : QAbstractTableModel(parent), m_table(table)
  {
    connect(table, &ResultTable::reset, this, [this] { beginResetModel(); endResetModel(); });
    connect(table, &ResultTable::rowAdded, this, [this](int row)
    {
      beginInsertRows({}, row, row);
      endInsertRows();
    });
  }

  int rowCount(const QModelIndex &parent = {}) const override
  {
    return parent.isValid() || !m_table ? 0 : m_table->rowCount();
  }
  int columnCount(const QModelIndex &parent = {}) const override
  {
    return parent.isValid() || !m_table ? 0 : int(m_table->columns().size());
  }
  QVariant data(const QModelIndex &index, int role) const override
  {
    if (!m_table || !index.isValid())
      return {};
    if (role == Qt::DisplayRole)
      return QString::number(m_table->row(index.row()).at(index.column()), 'g', 6);
    if (role == Qt::TextAlignmentRole)
      return int(Qt::AlignRight | Qt::AlignVCenter);
    return {};
  }
  QVariant headerData(int section, Qt::Orientation orientation, int role) const override
  {
    if (role != Qt::DisplayRole || !m_table)
      return {};
    if (orientation == Qt::Vertical)
      return section + 1;
    const QString unit = m_table->units().value(section);
    const QString name = m_table->columns().value(section);
    return unit.isEmpty() ? name : QString("%1 [%2]").arg(name, unit);
  }

private:
  QPointer<ResultTable> m_table;
};

ResultsWidget::ResultsWidget(ResultTable *table, QWidget *parent)
  : QWidget(parent)
  , m_table(table)
  , m_model(new ResultsModel(table, this))
  , m_view(new QTableView(this))
  , m_plot(new ResultPlot(this))
  , m_split(new QSplitter(Qt::Horizontal, this))
{
  setWindowTitle(tr("Results"));
  m_view->setModel(m_model);
  m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  m_view->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 4);
  // the newest row in sight while a script adds them
  connect(m_model, &QAbstractItemModel::rowsInserted, m_view, &QTableView::scrollToBottom);
  m_plot->setTable(table);
  m_split->addWidget(m_view);
  m_split->addWidget(m_plot);
  m_split->setStretchFactor(0, 1);
  m_split->setStretchFactor(1, 2);
  m_split->setChildrenCollapsible(false);
  // new columns: maybe another width for the table
  connect(m_model, &QAbstractItemModel::modelReset, this, &ResultsWidget::updateOrientation);
  auto *layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_split);
  for (QWidget *w : { static_cast<QWidget *>(m_view), static_cast<QWidget *>(m_plot) })
  {
    w->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(w, &QWidget::customContextMenuRequested, this,
            [this, w](const QPoint &pos) { Q_EMIT menuRequested(w->mapToGlobal(pos)); });
  }
}

Qt::Orientation ResultsWidget::orientation() const
{
  return m_split->orientation();
}

int ResultsWidget::tableWidth() const
{
  // a number as long as six digits, sign and exponent get, per column
  const int column = fontMetrics().horizontalAdvance(QStringLiteral("-0.00123456")) + 12;
  const int columns = qMax(1, m_model->columnCount());
  return m_view->verticalHeader()->sizeHint().width() + columns * column + m_view->frameWidth() * 2
         + m_view->style()->pixelMetric(QStyle::PM_ScrollBarExtent);
}

void ResultsWidget::resizeEvent(QResizeEvent *event)
{
  QWidget::resizeEvent(event);
  updateOrientation();
}

void ResultsWidget::updateOrientation()
{
  // side by side only with room for the whole table and a graph beside it
  static constexpr int kPlotMin = 280;
  const int needed = tableWidth();
  const Qt::Orientation want = width() >= needed + kPlotMin ? Qt::Horizontal : Qt::Vertical;
  // no minimum width: the window must stay free to get narrow
  if (want == m_split->orientation() && !m_split->sizes().contains(0))
  {
    if (want == Qt::Horizontal && m_split->sizes().value(0) < needed)
      m_split->setSizes({ needed, width() - needed });
    return;
  }
  m_split->setOrientation(want);
  // the graph gets the bigger part either way
  const int total = want == Qt::Horizontal ? width() : height();
  m_split->setSizes(want == Qt::Horizontal ? QList<int>{ needed, total - needed } : QList<int>{ total / 3, total - total / 3 });
}

void ResultsWidget::addMenuActions(QMenu *menu, const std::function<void()> &save)
{
  QAction *logX = menu->addAction(tr("Logarithmic &X axis"));
  logX->setCheckable(true);
  logX->setChecked(m_plot->logX());
  connect(logX, &QAction::toggled, m_plot, &ResultPlot::setLogX);
  QAction *logY = menu->addAction(tr("Logarithmic &Y axis"));
  logY->setCheckable(true);
  logY->setChecked(m_plot->logY());
  connect(logY, &QAction::toggled, m_plot, &ResultPlot::setLogY);
  menu->addSeparator();
  const bool empty = !m_table || m_table->isEmpty();
  QMenu *data = menu->addMenu(tr("D&ata"));
  if (save)
  {
    QAction *saveAction = data->addAction(QIcon::fromTheme("document-save"), tr("&Save (with picture)"), this, save);
    saveAction->setToolTip(tr("The table as CSV and the graph as a picture, into the project"));
    saveAction->setEnabled(!empty);
  }
  QAction *exportAction = data->addAction(QIcon::fromTheme("document-save-as"), tr("&Export..."), this, &ResultsWidget::exportTable);
  exportAction->setEnabled(!empty);
  QAction *clear = data->addAction(QIcon::fromTheme("edit-clear"), tr("Clear &table"), this, [this] { m_table->clear(); });
  clear->setEnabled(!empty);
}

QString ResultsWidget::fileBase() const
{
  QString base = !m_table || m_table->name().isEmpty() ? tr("results") : m_table->name();
  base.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  return base;
}

bool ResultsWidget::writeTable(const QString &file, QString *error) const
{
  return m_table && m_table->save(file, error);
}

void ResultsWidget::exportTable()
{
  if (!m_table)
    return;
  // into the open project's folder, as every save dialog
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  const ProjectFolder::Proposal where(QDir(dir).filePath(fileBase() + ".csv"), ProjectFolder::Analysis);
  const QString file = QFileDialog::getSaveFileName(this, tr("Export results"), where.path(),
                                                    tr("CSV (*.csv);;Excel (*.xlsx);;OpenDocument (*.ods)"));
  if (file.isEmpty())
    return;
  QString error;
  if (!m_table->save(file, &error))
    QMessageBox::warning(this, tr("Export results"), tr("Could not write %1: %2").arg(file, error));
}
