// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "logic/setpointnode.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/functiongenerator.h"
#include "core/powersupply.h"

namespace
{
std::optional<PowerSupply::Value> supplyValue(const QString &quantity)
{
  if (quantity == QLatin1String("voltage"))
    return PowerSupply::Value::Voltage;
  if (quantity == QLatin1String("current"))
    return PowerSupply::Value::Current;
  return std::nullopt;
}

std::optional<FunctionGenerator::Value> generatorValue(const QString &quantity)
{
  if (quantity == QLatin1String("frequency"))
    return FunctionGenerator::Value::Frequency;
  if (quantity == QLatin1String("amplitude"))
    return FunctionGenerator::Value::Amplitude;
  if (quantity == QLatin1String("offset"))
    return FunctionGenerator::Value::Offset;
  if (quantity == QLatin1String("duty"))
    return FunctionGenerator::Value::Duty;
  return std::nullopt;
}

double numberOr(const QJsonObject &o, const char *key, double fallback)
{
  const QJsonValue v = o.value(QLatin1String(key));
  return v.isDouble() ? v.toDouble() : fallback;
}
}   // namespace

SetpointNode::SetpointNode()
{
  setPeriodMs(kDefaultPeriodMs);
}

SetpointNode::~SetpointNode()
{
  unbind();
}

QStringList SetpointNode::supplyQuantities()
{
  return { QStringLiteral("voltage"), QStringLiteral("current") };
}

QStringList SetpointNode::generatorQuantities()
{
  return { QStringLiteral("frequency"), QStringLiteral("amplitude"), QStringLiteral("offset"), QStringLiteral("duty") };
}

QString SetpointNode::unitOf(const QString &quantity)
{
  if (quantity == QLatin1String("current"))
    return QStringLiteral("A");
  if (quantity == QLatin1String("frequency"))
    return QStringLiteral("Hz");
  if (quantity == QLatin1String("amplitude"))
    return QStringLiteral("Vpp");
  if (quantity == QLatin1String("duty"))
    return QStringLiteral("%");
  return QStringLiteral("V");
}

QList<LogicNode::Output> SetpointNode::outputs() const
{
  return { { QCoreApplication::translate("SetpointNode", "Setpoint"), unitOf(m_quantity), OutputKind::Value, QStringLiteral("DC"),
             m_decimals } };
}

void SetpointNode::setTarget(const QString &source, int channel, const QString &quantity)
{
  if (source != m_target || channel != m_channel || quantity != m_quantity)
    unbind();
  m_target = source;
  m_channel = qMax(0, channel);
  m_quantity = quantity;
}

QJsonObject SetpointNode::parameters() const
{
  QJsonObject p;
  p["target"] = m_target;
  p["channel"] = m_channel;
  p["quantity"] = m_quantity;
  if (std::isfinite(m_min))
    p["min"] = m_min;
  if (std::isfinite(m_max))
    p["max"] = m_max;
  p["step"] = m_step;
  p["gap"] = m_gap == Gap::Fallback ? "fallback" : m_gap == Gap::Off ? "off" : "hold";
  p["fallback"] = m_fallback;
  return p;
}

void SetpointNode::setParameters(const QJsonObject &p)
{
  setTarget(p.value("target").toString(), p.value("channel").toInt(), p.value("quantity").toString("voltage"));
  m_min = numberOr(p, "min", kNone);
  m_max = numberOr(p, "max", kNone);
  setStep(numberOr(p, "step", 0));
  const QString gap = p.value("gap").toString();
  m_gap = gap == QLatin1String("fallback") ? Gap::Fallback : gap == QLatin1String("off") ? Gap::Off : Gap::Hold;
  m_fallback = numberOr(p, "fallback", 0);
}

void SetpointNode::setProblem(const QString &problem, const QString &brief)
{
  m_problem = problem;
  m_brief = brief;
}

QList<LogicNode::Control> SetpointNode::controls() const
{
  return { { QStringLiteral("continue"), QCoreApplication::translate("SetpointNode", "Continue"),
             QCoreApplication::translate("SetpointNode", "After all outputs off: set the device again"), Control::Kind::Key } };
}

void SetpointNode::press(const QString &id)
{
  if (id == QLatin1String("continue"))
    m_locked = false;   // the next computation claims the channel again
}

void SetpointNode::setOwnerName(const QString &name)
{
  m_ownerName = name;
  if (m_device && m_claimed)
    m_device->claimExternal(m_channel, this, m_ownerName);
}

void SetpointNode::bind(OutputDevice *device)
{
  if (device == m_device && (m_claimed || !device))
    return;
  if (device != m_device)
  {
    unbind();
    m_device = device;
    if (device)
      m_disarmed = QObject::connect(device, &OutputDevice::disarmed, device, [this] { m_locked = true; });
  }
  if (device && !m_locked)
    m_claimed = device->claimExternal(m_channel, this, m_ownerName);
}

void SetpointNode::unbind()
{
  QObject::disconnect(m_disarmed);
  if (m_device && m_claimed)
    m_device->releaseExternal(m_channel, this);
  m_device = nullptr;
  m_claimed = false;
  m_sent = kNone;
}

