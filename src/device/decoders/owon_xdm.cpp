// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/owon_xdm.h"

#include <cmath>

#include "device/scpi/scpi.h"

// From libsigrok scpi-dmm (OWON XDM1041/2041) and HKJ's TestController
// (OwonXDM1041.txt, OwonXDM1241.txt); no device tried here, hence the "*".
static const bool registered = []() {
  DmmDecoder::addConfig({"OWON", "XDM1041 *", "", 115200, FrameFormat::OwonXDM, 8, 1, 1, 0, 55000, 0, 0, 0});
  DmmDecoder::addConfig({"OWON", "XDM1241 *", "", 115200, FrameFormat::OwonXDM, 8, 1, 1, 0, 55000, 0, 0, 0});
  DmmDecoder::addConfig({"OWON", "XDM2041 *", "", 115200, FrameFormat::OwonXDM, 8, 1, 1, 0, 55000, 0, 0, 0});
  return true;
}();

namespace
{
constexpr int kFunctionRounds = 4;
constexpr double kOverload = 1e9;
}   // namespace

DecoderOwonXDM::DecoderOwonXDM(FrameFormat::DataFormat df)
  : DecoderScpi(df, { { "FUNC?", {}, 0, kFunctionRounds, false, true }, { "MEAS1?" } })
{
  m_name = "OWON XDM";
}

QByteArray DecoderOwonXDM::keyRequest(const QString &key) const
{
  // the XDM wants the sensor named
  return key == QLatin1String("temp") ? QByteArrayLiteral("CONF:TEMP:RTD PT100") : functionCommand(key);
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonXDM::parseAnswer(const Asked &asked, const QString &line, int id)
{
  // FUNC? tells by its words ("VOLT AC", quoted or not), also without a question
  if (const Scpi::Function f = Scpi::function(line); f.isValid())
  {
    m_function = f;
    return std::nullopt;
  }
  if (asked.isValid() && asked.query != "MEAS1?")
    return std::nullopt;
  Scpi::Number n = Scpi::number(line);
  if (!m_function.isValid() || (n.kind != Scpi::Number::Kind::Value && n.kind != Scpi::Number::Kind::Overload))
    return std::nullopt;
  // 1E+9 and more: the overload, as libsigrok reads it
  if (std::abs(n.value) >= kOverload)
    n.kind = Scpi::Number::Kind::Overload;
  return reading(n, m_function, id);
}
