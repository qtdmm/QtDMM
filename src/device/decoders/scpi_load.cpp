// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/scpi_load.h"

#include "device/decoders/scpi_psu.h"

static const bool registered = []() {
  DmmDecoder::addConfig({"Siglent", "SDL1020X *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1020X-E *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1030X *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1030X-E *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  return true;
}();

ScpiLoad DecoderScpiLoad::loadOf(const QString &model)
{
  Q_UNUSED(model);   // one guide for the series, the same ranges
  ScpiLoad s;
  ScpiLoad::Channel ch;
  ch.name = QStringLiteral("CH1");
  ch.iMax = 30;    // the ranges 5 A and 30 A, 36 V and 150 V
  ch.uMax = 150;
  s.channels << ch;
  s.measureVoltage = ":MEAS:VOLT:DC?";
  s.measureCurrent = ":MEAS:CURR:DC?";
  s.measurePower = ":MEAS:POW:DC?";
  s.mode = ":SOUR:FUNC";
  s.words = { "CURR", "VOLT", "RES", "POW" };
  s.setpoints = { ":SOUR:CURR:LEV:IMM", ":SOUR:VOLT:LEV:IMM", ":SOUR:RES:LEV:IMM", ":SOUR:POW:LEV:IMM" };
  s.inputQuery = ":SOUR:INP:STAT?";
  s.inputOn = ":SOUR:INP:STAT ON";
  s.inputOff = ":SOUR:INP:STAT OFF";
  return s;   // SYST:ERR? is not in the guide
}

DecoderScpiLoad::DecoderScpiLoad(FrameFormat::DataFormat df) : DecoderScpi(df, {}), m_load(loadOf({}))
{
  m_name = "ScpiLoad";
  setPlan(m_load.plan());
}

void DecoderScpiLoad::setModel(const QString &model)
{
  m_load = loadOf(model);
  setPlan(m_load.plan());
  m_voltages.clear();
}

std::optional<DmmDecoder::DmmResponse> DecoderScpiLoad::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(id);
  const auto result = DecoderScpiPsu::reading(m_load.channelCount(), !m_load.measurePower.isEmpty(), m_voltages, asked, line);
  if (result)
    m_result = *result;
  return result;
}
