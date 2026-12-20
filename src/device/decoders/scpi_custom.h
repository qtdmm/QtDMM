// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>

#include "device/scpi/decoderscpi.h"
#include "device/scpi/scpidescription.h"

/// An SCPI instrument by its JSON description (ScpiDescription, the folder
/// scpi-devices of the config directory): the questions are the file's, each
/// value has its place in the file as its id.
///
/// The questions for what is measured ("function": CONF?) go first and then
/// every 10th round, as DecoderScpiDmm asks. A bare number belongs to the
/// question sent last (DecoderScpi), so an instrument that takes longer for
/// an answer than two intervals needs a longer one in its file.
///
/// A key sends its command and then the file's "confirm", most often the
/// question for what is measured; with another one that question is the
/// plan's next.
///
/// A supply ("supply" instead of "values") has ScpiSupply's plan and
/// DecoderScpiPsu's readings; ScpiPowerSupply sets it.
///
/// A generator ("generator") has ScpiGenerator's plan and DecoderRigolDG's
/// readings; ScpiFunctionGenerator sets it.
///
/// A load ("load") has ScpiLoad's plan and the supplies' readings;
/// ScpiElectronicLoad sets it.
///
/// Without a description (its file is gone) the plan is empty and nothing
/// is asked; MeterConnection does not open the port then.
class DecoderScpiCustom : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderScpiCustom(FrameFormat::DataFormat df) : DecoderScpi(df, {}) { m_name = "ScpiCustom"; }
  int pollInterval() const override { return m_description.interval; }
  void setModel(const QString &model) override;
  /// By setModel()'s description; the two below by the model's, for a
  /// decoder only asked what a model has (ControlBar).
  QByteArray keyRequest(const QString &key) const override;
  bool hasKey(const QString &key, const QString &model) const override;
  QList<OwnKey> ownKeys(const QString &model) const override;

protected:
  int planChannels() const override;
  bool asksErrors() const override { return m_description.errors; }
  QByteArray keyReadBack() const override { return m_description.confirm; }
  int keySettleMs(const QString &key) const override;
  QByteArrayList startCommands() const override { return m_description.init; }
  int startSettleMs() const override { return m_description.initSettleMs; }
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  /// The value @p v from the answer's @p fields into @p c; false when there
  /// is no number for it.
  bool fill(DmmChannel &c, int id, const ScpiDescription::Value &v, const QStringList &fields) const;

  ScpiDescription m_description;
  QList<double> m_voltages;                        ///< a supply's, DecoderScpiPsu::reading()
  QHash<int, QString> m_amplitudeUnits;            ///< a generator's, DecoderRigolDG::reading()
  QList<QByteArray> m_functionQueries;             ///< the plan's first steps
  QHash<QByteArray, Scpi::Function> m_functions;   ///< their last answers
};
