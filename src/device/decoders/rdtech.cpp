// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/rdtech.h"

#include <cmath>

#include "core/siprefix.h"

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
constexpr quint8 kReadHolding = 3;
constexpr int kProtectOvp = 1;
constexpr int kProtectOcp = 2;
}   // namespace

DecoderRDTech::DecoderRDTech(FrameFormat::DataFormat df)
  : DmmDecoder(df)
{
  m_name = "RDTech";
}

quint16 DecoderRDTech::crc16(QByteArrayView data)
{
  quint16 crc = 0xFFFF;
  for (const char c : data)
  {
    crc ^= quint8(c);
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc & 1) ? quint16((crc >> 1) ^ 0xA001) : quint16(crc >> 1);
  }
  return crc;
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

size_t DecoderRDTech::getPacketLength()
{
  return 3 + 2 * registers() + 2;   // address, function, byte count, registers, CRC
}

bool DecoderRDTech::checkFormat(const char *data, size_t idx)
{
  const int length = int(getPacketLength());
  if (ringByte(data, idx, length - 1) != kAddress || ringByte(data, idx, length - 2) != kReadHolding
      || ringByte(data, idx, length - 3) != 2 * registers())
    return false;
  QByteArray frame;
  for (int back = length - 1; back >= 0; --back)
    frame.append(char(ringByte(data, idx, back)));
  const quint16 crc = crc16(QByteArrayView(frame).first(length - 2));
  return quint8(frame[length - 2]) == (crc & 0xFF) && quint8(frame[length - 1]) == (crc >> 8);
}

QByteArray DecoderRDTech::pollRequest() const
{
  const int first = m_type == FrameFormat::RDTechRD ? 8 : 0;
  QByteArray request;
  request.append(char(kAddress)).append(char(kReadHolding));
  request.append(char(first >> 8)).append(char(first & 0xFF));
  request.append(char(0)).append(char(registers()));
  const quint16 crc = crc16(request);
  request.append(char(crc & 0xFF)).append(char(crc >> 8));
  return request;
}

std::optional<DmmDecoder::DmmResponse> DecoderRDTech::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  if (data.size() != int(getPacketLength()))
    return std::nullopt;
  auto reg = [&](int i) { return int(quint8(data[3 + 2 * i]) << 8 | quint8(data[4 + 2 * i])); };
  // the register index of each field, per family
  const bool rd = m_type == FrameFormat::RDTechRD;
  const int uout = 2, iout = 3, uin = rd ? 6 : 5, protect = rd ? 8 : 7;
  const double u = reg(uout) / std::pow(10.0, m_voltageDecimals);
  const double i = reg(iout) / std::pow(10.0, m_currentDecimals);
  const double vin = reg(uin) / 100.0;

  struct Column
  {
    Value id;
    double value;
    int decimals;
    const char *unit;
    QString name;
  };
  const Column columns[] = { { Voltage, u, m_voltageDecimals, "V", tr("Voltage") },
                             { Current, i, m_currentDecimals, "A", tr("Current") },
                             { Power, u * i, 2, "W", tr("Power") },
                             { InputVoltage, vin, 2, "V", tr("Input voltage") } };
  DmmResponse result;
  result.channels.clear();   // filled below: never empty
  for (const Column &column : columns)
  {
    DmmChannel c;
    c.id = column.id;
    c.dval = column.value;
    c.val = SiPrefix::withoutLeadingZeros(QString::number(column.value, 'f', column.decimals));
    c.unit = QString::fromLatin1(column.unit);
    c.special = QStringLiteral("DC");
    c.name = column.name;
    result.channels.append(c);
  }
  const int p = reg(protect);
  result.error = p == kProtectOvp ? QStringLiteral("OVP") : p == kProtectOcp ? QStringLiteral("OCP") : QString();
  return result;
}
