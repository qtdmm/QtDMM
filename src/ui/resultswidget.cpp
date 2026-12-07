// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/resultswidget.h"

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
      return QString::number(m_table->row(index.row()).at(index.column()), 'g', 8);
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
{
  setWindowTitle(tr("Results"));
  m_view->setModel(m_model);
  m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  m_view->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 4);
  // the newest row in sight while a script adds them
  connect(m_model, &QAbstractItemModel::rowsInserted, m_view, &QTableView::scrollToBottom);
  m_plot->setTable(table);
  auto *split = new QSplitter(Qt::Horizontal, this);
  split->addWidget(m_view);
  split->addWidget(m_plot);
  split->setStretchFactor(0, 1);
  split->setStretchFactor(1, 2);
  auto *layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(split);
  for (QWidget *w : { static_cast<QWidget *>(m_view), static_cast<QWidget *>(m_plot) })
  {
    w->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(w, &QWidget::customContextMenuRequested, this, [this, w](const QPoint &pos) { showMenu(w->mapToGlobal(pos)); });
  }
}

void ResultsWidget::showMenu(const QPoint &globalPos)
{
  QMenu menu(this);
  QAction *logX = menu.addAction(tr("Logarithmic &X axis"));
  logX->setCheckable(true);
  logX->setChecked(m_plot->logX());
  connect(logX, &QAction::toggled, m_plot, &ResultPlot::setLogX);
  QAction *logY = menu.addAction(tr("Logarithmic &Y axis"));
  logY->setCheckable(true);
  logY->setChecked(m_plot->logY());
  connect(logY, &QAction::toggled, m_plot, &ResultPlot::setLogY);
  menu.addSeparator();
  const bool empty = !m_table || m_table->isEmpty();
  QAction *exportAction = menu.addAction(QIcon::fromTheme("document-save-as"), tr("&Export..."), this, &ResultsWidget::exportTable);
  exportAction->setEnabled(!empty);
  QAction *clear = menu.addAction(QIcon::fromTheme("edit-clear"), tr("&Clear"), this, [this] { m_table->clear(); });
  clear->setEnabled(!empty);
  menu.exec(globalPos);
}

void ResultsWidget::exportTable()
{
  if (!m_table)
    return;
  QString base = m_table->name().isEmpty() ? tr("results") : m_table->name();
  base.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
  const QString file = QFileDialog::getSaveFileName(this, tr("Export results"), QDir(dir).filePath(base + ".csv"),
                                                    tr("CSV (*.csv);;Excel (*.xlsx);;OpenDocument (*.ods)"));
  if (file.isEmpty())
    return;
  QString error;
  if (!m_table->save(file, &error))
    QMessageBox::warning(this, tr("Export results"), tr("Could not write %1: %2").arg(file, error));
}
