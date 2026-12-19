// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/decoders/rdtech.h"

#include <QMutexLocker>

#include <cmath>
#include <utility>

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

void DecoderRDTech::ranges(const QString &model, double &voltageMax, double &currentMax)
{
  const QString m = model.toUpper();
  // DPS<volts><amps>: 3005 30 V 5 A, 5015 50 V 15 A; RD60<amps>: 60 V
  if (m.contains(QLatin1String("RD60")))
  {
    voltageMax = 60;
    currentMax = m.contains(QLatin1String("6024")) ? 24 : m.contains(QLatin1String("6018")) ? 18
                 : m.contains(QLatin1String("6012")) ? 12 : 6;
    return;
  }
  voltageMax = m.contains(QLatin1String("8005")) ? 80 : m.contains(QLatin1String("3005")) ? 30 : 50;
  currentMax = m.contains(QLatin1String("5020")) ? 20 : m.contains(QLatin1String("5015")) ? 15 : 5;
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

quint16 DecoderRDTech::registerOf(Setting setting) const
{
  // DPS: USET 0, ISET 1, ENABLE 9; RD: 8, 9, 18 (libsigrok protocol.c)
  const quint16 first = m_type == FrameFormat::RDTechRD ? 8 : 0;
  switch (setting)
  {
    case Setting::Voltage: return first;
    case Setting::Current: return first + 1;
    case Setting::Output: break;
  }
  return m_type == FrameFormat::RDTechRD ? 18 : 9;
}

QByteArray DecoderRDTech::writeFrame(Setting setting, double value) const
{
  const int decimals = setting == Setting::Voltage ? m_voltageDecimals
                       : setting == Setting::Current ? m_currentDecimals : 0;
  const double raw = std::round(value * std::pow(10.0, decimals));
  return Modbus::rtuFrame(kAddress, Modbus::writeRegister(registerOf(setting), quint16(qBound(0.0, raw, 65535.0))));
}

void DecoderRDTech::queueWrite(Setting setting, double value)
{
  const QByteArray frame = writeFrame(setting, value);
  QMutexLocker lock(&m_mutex);
  // a newer value of the same setting replaces one not sent yet
  m_writes.removeIf([setting](const QPair<Setting, QByteArray> &w) { return w.first == setting; });
  m_writes.enqueue({ setting, frame });
}

void DecoderRDTech::queueOff(bool dropWrites)
{
  const QByteArray frame = writeFrame(Setting::Output, 0);
  QMutexLocker lock(&m_mutex);
  m_writes.removeIf([dropWrites](const QPair<Setting, QByteArray> &w) { return dropWrites || w.first == Setting::Output; });
  m_urgent = frame;
}

QByteArray DecoderRDTech::urgentRequest() const
{
  QMutexLocker lock(&m_mutex);
  if (!m_urgent.isEmpty())
    m_written = Setting::Output;
  return std::exchange(m_urgent, QByteArray());
}

void DecoderRDTech::connectionClosed()
{
  // a write asked before must not reach the supply when it is back
  QMutexLocker lock(&m_mutex);
  m_writes.clear();
  m_urgent.clear();
  m_written.reset();
}

QByteArray DecoderRDTech::pollRequest() const
{
  QMutexLocker lock(&m_mutex);
  // a queued write goes out alone; the next poll reads it back
  if (!m_writes.isEmpty())
  {
    const auto [setting, frame] = m_writes.dequeue();
    m_written = setting;
    return frame;
  }
  m_written.reset();
  return Modbus::rtuFrame(kAddress, pollPdu());
}

std::optional<DmmDecoder::DmmResponse> DecoderRDTech::decode(const QByteArray &data, int id)
{
  Q_UNUSED(id);
  const auto answer = Modbus::parseRtu(data);
  if (!answer || answer->unit != kAddress)
    return std::nullopt;
  if (answer->function == Modbus::WriteSingleRegister || !answer->ok())
  {
    // a write's echo is confirmed by the next read; an error answer names why
    std::optional<Setting> written;
    {
      QMutexLocker lock(&m_mutex);
      written = std::exchange(m_written, std::nullopt);
    }
    if (!answer->ok() && written)
      Q_EMIT writeRefused(*written, Modbus::exceptionText(answer->exception));
    return std::nullopt;
  }
  const QList<quint16> regs = Modbus::registers(*answer);
  if (regs.size() != registers())
    return std::nullopt;
  auto reg = [&](int i) { return int(regs[i]); };
  // the register index of each field, per family
  const bool rd = m_type == FrameFormat::RDTechRD;
  const int uout = 2, iout = 3, uin = rd ? 6 : 5, protect = rd ? 8 : 7, cvcc = rd ? 9 : 8, enable = rd ? 10 : 9;
  const double u = reg(uout) / std::pow(10.0, m_voltageDecimals);
  const double i = reg(iout) / std::pow(10.0, m_currentDecimals);
  const double vin = reg(uin) / 100.0;

  DmmResponse result;
  result.channels.clear();   // filled below: never empty
  addDcColumns(result, { { Voltage, u, m_voltageDecimals, "V", tr("Voltage") },
                         { Current, i, m_currentDecimals, "A", tr("Current") },
                         { Power, u * i, 2, "W", tr("Power") },
                         { InputVoltage, vin, 2, "V", tr("Input voltage") } });
  // the setpoints as set (registers 0 and 1 of the block), CV 0 / CC 1
  Q_EMIT supplyState(reg(0) / std::pow(10.0, m_voltageDecimals), reg(1) / std::pow(10.0, m_currentDecimals),
                     reg(enable) != 0, reg(cvcc) == 1 ? 2 : 1);
  const int p = reg(protect);
  result.error = p == kProtectOvp ? QStringLiteral("OVP") : p == kProtectOcp ? QStringLiteral("OCP") : QString();
  return result;
}
