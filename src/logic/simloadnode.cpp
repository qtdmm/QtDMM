// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "logic/simloadnode.h"

#include <QJsonObject>

#include <cmath>

using Mode = ElectronicLoad::Mode;

/// The ElectronicLoad the front works on: requests go to the node, which
/// takes them at once (a simulation reads back what it was told).
class SimElectronicLoad : public ElectronicLoad
{
public:
  explicit SimElectronicLoad(SimLoadNode *node) : m_node(node) { follow(); }

  int channelCount() const override { return 1; }
  ChannelInfo channel(int ch) const override
  {
    ChannelInfo info;
    info.name = QStringLiteral("CH%1").arg(ch + 1);
    info.iMax = SimLoadNode::kMaxCurrent;
    info.uMax = SimLoadNode::kMaxVoltage;
    info.pMax = SimLoadNode::kMaxPower;
    info.rMin = SimLoadNode::kMinResistance;
    info.rMax = SimLoadNode::kMaxResistance;
    return info;
  }
  /// The node's mode, setpoints and input as read back.
  void follow()
  {
    channelsChanged();
    confirmValue(0, Value::Mode, int(m_node->mode()));
    for (Mode m : kAllModes)
      confirmValue(0, valueOf(m), m_node->setpoint(m));
    confirmOutput(0, m_node->input());
  }
  void measured(double u, double i) { setMeasured(0, u, i); }
  void tripped(const QString &fault)
  {
    setFault(0, fault);
    confirmOutput(0, false);
  }

protected:
  void sendValue(int ch, Value v, double value) override
  {
    if (v == Value::Mode)
    {
      m_node->setMode(kAllModes[size_t(value)]);
      confirmValue(ch, v, int(m_node->mode()));
      return;
    }
    for (Mode m : kAllModes)
      if (valueOf(m) == v)
      {
        m_node->setSetpoint(m, value);
        confirmValue(ch, v, m_node->setpoint(m));
      }
  }
  void sendOutput(int ch, bool on) override
  {
    // on again: what tripped is cleared
    if (on)
      setFault(ch, QString());
    m_node->switchInput(on);
    confirmOutput(ch, m_node->input());
  }

private:
  SimLoadNode *m_node;
};

// ---------------------------------------------------------------- the node

SimLoadNode::SimLoadNode() : m_load(std::make_unique<SimElectronicLoad>(this))
{
  setPeriodMs(kDefaultPeriodMs);
}

SimLoadNode::~SimLoadNode() = default;

ElectronicLoad *SimLoadNode::electronicLoad()
{
  return m_load.get();
}

void SimLoadNode::setSource(const Source &source)
{
  m_source.voltage = std::isfinite(source.voltage) ? qBound(0.0, source.voltage, kMaxVoltage) : 12;
  // a source without resistance has no operating point in CV below it
  m_source.resistance = std::isfinite(source.resistance) ? qMax(0.001, source.resistance) : 0.5;
}

void SimLoadNode::setMode(Mode mode)
{
  m_mode = mode;
}

void SimLoadNode::setSetpoint(Mode mode, double value)
{
  if (!std::isfinite(value))
    return;
  const ElectronicLoad::Value v = ElectronicLoad::valueOf(mode);
  m_setpoints[size_t(mode)] = m_load->limited(0, v, value);
}

void SimLoadNode::switchInput(bool on)
{
  m_input = on;
}

std::pair<double, double> SimLoadNode::operatingPoint() const
{
  const double e = m_source.voltage;
  const double ri = m_source.resistance;
  if (!m_input || e <= 0)
    return { e, 0.0 };
  const double set = m_setpoints[size_t(m_mode)];
  double i = 0;
  switch (m_mode)
  {
    case Mode::CC:
      // no more than the source gives into a short
      i = qMin(set, e / ri);
      break;
    case Mode::CV:
      // above the source's voltage it draws nothing
      i = set >= e ? 0 : (e - set) / ri;
      break;
    case Mode::CR:
      i = e / (set + ri);
      break;
    case Mode::CP:
    {
      // U I = P with U = E - I Ri: the root with the higher voltage; beyond
      // the source's maximum power it takes that
      const double d = e * e - 4 * ri * set;
      i = d >= 0 ? (e - std::sqrt(d)) / (2 * ri) : e / (2 * ri);
      break;
    }
  }
  i = qMin(i, kMaxCurrent);
  return { e - i * ri, i };
}

QList<LogicNode::Output> SimLoadNode::outputs() const
{
  QList<Output> list;
  if (!m_load->settings(0).shown)
    return list;
  for (const auto &[name, unit] : { std::pair<const char *, const char *>{ "U", "V" }, { "I", "A" }, { "P", "W" } })
  {
    Output o;
    o.name = QString::fromLatin1(name);
    o.unit = QString::fromLatin1(unit);
    o.coupling = QStringLiteral("DC");
    list << o;
  }
  return list;
}

LogicNode::Values SimLoadNode::evaluate(const Context &ctx)
{
  Q_UNUSED(ctx);
  auto [u, i] = operatingPoint();
  // above its rating it protects itself: the input off
  if (u * i > kMaxPower)
  {
    m_input = false;
    m_load->tripped(QStringLiteral("OPP"));
    std::tie(u, i) = operatingPoint();
  }
  m_load->measured(u, i);
  if (!m_load->settings(0).shown)
    return {};
  return { u, i, u * i };
}

// ---------------------------------------------------------------- stored

QJsonObject SimLoadNode::parameters() const
{
  QJsonObject setpoints;
  for (Mode m : ElectronicLoad::kAllModes)
    setpoints.insert(ElectronicLoad::name(m), m_setpoints[size_t(m)]);
  return QJsonObject{ { "source", QJsonObject{ { "voltage", m_source.voltage }, { "resistance", m_source.resistance } } },
                      { "mode", ElectronicLoad::name(m_mode) },
                      { "setpoints", setpoints },
                      { "load", m_load->settingsJson() } };
}

QJsonObject SimLoadNode::setUpParameters() const
{
  QJsonObject p = parameters();
  p.remove("setpoints");
  p.remove("mode");
  return p;
}

void SimLoadNode::setParameters(const QJsonObject &p)
{
  const QJsonObject source = p.value("source").toObject();
  setSource({ source.value("voltage").toDouble(12), source.value("resistance").toDouble(0.5) });
  m_mode = Mode::CC;
  const QString mode = p.value("mode").toString();
  for (Mode m : ElectronicLoad::kAllModes)
    if (ElectronicLoad::name(m) == mode)
      m_mode = m;
  const QJsonObject setpoints = p.value("setpoints").toObject();
  for (Mode m : ElectronicLoad::kAllModes)
    if (setpoints.contains(ElectronicLoad::name(m)))
      setSetpoint(m, setpoints.value(ElectronicLoad::name(m)).toDouble());
  // the input always starts off
  m_input = false;
  m_load->follow();
  m_load->setSettingsJson(p.value("load").toObject());
}
