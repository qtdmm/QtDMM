// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/scpi/decoderscpi.h"

/// An SCPI instrument QtDMM does not know yet ("Unknown SCPI instrument:
/// questions and answers, for a capture"): it asks nothing by itself and
/// reads no value. The capture window (CaptureDlg) asks its questions
/// through queueTerminal() and keeps each answer with its question; that
/// export is the start of a new decoder. A line the instrument sends unasked
/// is not kept.
class DecoderScpiCapture : public DecoderScpi
{
  Q_OBJECT
public:
  explicit DecoderScpiCapture(FrameFormat::DataFormat df) : DecoderScpi(df, {}) { m_name = "ScpiCapture"; }

protected:
  std::optional<DmmResponse> parseAnswer(const Asked &, const QString &, int) override { return std::nullopt; }
};
