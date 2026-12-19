// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/rdtech.h"

#include <cmath>

#include "core/siprefix.h"
#include "device/modbus/modbus.h"

// From libsigrok rdtech-dps (api.c models and ranges, protocol.c
// registers); no device tried here, hence the "*". U, I, P, input voltage.
static const bool registered = []() {
  DmmDecoder::addConfig({"RDTech", "DPS3005 *", "", 9600, FrameFormat::RDTechDPS, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "DPS5005 *", "", 9600, FrameFormat::RDTechDPS, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "DPH5005 *", "", 9600, FrameFormat::RDTechDPS, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "DPS5015 *", "", 9600, FrameFormat::RDTechDPS, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "DPS5020 *", "", 9600, FrameFormat::RDTechDPS, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "DPS8005 *", "", 9600, FrameFormat::RDTechDPS, 8, 1, 1, 0, 4000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "RD6006 *", "", 115200, FrameFormat::RDTechRD, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "RD6006P *", "", 115200, FrameFormat::RDTechRD, 8, 1, 1, 0, 60000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "RD6012 *", "", 115200, FrameFormat::RDTechRD, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "RD6018 *", "", 115200, FrameFormat::RDTechRD, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 4});
  DmmDecoder::addConfig({"RDTech", "RD6024 *", "", 115200, FrameFormat::RDTechRD, 8, 1, 1, 0, 6000, 0, 0, 0, "", "", 4});
  return true;
}();

namespace
{
constexpr quint8 kAddress = 1;
constexpr int kProtectOvp = 1;
constexpr int kProtectOcp = 2;
}   // namespace

DecoderRDTech::DecoderRDTech(FrameFormat::DataFormat df)
  : DmmDecoder(df)
{
  m_name = "RDTech";
}

void DecoderRDTech::decimals(const QString &model, int &voltage, int &current)
{
  // libsigrok's ranges: current 3 decimals on the 5/6 A models, 2 on the
  // 12-24 A ones, 4 on the RD6006P (which also has 3 for the voltage)
  const QString m = model.toUpper();
  voltage = m.contains(QLatin1String("RD6006P")) ? 3 : 2;
  if (m.contains(QLatin1String("RD6006P")))
    current = 4;
  else if (m.contains(QLatin1String("5015")) || m.contains(QLatin1String("5020")) || m.contains(QLatin1String("RD6012"))
           || m.contains(QLatin1String("RD6018")) || m.contains(QLatin1String("RD6024")))
    current = 2;
  else
    current = 3;
}

void DecoderRDTech::setModel(const QString &model)
{
  decimals(model, m_voltageDecimals, m_currentDecimals);
}

QByteArray DecoderRDTech::pollPdu() const
{
  const quint16 first = m_type == FrameFormat::RDTechRD ? 8 : 0;
  return Modbus::readRequest(Modbus::ReadHoldingRegisters, first, quint16(registers()));
}

size_t DecoderRDTech::getPacketLength()
{
  return size_t(Modbus::rtuResponseLength(pollPdu()));
}

bool DecoderRDTech::checkFormat(const char *data, size_t idx)
{
  const int length = int(getPacketLength());
  // address, function and byte count first, before the CRC is worth it
  if (ringByte(data, idx, length - 1) != kAddress || ringByte(data, idx, length - 2) != Modbus::ReadHoldingRegisters
      || ringByte(data, idx, length - 3) != 2 * registers())
    return false;
  QByteArray frame(length, Qt::Uninitialized);
  lastBytes(data, idx, length, reinterpret_cast<unsigned char *>(frame.data()));
  return Modbus::parseRtu(frame).has_value();
}

QByteArray DecoderRDTech::pollRequest() const
{
  return Modbus::rtuFrame(kAddress, pollPdu());
}

std::optional<DmmDecoder::DmmResponse> DecoderRDTech::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  const auto answer = Modbus::parseRtu(data);
  const QList<quint16> regs = answer ? Modbus::registers(*answer) : QList<quint16>();
  if (regs.size() != registers())
    return std::nullopt;
  auto reg = [&](int i) { return int(regs[i]); };
  // the register index of each field, per family
  const bool rd = m_type == FrameFormat::RDTechRD;
  const int uout = 2, iout = 3, uin = rd ? 6 : 5, protect = rd ? 8 : 7;
  const double u = reg(uout) / std::pow(10.0, m_voltageDecimals);
  const double i = reg(iout) / std::pow(10.0, m_currentDecimals);
  const double vin = reg(uin) / 100.0;

  DmmResponse result;
  result.channels.clear();   // filled below: never empty
  addDcColumns(result, { { Voltage, u, m_voltageDecimals, "V", tr("Voltage") },
                         { Current, i, m_currentDecimals, "A", tr("Current") },
                         { Power, u * i, 2, "W", tr("Power") },
                         { InputVoltage, vin, 2, "V", tr("Input voltage") } });
  const int p = reg(protect);
  result.error = p == kProtectOvp ? QStringLiteral("OVP") : p == kProtectOcp ? QStringLiteral("OCP") : QString();
  return result;
}
