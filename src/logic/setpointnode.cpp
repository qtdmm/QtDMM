// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "logic/setpointnode.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/electronicload.h"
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

std::optional<ElectronicLoad::Value> loadValue(const QString &quantity)
{
  if (quantity == QLatin1String("current"))
    return ElectronicLoad::Value::Current;
  if (quantity == QLatin1String("voltage"))
    return ElectronicLoad::Value::Voltage;
  if (quantity == QLatin1String("resistance"))
    return ElectronicLoad::Value::Resistance;
  if (quantity == QLatin1String("power"))
    return ElectronicLoad::Value::Power;
  return std::nullopt;
}

/// The read-back value, else the one requested.
double valueOf(double read, double requested)
{
  return std::isfinite(read) ? read : requested;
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

QStringList SetpointNode::loadQuantities()
{
  return { QStringLiteral("current"), QStringLiteral("voltage"), QStringLiteral("resistance"), QStringLiteral("power") };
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
  if (quantity == QLatin1String("resistance"))
    return QStringLiteral("Ω");
  if (quantity == QLatin1String("power"))
    return QStringLiteral("W");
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

std::optional<SetpointNode::Access> SetpointNode::access() const
{
  const int ch = m_channel;
  OutputDevice *device = m_device.data();
  if (auto *supply = qobject_cast<PowerSupply *>(device); supply && supplyValue(m_quantity))
  {
    const PowerSupply::Value v = *supplyValue(m_quantity);
    const PowerSupply::Setting s = supply->state(ch).at(v);
    const PowerSupply::ChannelInfo info = supply->channel(ch);
    return Access{ supply->minimum(ch, v), supply->maximum(ch, v),
                   [this, supply, ch, v](double x) { return supply->requestValue(ch, v, x, this); },
                   valueOf(s.value, s.requested), v == PowerSupply::Value::Current ? info.iDecimals : info.uDecimals };
  }
  if (auto *gen = qobject_cast<FunctionGenerator *>(device); gen && generatorValue(m_quantity))
  {
    const FunctionGenerator::Value v = *generatorValue(m_quantity);
    const FunctionGenerator::ChannelState st = gen->state(ch);
    return Access{ gen->minimum(ch, v), gen->maximum(ch, v),
                   [this, gen, ch, v](double x) { return gen->requestValue(ch, v, x, this); },
                   valueOf(st.value[size_t(v)], st.requested[size_t(v)]) };
  }
  if (auto *load = qobject_cast<ElectronicLoad *>(device); load && loadValue(m_quantity))
  {
    const ElectronicLoad::Value v = *loadValue(m_quantity);
    const ElectronicLoad::Setting s = load->state(ch).at(v);
    const ElectronicLoad::ChannelInfo info = load->channel(ch);
    const int decimals = v == ElectronicLoad::Value::Current ? info.iDecimals : v == ElectronicLoad::Value::Voltage
                         ? info.uDecimals : v == ElectronicLoad::Value::Resistance ? info.rDecimals : info.pDecimals;
    return Access{ load->minimum(ch, v), load->maximum(ch, v),
                   [this, load, ch, v](double x) { return load->requestValue(ch, v, x, this); },
                   valueOf(s.value, s.requested), decimals };
  }
  return std::nullopt;
}

std::pair<double, double> SetpointNode::limits() const
{
  double lo = -std::numeric_limits<double>::infinity(), hi = std::numeric_limits<double>::infinity();
  if (const std::optional<Access> a = access())
  {
    lo = a->lo;
    hi = a->hi;
  }
  if (std::isfinite(m_min))
    lo = std::isfinite(lo) ? qMax(lo, m_min) : m_min;
  if (std::isfinite(m_max))
    hi = std::isfinite(hi) ? qMin(hi, m_max) : m_max;
  return { lo, hi };
}

bool SetpointNode::send(double value)
{
  const std::optional<Access> a = access();
  return a && a->request(value);
}

double SetpointNode::current() const
{
  const std::optional<Access> a = access();
  const double v = a ? a->value : kNone;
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
  if (!supplyValue(m_quantity) && !generatorValue(m_quantity) && !loadValue(m_quantity))
  {
    setProblem(QCoreApplication::translate("SetpointNode", "Nothing chosen to set"), QCoreApplication::translate("SetpointNode", "No setpoint"));
    return {};
  }
  bind(device);
  if (const std::optional<Access> a = access(); a && a->decimals >= 0)
    m_decimals = a->decimals;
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
  // a load keeps a setpoint per mode: set, but drawn by only in its mode
  if (auto *load = qobject_cast<ElectronicLoad *>(device); load && loadValue(m_quantity) && m_note.isEmpty())
    if (const ElectronicLoad::Mode mode = load->state(m_channel).mode(); ElectronicLoad::valueOf(mode) != *loadValue(m_quantity))
      m_note = QCoreApplication::translate("SetpointNode", "The load is in %1: it does not draw by this setpoint")
                 .arg(ElectronicLoad::name(mode));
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
