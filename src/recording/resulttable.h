// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QStringList>

/// The results a script sends back (QTDMM:RESult): named columns with
/// optional units and rows of numbers, one table per QtDMM. The results
/// window shows it as a table and an XY graph (column 1 against the rest).
class ResultTable : public QObject
{
  Q_OBJECT
public:
  explicit ResultTable(QObject *parent = nullptr);

  /// Starts a new table: "U[V]" is the column U in V. Rows, name and
  /// logarithmic axes go.
  void        setColumns(const QStringList &specs);
  void        setName(const QString &name);
  /// A row; false when its size does not match the columns.
  bool        addRow(const QList<double> &row);
  /// The rows go, the columns stay.
  void        clear();

  /// The graph's axes, as the script asks (QTDMM:RESult:AXIS:X:LOG).
  void        setLogX(bool on);
  void        setLogY(bool on);
  bool        logX() const { return m_logX; }
  bool        logY() const { return m_logY; }

  QString     name() const { return m_name; }
  QStringList columns() const { return m_columns; }
  QStringList units() const { return m_units; }
  /// The columns as given, "U[V]" or "U".
  QStringList columnSpecs() const;
  int         rowCount() const { return int(m_rows.size()); }
  const QList<double> &row(int i) const { return m_rows.at(i); }
  bool        isEmpty() const { return m_rows.isEmpty(); }

  /// The table as CSV (header "U [V]", '.' as decimal point).
  QByteArray  toCsv() const;
  /// Writes CSV, or a spreadsheet for .xlsx/.ods; false with @p error.
  bool        save(const QString &path, QString *error = nullptr) const;
  /// Keeps a table with rows as CSV in the open project's analysis folder
  /// (a free name: "<name> 2.csv"); the file, empty when nothing was written.
  QString     saveToProject() const;

Q_SIGNALS:
  /// The columns (and the rows) are new.
  void        reset();
  void        nameChanged(const QString &name);
  void        rowAdded(int index);
  void        axesChanged();
  /// Before the columns or the rows go: the moment to keep them.
  void        aboutToReset();

private:
  QString     m_name;
  bool        m_logX = false;
  bool        m_logY = false;
  QStringList m_columns;
  QStringList m_units;
  QList<QList<double>> m_rows;
};
