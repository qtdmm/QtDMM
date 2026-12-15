// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>

#include "core/powersupply.h"
#include "ui/channelseditor.h"

/// The channels of a power supply in its settings (ChannelsEditor): the
/// voltage the knob may set (within the device's limits) and the knob's
/// steps, coarse and fine (Shift).
class PsuChannelsEditor : public ChannelsEditor
{
  Q_OBJECT
public:
  explicit PsuChannelsEditor(QWidget *parent = nullptr);

  /// The channels of @p supply with their settings.
  void    load(const PowerSupply *supply);
  /// The settings as edited, one per channel loaded.
  QList<PowerSupply::ChannelSettings> settings() const;
  /// settings() into @p supply.
  void    apply(PowerSupply *supply) const;

private:
  QList<PowerSupply::ChannelInfo> m_infos;   ///< of the channels loaded
};
