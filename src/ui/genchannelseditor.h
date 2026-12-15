// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>

#include "core/functiongenerator.h"
#include "ui/channelseditor.h"

/// The channels of a function generator in its settings (ChannelsEditor):
/// the highest amplitude and offset the knobs may set (to protect what is
/// connected; within the device's limits) and the steps of those two knobs,
/// coarse and fine (Shift).
class GenChannelsEditor : public ChannelsEditor
{
  Q_OBJECT
public:
  explicit GenChannelsEditor(QWidget *parent = nullptr);

  /// The channels of @p generator with their settings.
  void    load(const FunctionGenerator *generator);
  /// The settings as edited, one per channel loaded.
  QList<FunctionGenerator::ChannelSettings> settings() const;
  /// settings() into @p generator.
  void    apply(FunctionGenerator *generator) const;

private:
  QList<FunctionGenerator::ChannelInfo> m_infos;   ///< of the channels loaded
};