std::pair<double, double> SetpointNode::limits() const
{
  double lo = -std::numeric_limits<double>::infinity(), hi = std::numeric_limits<double>::infinity();
  if (auto *supply = qobject_cast<PowerSupply *>(m_device.data()); supply && supplyValue(m_quantity))
  {
    lo = supply->minimum(m_channel, *supplyValue(m_quantity));
    hi = supply->maximum(m_channel, *supplyValue(m_quantity));
  }
  else if (auto *gen = qobject_cast<FunctionGenerator *>(m_device.data()); gen && generatorValue(m_quantity))
  {
    lo = gen->minimum(m_channel, *generatorValue(m_quantity));
    hi = gen->maximum(m_channel, *generatorValue(m_quantity));
  }
  if (std::isfinite(m_min))
    lo = std::isfinite(lo) ? qMax(lo, m_min) : m_min;
  if (std::isfinite(m_max))
    hi = std::isfinite(hi) ? qMin(hi, m_max) : m_max;
  return { lo, hi };
}

bool SetpointNode::send(double value)
{
  if (auto *supply = qobject_cast<PowerSupply *>(m_device.data()); supply && supplyValue(m_quantity))
    return supply->requestValue(m_channel, *supplyValue(m_quantity), value, this);
  if (auto *gen = qobject_cast<FunctionGenerator *>(m_device.data()); gen && generatorValue(m_quantity))
    return gen->requestValue(m_channel, *generatorValue(m_quantity), value, this);
  return false;
}

double SetpointNode::current() const
{
  double v = kNone;
  if (auto *supply = qobject_cast<PowerSupply *>(m_device.data()); supply && supplyValue(m_quantity))
  {
    const PowerSupply::Setting s = supply->state(m_channel).at(*supplyValue(m_quantity));
    v = std::isfinite(s.value) ? s.value : s.requested;
  }
  else if (auto *gen = qobject_cast<FunctionGenerator *>(m_device.data()); gen && generatorValue(m_quantity))
  {
    const FunctionGenerator::ChannelState st = gen->state(m_channel);
    const auto i = size_t(*generatorValue(m_quantity));
    v = std::isfinite(st.value[i]) ? st.value[i] : st.requested[i];
  }
  return std::isfinite(v) ? v : m_sent;
}

LogicNode::Values SetpointNode::evaluate(const Context &ctx)
{
  setProblem(QString(), QString());
  m_note.clear();
  OutputDevice *device = m_find ? m_find(m_target) : nullptr;
  if (!device)
  {
    unbind();
    setProblem(QCoreApplication::translate("SetpointNode", "The device it sets is not open"), QCoreApplication::translate("SetpointNode", "Target not open"));
    return {};
  }
  if (!supplyValue(m_quantity) && !generatorValue(m_quantity))
  {
    setProblem(QCoreApplication::translate("SetpointNode", "Nothing chosen to set"), QCoreApplication::translate("SetpointNode", "No setpoint"));
    return {};
  }
  bind(device);
  if (auto *supply = qobject_cast<PowerSupply *>(device); supply && supplyValue(m_quantity))
    m_decimals = m_quantity == QLatin1String("current") ? supply->channel(m_channel).iDecimals : supply->channel(m_channel).uDecimals;
  if (m_locked)
  {
    // all off: until a person switches the node off and on again
    if (m_claimed)
      device->releaseExternal(m_channel, this);
    m_claimed = false;
    setProblem(QCoreApplication::translate("SetpointNode", "Stopped by all outputs off; press Continue to set again"),
               QCoreApplication::translate("SetpointNode", "Stopped - Continue"));
    return { current() };
  }
  if (!m_claimed)
  {
    setProblem(QCoreApplication::translate("SetpointNode", "Another node sets this channel"), QCoreApplication::translate("SetpointNode", "Channel taken"));
    return {};
  }

  const std::optional<Reading> &in = ctx.inputs.value(0);
  double wanted = kNone;
  if (in && !in->overload && std::isfinite(in->value))
  {
    wanted = in->value;
    m_gapOffDone = false;
  }
  else
  {
    switch (m_gap)
    {
      case Gap::Hold:
        m_note = QCoreApplication::translate("SetpointNode", "No input: the last value stays");
        return { current() };
      case Gap::Fallback:
        wanted = m_fallback;
        m_note = QCoreApplication::translate("SetpointNode", "No input: the fallback value is set");
        break;
      case Gap::Off:
        if (!m_gapOffDone)
          device->switchOff(m_channel);
        m_gapOffDone = true;
        m_note = QCoreApplication::translate("SetpointNode", "No input: the output was switched off");
        return { current() };
    }
  }

  const auto [lo, hi] = limits();
  if (wanted < lo || wanted > hi)
  {
    wanted = std::clamp(wanted, lo, hi);
    if (m_note.isEmpty())
      m_note = QCoreApplication::translate("SetpointNode", "The input is beyond the limits: set to the limit");
  }
  const bool changed = !std::isfinite(m_sent) || (m_step > 0 ? std::abs(wanted - m_sent) >= m_step : wanted != m_sent);
  if (changed)
  {
    if (send(wanted))
      m_sent = wanted;
    else
      setProblem(QCoreApplication::translate("SetpointNode", "The device took no setpoint (not connected, or control not allowed)"), QCoreApplication::translate("SetpointNode", "Not taken"));
  }
  return { current() };
}

LogicNode::Values SetpointNode::bypass(const Context &ctx)
{
  Q_UNUSED(ctx);
  // switched off: the channel is free again, and so is a stop after all off
  unbind();
  m_locked = false;
  m_gapOffDone = false;
  setProblem(QString(), QString());
  return {};
}

void SetpointNode::setRunning(bool running)
{
  if (!running)
  {
    unbind();
    m_locked = false;
  }
}
