// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "recording/resulttable.h"

#include "core/csvtext.h"
#include "core/projectfolder.h"
#include "recording/spreadsheet.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <QRegularExpression>
#include <QSaveFile>

ResultTable::ResultTable(QObject *parent)
  : QObject(parent)
{
}

void ResultTable::setColumns(const QStringList &specs)
{
  Q_EMIT aboutToReset();
  m_columns.clear();
  m_units.clear();
  m_rows.clear();
  static const QRegularExpression withUnit(R"(^\s*(.*?)\s*\[\s*(.*?)\s*\]\s*$)");
  for (const QString &spec : specs)
  {
    const QRegularExpressionMatch m = withUnit.match(spec);
    m_columns << (m.hasMatch() ? m.captured(1) : spec.trimmed());
    m_units << (m.hasMatch() ? m.captured(2) : QString());
  }
  // a new table: nothing of the last one's look stays
  m_logX = m_logY = false;
  const bool hadName = !m_name.isEmpty();
  m_name.clear();
  Q_EMIT reset();
  if (hadName)
    Q_EMIT nameChanged(m_name);
  Q_EMIT axesChanged();
}

void ResultTable::setLogX(bool on)
{
  if (on == m_logX)
    return;
  m_logX = on;
  Q_EMIT axesChanged();
}

void ResultTable::setLogY(bool on)
{
  if (on == m_logY)
    return;
  m_logY = on;
  Q_EMIT axesChanged();
}

void ResultTable::setName(const QString &name)
{
  if (name == m_name)
    return;
  m_name = name;
  Q_EMIT nameChanged(name);
}

bool ResultTable::addRow(const QList<double> &row)
{
  if (m_columns.isEmpty() || row.size() != m_columns.size())
    return false;
  m_rows << row;
  Q_EMIT rowAdded(int(m_rows.size()) - 1);
  return true;
}

void ResultTable::clear()
{
  Q_EMIT aboutToReset();
  m_rows.clear();
  Q_EMIT reset();
}

QStringList ResultTable::columnSpecs() const
{
  QStringList out;
  for (int i = 0; i < m_columns.size(); ++i)
    out << (m_units[i].isEmpty() ? m_columns[i] : QString("%1[%2]").arg(m_columns[i], m_units[i]));
  return out;
}

namespace
{
QStringList header(const QStringList &columns, const QStringList &units)
{
  QStringList out;
  for (int i = 0; i < columns.size(); ++i)
    out << (units[i].isEmpty() ? columns[i] : QString("%1 [%2]").arg(columns[i], units[i]));
  return out;
}

QString csvField(const QString &s)
{
  if (!s.contains(',') && !s.contains('"') && !s.contains('\n'))
    return s;
  return '"' + QString(s).replace('"', "\"\"") + '"';
}
}

QByteArray ResultTable::toCsv() const
{
  QStringList head;
  for (const QString &h : header(m_columns, m_units))
    head << csvField(CsvText::guarded(h));
  QByteArray out = head.join(',').toUtf8() + '\n';
  for (const QList<double> &row : m_rows)
  {
    QStringList cells;
    for (double v : row)
      cells << QString::number(v, 'g', 12);
    out += cells.join(',').toUtf8() + '\n';
  }
  return out;
}

bool ResultTable::save(const QString &path, QString *error) const
{
  if (const auto format = SpreadsheetWriter::formatForFile(path))
  {
    SpreadsheetWriter sheet(m_name.isEmpty() ? QStringLiteral("Results") : m_name.left(31));
    sheet.setHeader(header(m_columns, m_units));
    for (const QList<double> &row : m_rows)
    {
      QList<QVariant> cells;
      for (double v : row)
        cells << v;
      sheet.addRow(cells);
    }
    return sheet.write(path, *format, error);
  }
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(toCsv()) < 0 || !file.commit())
  {
    if (error)
      *error = file.errorString();
    return false;
  }
  return true;
}

QString ResultTable::saveToProject() const
{
  const QString project = ProjectFolder::current();
  if (project.isEmpty() || m_rows.isEmpty())
    return {};
  QString base = m_name.isEmpty() ? QStringLiteral("results %1").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm"))
                                  : m_name;
  base.replace(QRegularExpression(R"([/\\:*?"<>|])"), "_");
  const QDir dir(ProjectFolder::dirFor(project, ProjectFolder::Analysis));
  QString file = dir.filePath(base + ".csv");
  for (int n = 2; QFileInfo::exists(file); ++n)
    file = dir.filePath(QString("%1 %2.csv").arg(base).arg(n));
  return save(file) ? file : QString();
}
