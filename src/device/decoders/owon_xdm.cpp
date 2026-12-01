// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/owon_xdm.h"

#include <cmath>

#include "core/siprefix.h"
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

const DecoderOwonXDM::Function *DecoderOwonXDM::function(const QString &answer)
{
  static const Function functions[] = {
    { "VOLT", "V", "DC" },    { "VOLT AC", "V", "AC" }, { "CURR", "A", "DC" }, { "CURR AC", "A", "AC" },
    { "RES", "Ohm", "OH" },   { "FRES", "Ohm", "OH" },  { "CONT", "Ohm", "BUZ" }, { "DIOD", "V", "DI" },
    { "CAP", "F", "CA" },     { "FREQ", "Hz", "FR" },   { "PER", "s", "" },      { "TEMP", "C", "TE" },
  };
  const QString name = Scpi::unquote(answer).trimmed().toUpper();
  for (const Function &f : functions)
    if (name == QLatin1String(f.name))
      return &f;
  return nullptr;
}

std::optional<DmmDecoder::DmmResponse> DecoderOwonXDM::parseAnswer(const Asked &asked, const QString &line, int id)
{
  // FUNC? tells by its words, also without a question
  if (const Function *f = function(line))
  {
    m_function = f;
    return std::nullopt;
  }
  if (asked.isValid() && asked.query != "MEAS1?")
    return std::nullopt;
  const Scpi::Number n = Scpi::number(line);
  if (!m_function || (n.kind != Scpi::Number::Kind::Value && n.kind != Scpi::Number::Kind::Overload))
    return std::nullopt;

  DmmResponse result;
  DmmChannel &main = result.main();
  main.id = id;
  main.special = QString::fromLatin1(m_function->special);
  if (n.kind == Scpi::Number::Kind::Overload || std::abs(n.value) >= kOverload)
  {
    main.val = n.negative() ? QStringLiteral("-OL") : QStringLiteral("OL");
    main.unit = QString::fromLatin1(m_function->unit);
    return result;
  }
  QString prefix;
  main.dval = n.value;
  main.val = SiPrefix::format(n.value, &prefix);
  main.unit = prefix + QString::fromLatin1(m_function->unit);
  return result;
}
