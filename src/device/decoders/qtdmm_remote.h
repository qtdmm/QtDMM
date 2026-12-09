// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"
#include "core/sampletypes.h"

/// Another QtDMM as a device: the readings of a QtDMM instance (on this
/// computer or another) read from its SCPI server (Settings > Remote
/// control, port 5025 by default) - a second profile, a QtDMM next to the
/// meter on a Raspberry Pi. Read only: it asks and sets nothing else.
///
/// - `*IDN?` now and then: "QtDMM,QtDMM,0,<version>" (before 27.1 the model of
///   its meter in the second field); only the vendor counts. Another answer
///   (not a QtDMM) is shown as the error of every reading.
/// - `QTDMM:CHANnel:CATalog?` now and then: `<n>,"<port>","<unit>"` for
///   each value of the other QtDMM's meter - how many there are, what each
///   measures (PortKey::toString(): "voltage.ac") and its base unit
///   ("Ohm", "C"); empty strings before its first reading.
/// - `READ? (@1:<n>)` every round: all values in one answer, so they belong
///   to one moment. 9.91E+37 (no reading, stale) is a gap, ±9.9E+37 an
///   overload.
///
/// The values keep their ids: value 2 of the other meter is value 2 here.
class DecoderQtDMMRemote : public DecoderScpi
{
  Q_OBJECT
public:
  DecoderQtDMMRemote(FrameFormat::DataFormat df);

  /// The other QtDMM answers from its event loop at once.
  int pollInterval() const override { return 250; }

  /// The plan's steps.
  enum StepId { Read = 0, Catalog, Identify };

  /// The unit and mode code for the decoder of a catalog entry: @p port
  /// ("temperature", "voltage.ac") and the server's @p unit ("F", "Ohm").
  /// Public for the test.
  static std::pair<QString, QString> unitAndMode(const QString &port, const QString &unit);

protected:
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  void readCatalog(const QStringList &items);
  std::optional<DmmResponse> readValues(const QStringList &items);

  struct Value
  {
    QString unit;   ///< base unit in the decoders' spelling: "V", "Ohm", "C", "dF"
    QString mode;   ///< "AC", "DC", "DI", "BUZ", "TE" or empty
  };
  QList<Value> m_values;   ///< from the catalog, by value id
  QString m_notQtDMM;      ///< the *IDN? answer when it is not a QtDMM
};
