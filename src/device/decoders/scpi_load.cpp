// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/scpi_load.h"

#include "device/decoders/scpi_psu.h"

static const bool registered = []() {
  DmmDecoder::addConfig({"Rigol", "DL3021 *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Rigol", "DL3021A *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Rigol", "DL3031 *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Rigol", "DL3031A *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1020X *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1020X-E *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1030X *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  DmmDecoder::addConfig({"Siglent", "SDL1030X-E *", "", 115200, FrameFormat::ScpiLoad, 8, 1, 1, 0, 10000, 0, 0, 0, "", "", 3});
  return true;
}();

ScpiLoad DecoderScpiLoad::loadOf(const QString &model)
{
  // the two makers' commands are the same as far as QtDMM goes
  ScpiLoad s;
  ScpiLoad::Channel ch;
  ch.name = QStringLiteral("CH1");
  ch.uMax = 150;
  if (model.contains(QLatin1String("DL30")))
  {
    // Rigol DL3000
    const bool big = model.contains(QLatin1String("DL3031"));
    ch.iMax = big ? 60 : 40;
    ch.pMax = big ? 350 : 200;
    ch.rMin = 0.08;   // the low range's, the high one starts at 2 Ohm
    ch.rMax = 15000;
    s.errors = true;
    s.regulation = ":SOUR:FUNC:MODE";
    s.regulationFixed = "FIX";
    s.statusQuery = ":STAT:QUES:COND?";
    // PS alone: over current and over power have bits of their own, the
    // third cause is the temperature
    s.trips = { { 4096, QStringLiteral("OVP") }, { 2, QStringLiteral("OCP") }, { 8, QStringLiteral("OPP") }, { 8192, QStringLiteral("OTP") } };
  }
  else
    ch.iMax = 30;   // Siglent: the ranges 5 A and 30 A, 36 V and 150 V; no SYST:ERR? in the guide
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
  return s;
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
