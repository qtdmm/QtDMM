// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/scpi_dmm.h"

// The models libsigrok's scpi-dmm driver reads with CONF? and READ?/FETCH?
// (api.c); they replace the entries read through sigrok-cli.
static const bool registered = []() {
  DmmDecoder::addConfig({"Keysight", "34465A *", "", 9600, FrameFormat::ScpiDmm, 8, 1, 1, 0, 1000000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "34405A *", "", 9600, FrameFormat::ScpiDmm, 8, 1, 1, 0, 100000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "34410A *", "", 9600, FrameFormat::ScpiDmm, 8, 1, 1, 0, 1000000, 0, 0, 0});
  DmmDecoder::addConfig({"Agilent", "34460A *", "", 9600, FrameFormat::ScpiDmm, 8, 1, 1, 0, 1000000, 0, 0, 0});
  // RS-232: 9600 baud, 8 bits, no parity, 2 stop bits
  DmmDecoder::addConfig({"HP", "34401A *", "", 9600, FrameFormat::ScpiDmm, 8, 2, 1, 0, 1000000, 0, 0, 0});
  DmmDecoder::addConfig({"Siglent", "SDM3055 *", "", 9600, FrameFormat::ScpiDmm, 8, 1, 1, 0, 200000, 0, 0, 0});
  DmmDecoder::addConfig({"Generic", "SCPI multimeter (CONF?, READ?) *", "", 9600, FrameFormat::ScpiDmm, 8, 1, 1, 0, 1000000, 0, 0, 0});
  return true;
}();

namespace
{
constexpr int kConfRounds = 10;
}   // namespace

DecoderScpiDmm::DecoderScpiDmm(FrameFormat::DataFormat df)
  : DecoderScpi(df, { { .query = "CONF?", .every = kConfRounds, .control = true }, { .query = "READ?" } })
{
  m_name = "ScpiDmm";
}

bool DecoderScpiDmm::hasKey(const QString &key, const QString &model) const
{
  if (model.startsWith(QLatin1String("34401A")) && (key == QLatin1String("cap") || key == QLatin1String("temp")))
    return false;
  return DecoderScpi::hasKey(key, model);
}

std::optional<DmmDecoder::DmmResponse> DecoderScpiDmm::parseAnswer(const Asked &asked, const QString &line, int id)
{
  Q_UNUSED(asked);   // the answers tell what they are
  if (const Scpi::Function f = Scpi::function(line); f.isValid())
  {
    m_function = f;
    return std::nullopt;
  }
  const Scpi::Number n = Scpi::number(line);
  if (!m_function.isValid() || (n.kind != Scpi::Number::Kind::Value && n.kind != Scpi::Number::Kind::Overload))
    return std::nullopt;
  DmmResponse result = reading(n, m_function, id);
  result.showBar = true;
  return result;
}
