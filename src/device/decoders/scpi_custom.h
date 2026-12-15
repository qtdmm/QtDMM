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
/// Without a description (its file is gone) the plan is empty and nothing
/// is asked; MeterConnection does not open the port then.
class DecoderScpiCustom : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderScpiCustom(FrameFormat::DataFormat df) : DecoderScpi(df, {}) { m_name = "ScpiCustom"; }
  int pollInterval() const override { return m_description.interval; }
  void setModel(const QString &model) override;

protected:
  std::optional<DmmResponse> parseAnswer(const Asked &asked, const QString &line, int id) override;

private:
  /// The value @p v from the answer's @p fields into @p c; false when there
  /// is no number for it.
  bool fill(DmmChannel &c, int id, const ScpiDescription::Value &v, const QStringList &fields) const;

  ScpiDescription m_description;
  QList<QByteArray> m_functionQueries;             ///< the plan's first steps
  QHash<QByteArray, Scpi::Function> m_functions;   ///< their last answers
};
