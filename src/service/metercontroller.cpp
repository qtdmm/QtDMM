// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/metercontroller.h"
#include "device/decoders/scpi_load.h"
#include "device/decoders/scpi_psu.h"
#include "device/scpi/scpi.h"
#include "device/scpi/scpidescription.h"
#include "service/alarmactions.h"
#include "service/noderunner.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QHostInfo>
#include <QTimer>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "ui/engnumbervalidator.h"
#include "recording/recordingstore.h"
#include "service/scpiserver.h"
#include "service/scriptservice.h"
#include "service/servicehost.h"
#include "core/siprefix.h"
#include "core/outputregistry.h"
#include "core/powersupply.h"
#include <QElapsedTimer>
#include "device/frameformat.h"
#include "device/decoders/korad.h"
#include "device/decoders/owon_spm.h"
#include "device/decoders/rigol_dg.h"
#include "service/devicelink.h"
#include "service/jds6600generator.h"
#include "service/scpifunctiongenerator.h"
#include "device/decoders/rdtech.h"
#include "service/meterrelaycard.h"
#include "service/rdtechpowersupply.h"
#include "service/scpipowersupply.h"
#include "service/siglentsdggenerator.h"
#include "device/decoders/owon_sds.h"
#include "service/owonsdsgenerator.h"
#include "service/scpielectronicload.h"



namespace
{
/// The generator of @p dmm's device description; nullptr: none, or one that
/// is only read (no limits, no way to switch it off).
const ScpiGenerator *describedGenerator(const MeterConnection *dmm)
{
  if (!dmm || dmm->format() != FrameFormat::ScpiCustom)
    return nullptr;
  const ScpiDescription *d = ScpiDescription::of(dmm->dmmInfo().model);
  return d && d->generator && d->generator->settable() ? &*d->generator : nullptr;
}

/// The load of @p dmm's device description; nullptr: none, or one that is
/// only measured.
const ScpiLoad *describedLoad(const MeterConnection *dmm)
{
  if (!dmm || dmm->format() != FrameFormat::ScpiCustom)
    return nullptr;
  const ScpiDescription *d = ScpiDescription::of(dmm->dmmInfo().model);
  return d && d->load && d->load->settable() ? &*d->load : nullptr;
}

/// OWON SPM's one physical channel. All I/O enters MeterConnection's serialized
/// SCPI poll queue; answers (never optimistic sends) update the shared UI model.
/// The commands of a one-channel supply polled by its decoder: a setpoint
/// goes out as `set` + value and is read back with `query`.
struct SupplyCommands
{
  QByteArray voltageQuery, voltageSet;   ///< "VOLT?", "VOLT "
  QByteArray currentQuery, currentSet;
  QByteArray outputQuery, outputOn, outputOff;
  bool protection = false;               ///< OVP/OCP thresholds (VOLT:LIM, CURR:LIM)
  int voltageWidth = 0, currentWidth = 0;   ///< digits with zeros in front ("05.00"), 0: none
};

const SupplyCommands kOwonCommands = { "VOLT?", "VOLT ", "CURR?", "CURR ", "OUTP?", "OUTP 1", "OUTP 0", true };
// Korad: the output is read back from STATUS? (powerStatus), not answered
const SupplyCommands kKoradCommands = { "VSET1?", "VSET1:", "ISET1?", "ISET1:", "STATUS?", "OUT1", "OUT0", false, 5, 5 };

/// OWON SPM/SPE and Korad KA3005P-style supplies: their decoder polls
/// U, I and the status, the supply sends setpoints through
/// MeterConnection::queueScpiQuery() and confirms them from the read-back.
class PolledPowerSupply final : public PowerSupply
{
public:
  explicit PolledPowerSupply(MeterConnection *connection, const QString &model, const SupplyCommands &commands,
                             QObject *parent)
    : PowerSupply(parent), m_connection(connection), m_commands(commands)
  {
    const QString upper = model.toUpper();
    if (connection->format() == FrameFormat::Korad)
      DecoderKorad::ranges(model, m_voltageMax, m_currentMax);
    else
    {
      // SPM/SPE<V><A>: 3051 30 V 5 A, 6103 60 V 10 A, 3102 30 V 10 A;
      // P4305 30 V 5 A, P4603 60 V 3 A
      m_voltageMax = upper.contains(QRegularExpression(QStringLiteral("SP[ME]6|P46"))) ? 60 : 30;
      m_currentMax = upper.contains(QRegularExpression(QStringLiteral("SP[ME][36]10"))) ? 10 : upper.contains(QLatin1String("P4603")) ? 3 : 5;
    }
    channelsChanged();
    connect(connection, &MeterConnection::powerStatus, this, [this](bool output, int mode)
    {
      // Standby is a real, authoritative OFF state; never leave the LED
      // latched on after the output is disabled or protection trips.
      confirmOutput(0, output);
      setMode(0, mode == 1 ? Mode::CV : mode == 2 ? Mode::CC : Mode::None);
    });
    connect(connection, &MeterConnection::scpiAnswer, this,
            [this](const QByteArray &query, const QString &answer) { gotAnswer(query, answer); });
    connect(connection, &MeterConnection::response, this,
            [this](const DmmDecoder::DmmResponse &r)
    {
      double u = kNone, i = kNone, p = kNone;
      // CONF:ALL? updates the DMM's separate value (id 3), not the PSU's
      // measured triplet. Do not write NaNs into the PSU display on that poll.
      if (DecoderOwonSPM::supplyValues(r, u, i, p))
      {
        setMeasured(0, u, i, p);
        setFault(0, r.error);   // OVP, OCP, OTP, Failure: until it clears
      }
    });
    m_link = new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, DeviceLink::kSupplySettleMs, this);
  }

  bool confirmOutputOn() const override { return true; }
  int channelCount() const override { return 1; }
  ChannelInfo channel(int ch) const override
  {
    ChannelInfo info;
    info.name = QStringLiteral("CH1");
    info.uMin = 0;
    info.uMax = m_voltageMax;
    info.iMax = m_currentMax;
    info.uDecimals = 2;
    info.iDecimals = 3;
    info.caps = SetVoltage | SetCurrent | MeasureCurrent | Regulation;
    if (m_commands.protection)
      info.caps |= Protection;
    Q_UNUSED(ch);
    return info;
  }

protected:
  void sendValue(int ch, Value v, double value) override
  {
    m_link->sent();
    if (ch != 0 || !m_connection->queueScpiQuery(query(v), command(v, value)))
      failValue(ch, v, tr("Not connected"));
  }
  void sendOutput(int ch, bool on) override
  {
    m_link->sent();
    if (ch == 0)
      m_connection->queueScpiQuery(m_commands.outputQuery, on ? m_commands.outputOn : m_commands.outputOff);
  }

  void sendOff(int ch, bool dropOthers) override
  {
    if (ch == 0)
      m_connection->queueScpiOff(m_commands.outputQuery, m_commands.outputOff, dropOthers);
  }

  void askFor(int ch, quint32 what) override
  {
    if (ch != 0)
      return;
    if (what & kReadOutput)
      m_connection->queueScpiQuery(m_commands.outputQuery);
    for (const Value v : { Value::Voltage, Value::Current })
      if (what & readBit(int(v)))
        m_connection->queueScpiQuery(query(v));
  }

private:
  /// The question that reads @p v back.
  QByteArray query(Value v) const
  {
    switch (v)
    {
      case Value::Current: return m_commands.currentQuery;
      case Value::Ovp:     return QByteArrayLiteral("VOLT:LIM?");
      case Value::Ocp:     return QByteArrayLiteral("CURR:LIM?");
      case Value::Voltage: break;
    }
    return m_commands.voltageQuery;
  }

  /// The command that sets @p v to @p value.
  QByteArray command(Value v, double value) const
  {
    switch (v)
    {
      case Value::Current: return m_commands.currentSet + number(value, 3, m_commands.currentWidth);
      case Value::Ovp:     return "VOLT:LIM " + QByteArray::number(value, 'f', 2);
      case Value::Ocp:     return "CURR:LIM " + QByteArray::number(value, 'f', 3);
      case Value::Voltage: break;
    }
    return m_commands.voltageSet + number(value, 2, m_commands.voltageWidth);
  }

  /// @p value with @p decimals, zeros in front up to @p width characters
  static QByteArray number(double value, int decimals, int width)
  {
    return QString::number(value, 'f', decimals).rightJustified(width, QLatin1Char('0')).toLatin1();
  }

  void gotAnswer(const QByteArray &asked, const QString &answer)
  {
    bool ok = false;
    const QString reply = answer.trimmed();
    const double value = reply.toDouble(&ok);
    if (Scpi::sameCommand(asked, "STATUS?"))   // Korad: the output comes as powerStatus
      return;
    if (Scpi::sameCommand(asked, QByteArrayLiteral("OUTP?")))
    {
      // only these words: "0.000" is the late answer to another question (R26-16)
      if (reply == QLatin1String("1") || reply.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0)
        confirmOutput(0, true);
      else if (reply == QLatin1String("0") || reply.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0)
        confirmOutput(0, false);
      return;
    }
    if (!ok || !std::isfinite(value)) return;
    for (const Value v : kAllValues)
      if (Scpi::sameCommand(asked, query(v)))
      {
        confirmValue(0, v, value);
        return;
      }
  }

  MeterConnection *m_connection;
  DeviceLink *m_link = nullptr;
  SupplyCommands m_commands;
  double m_voltageMax = 60;
  double m_currentMax = 10;
};
} // namespace

MeterController::MeterController(QObject *parent, ServiceHost *host, Kind kind)
  : QObject(parent)
  , m_dmm(kind == Kind::Device ? new MeterConnection(this) : nullptr)
  , m_alarms(new AlarmManager(this))
  , m_recorder(new RecordingStore(this))
  , m_scpiDevice(new ScpiDevice(this))
  , m_host(host ? host : new ServiceHost(this))
{
  qRegisterMetaType<Reading>();
  m_host->scpi()->addDevice(m_scpiDevice);
  connect(m_host, &ServiceHost::statusChanged, this, &MeterController::scpiStatusChanged);
  connect(m_host, &ServiceHost::error, this, &MeterController::error);
  updateScpiName();
  // SCPI's "connected" (INPut?, STAT:QUES? bit 2) is the link itself: lost
  // and reconnecting (a Bluetooth meter switched off) is not connected
  connect(this, &MeterController::linkStateChanged, this, [this](MeterConnection::LinkState state)
  {
    m_scpiDevice->setConnected(state == MeterConnection::LinkState::Connected);
    // the gap the recorder stands in is one of a lost connection, not of a silent meter
    if (state == MeterConnection::LinkState::Error && !(m_actions && m_actions->hasPort()))
      m_recorder->setGapCause(SampleFlag::GapLost);
  });
  if (m_dmm)
  {
    connect(m_dmm, &MeterConnection::response, this, &MeterController::responseSLOT);
    connect(m_dmm, &MeterConnection::error, this, &MeterController::error);
    connect(m_dmm, &MeterConnection::linkStateChanged, this, &MeterController::linkStateChanged);
  }

  // the recorder keeps every reading of the main value, and a gap where it
  // went stale
  connect(this, &MeterController::reading, m_recorder, &RecordingStore::setReading);
  // in its base unit, as the values come (the graph sets the same)
  connect(this, &MeterController::unitChanged, m_recorder,
          [this](const QString &unit) { m_recorder->setUnit(SiPrefix::split(unit).baseUnit); });
  // with why, when it is more than a silent meter: the port given away on
  // purpose, or the connection lost
  connect(this, &MeterController::staleChanged, m_recorder, [this](bool stale)
  {
    const quint32 cause = m_actions && m_actions->hasPort() ? SampleFlag::GapPause
                          : linkState() == MeterConnection::LinkState::Error ? SampleFlag::GapLost : 0u;
    m_recorder->setStale(stale, cause);
  });
  connect(m_recorder, &RecordingStore::runningChanged, this, &MeterController::setRecording);
  // another function at the meter ended the recording: say so, and mark
  // where in the graph
  connect(m_recorder, &RecordingStore::functionChanged, this, [this](const QString &from, const QString &to)
  {
    Q_EMIT error(tr("Recording stopped: the meter measures %2 now, not %1").arg(from, to));
    Q_EMIT markRequested(QColor(0xff, 0x8c, 0x00), tr("Function changed"), true, false);
  });

  AlarmActions::Hooks hooks;
  hooks.mayStartRecording = [this](QString *why) { return mayStartRecording(why); };
  hooks.portOpen = [this] { return m_dmm && m_dmm->isOpen(); };
  hooks.releasePort = [this](bool released)
  {
    // the recording goes on: no readings while the program runs
    if (released)
      m_recorder->setStale(true, SampleFlag::GapPause);
    Q_EMIT portReleased(released);
  };
  hooks.runScript = [this](const QString &name, const QProcessEnvironment &env) { return runAlarmScript(name, env); };
  m_actions = new AlarmActions(hooks, this);
  connect(m_actions, &AlarmActions::error, this, &MeterController::error);
  connect(m_actions, &AlarmActions::info, this, &MeterController::info);
  connect(m_actions, &AlarmActions::recordingRequested, this, &MeterController::recordingRequested);
  connect(m_actions, &AlarmActions::markRequested, this, &MeterController::markRequested);
  connect(m_actions, &AlarmActions::outputRequested, this, &MeterController::outputRequested);
  connect(m_alarms, &AlarmManager::raised, this, &MeterController::onAlarmRaised);
  connect(m_alarms, &AlarmManager::cleared, this, [this](int index, const Alarm &alarm)
  {
    Q_EMIT info(tr("%1 cleared").arg(Alarm::title(alarm.name)));
    m_actions->cleared(alarm, valueUnit(alarm.value.id));
    Q_EMIT alarmCleared(index, alarm);
    updateBanner();
  });

  // What a SCPI command starts in the UI runs after the command: a dialog it
  // opens (the length of a recording, a port without access) must not spin an
  // event loop inside the server, where the client may go away meanwhile. The
  // checks stay at once, so the error queue answers the next command; they
  // count what is checked but not run yet, and the run checks once more.
  connect(m_scpiDevice, &ScpiDevice::startRecording, this, [this]
  {
    QString why;
    if (m_startPending)
      why = tr("already starting, the recording goes on");
    if (!m_startPending && mayStartRecording(&why))
    {
      m_startPending = true;
      // a refusal on the way is the error of the client that sent INIT
      QMetaObject::invokeMethod(this, [this, client = m_host->scpi()->client()]
      {
        QString why;
        ScpiServer *scpi = m_host->scpi();
        const quintptr before = scpi->client();
        scpi->setClient(client);
        if (mayStartRecording(&why))
          Q_EMIT recordingRequested(true);   // pending until it returns
        else
          Q_EMIT info(tr("SCPI: %1").arg(why));
        scpi->setClient(before);
        m_startPending = false;
      }, Qt::QueuedConnection);
    }
    else
    {
      m_host->scpi()->pushError(-213, "Init ignored");
      Q_EMIT info(tr("SCPI: %1").arg(why));
    }
  });
  connect(m_scpiDevice, &ScpiDevice::stopRecording, this, [this]
  {
    QMetaObject::invokeMethod(this, [this] { Q_EMIT recordingRequested(false); }, Qt::QueuedConnection);
  });
  connect(m_scpiDevice, &ScpiDevice::connectRequested, this, [this](bool on)
  {
    // INPut OFF also ends a connection that is lost and being reopened
    if (on == m_connectPending.value_or(isWanted()))
      return;
    m_connectPending = on;
    QMetaObject::invokeMethod(this, [this, on]
    {
      if (on != isWanted())
        Q_EMIT connectRequested(on);   // may show a dialog: pending until it returns
      if (m_connectPending == on)
        m_connectPending.reset();
    }, Qt::QueuedConnection);
  });
  connect(m_scpiDevice, &ScpiDevice::resetMinMaxRequested, this, &MeterController::resetMinMax);
  connect(m_scpiDevice, &ScpiDevice::acknowledgeAlarmsRequested, this, &MeterController::acknowledgeAlarms);
  connect(m_scpiDevice, &ScpiDevice::markRequested, this, [this](const QString &title, const QString &note)
  {
    // a note in the graph, a mark in the readings table
    Q_EMIT noteRequested(title, note);
    Q_EMIT markRequested(QColor::fromRgba(RecordingStore::kNoteColor), title, false, true);
  });
  installScpiSources();

  m_clock.start();
  startTimer(100);   // the stale check and the alarms' time base
}

MeterController::~MeterController() = default;

void MeterController::setModel(const QString &model)
{
  m_model = model;
  if (m_dmm)
    m_dmm->setName(model);
  m_scpiDevice->setModel(model);
}

void MeterController::setAlarms(const QList<Alarm> &alarms)
{
  const bool other = Alarm::listToJson(alarms) != Alarm::listToJson(m_alarms->alarms());
  m_alarms->setAlarms(alarms);
  updateBanner();
  if (other)
    Q_EMIT alarmsChanged(alarms);
}

void MeterController::setLimitTest(const LimitTest &test)
{
  m_limitTest = test;
  Q_EMIT limitTestChanged(m_limitTest);
  m_verdict = LimitTest::NoVerdict;
  Q_EMIT limitJudged(m_limitTest.value.id, m_verdict, std::nan(""));
  resetLimitCount();
}

void MeterController::resetLimitCount()
{
  m_limitCount = LimitTest::Count();
  Q_EMIT limitCountChanged(m_limitCount);
}

void MeterController::configure(const MeterSetup &setup)
{
  if (!m_dmm)
    return;
  m_dmm->setDmmInfo(setup.info);
  m_dmm->setDevice(setup.device);
  m_dmm->setFormat(setup.format);
  m_dmm->setFramesPerReading(setup.info.framesPerReading);
  m_dmm->setCompanion(setup.companionCommand, setup.companionAutostart);
  m_dmm->setPassword(setup.password);
  m_dmm->setModbusAddress(setup.modbusAddress);
  setDisplayCounts(setup.info.display);
  setupPowerSupply();
}

OutputDevice *MeterController::outputDevice() const
{
  if (m_powerSupply)
    return m_powerSupply;
  if (m_generator)
    return m_generator;
  if (m_load)
    return m_load;
  return m_relays;
}

bool MeterController::offPending() const
{
  const OutputDevice *device = outputDevice();
  return device && device->offPending();
}

QList<int> MeterController::offPendingChannels() const
{
  const OutputDevice *device = outputDevice();
  return device ? device->offPendingChannels() : QList<int>();
}

void MeterController::switchOff(const QList<int> &channels)
{
  if (OutputDevice *device = outputDevice())
    for (int ch : channels)
      device->switchOff(ch);
}

QList<DeviceFunction> MeterController::functions() const
{
  if (m_dmm && (m_dmm->format() == FrameFormat::OwonSPE || m_dmm->format() == FrameFormat::Korad
                || m_dmm->format() == FrameFormat::OwonP4000))
    return { { QStringLiteral("psu"), tr("Power supply"), DeviceFunction::Kind::Supply,
               { DecoderOwonSPM::Voltage, DecoderOwonSPM::Current, DecoderOwonSPM::Power } } };
  if (m_dmm && (m_dmm->format() == FrameFormat::RDTechDPS || m_dmm->format() == FrameFormat::RDTechRD))
    return { { QStringLiteral("psu"), tr("Power supply"), DeviceFunction::Kind::Supply,
               { DecoderRDTech::Voltage, DecoderRDTech::Current, DecoderRDTech::Power } } };
  if (m_dmm && m_dmm->format() == FrameFormat::OwonSPM)
    return { { QStringLiteral("psu"), tr("Power supply"), DeviceFunction::Kind::Supply,
               { DecoderOwonSPM::Voltage, DecoderOwonSPM::Current, DecoderOwonSPM::Power } },
             { QStringLiteral("dmm"), tr("Multimeter"), DeviceFunction::Kind::Measurement,
               { DecoderOwonSPM::Multimeter } } };
  // the generator first: the device's main window shows an output's front
  if (m_dmm && m_dmm->format() == FrameFormat::OwonSDS)
    return { { QStringLiteral("gen"), tr("Generator"), DeviceFunction::Kind::Generator, {} },
             { QStringLiteral("scope"), tr("Oscilloscope"), DeviceFunction::Kind::Measurement,
               { DecoderOwonSDS::Ch1PeakToPeak, DecoderOwonSDS::Ch1Frequency, DecoderOwonSDS::Ch1Rms,
                 DecoderOwonSDS::Ch2PeakToPeak } } };
  if (m_dmm && (m_dmm->format() == FrameFormat::RigolDG || m_dmm->format() == FrameFormat::SiglentSDG
                || m_dmm->format() == FrameFormat::JDS6600 || describedGenerator(m_dmm)))
    return { { QStringLiteral("gen"), tr("Generator"), DeviceFunction::Kind::Generator, {} } };
  return {};
}

QString MeterController::nameOf(int id) const
{
  const QList<DeviceFunction> all = functions();
  for (const DeviceFunction &f : all)
    if (all.size() > 1 && f.ids.contains(id))
      return QString("%1 · %2").arg(deviceName(), f.name);
  return deviceName();
}

void MeterController::setupPowerSupply()
{
  // an "x in 1" device's functions for QTDMM:FUNCtion:CATalog? (channel = id + 1)
  QList<ScpiDevice::Function> functions;
  for (const DeviceFunction &f : this->functions())
  {
    ScpiDevice::Function sf { f.key, f.name, {} };
    for (int id : f.ids)
      sf.channels << id + 1;
    functions << sf;
  }
  m_scpiDevice->setFunctions(functions.size() > 1 ? functions : QList<ScpiDevice::Function>());

  delete m_powerSupply;
  m_powerSupply = nullptr;
  if (m_dmm && (m_dmm->format() == FrameFormat::OwonSPM || m_dmm->format() == FrameFormat::OwonSPE
                || m_dmm->format() == FrameFormat::Korad || m_dmm->format() == FrameFormat::OwonP4000))
  {
    m_powerSupply = new PolledPowerSupply(m_dmm, m_dmm->dmmInfo().model,
                                          m_dmm->format() == FrameFormat::Korad ? kKoradCommands : kOwonCommands, this);
  }
  else if (m_dmm && (m_dmm->format() == FrameFormat::RDTechDPS || m_dmm->format() == FrameFormat::RDTechRD))
  {
    // Modbus register writes, confirmed by the next read
    m_powerSupply = new RdtechPowerSupply(m_dmm, m_dmm->dmmInfo().model, this);
  }
  else if (m_dmm && m_dmm->format() == FrameFormat::ScpiPsu)
  {
    // a SCPI bench supply, all its channels (Rigol DP, Keysight E36300, R&S)
    m_powerSupply = new ScpiPowerSupply(m_dmm, DecoderScpiPsu::supplyOf(m_dmm->dmmInfo().model), this);
  }
  else if (m_dmm && m_dmm->format() == FrameFormat::ScpiCustom)
  {
    // a supply by its device description; without limits or a way to switch
    // it off it is a meter like any other
    const ScpiDescription *d = ScpiDescription::of(m_dmm->dmmInfo().model);
    if (d && d->supply && d->supply->settable())
      m_powerSupply = new ScpiPowerSupply(m_dmm, *d->supply, this);
  }
  m_scpiDevice->setPowerSupply(m_powerSupply);   // SOURce, OUTPut
  delete m_generator;
  m_generator = nullptr;
  if (m_dmm && m_dmm->format() == FrameFormat::OwonSDS)
  {
    m_generator = new OwonSdsGenerator(m_dmm, this);
  }
  else if (m_dmm && m_dmm->format() == FrameFormat::RigolDG)
  {
    m_generator = new ScpiFunctionGenerator(m_dmm, DecoderRigolDG::generatorOf(m_dmm->dmmInfo().model), this);
  }
  else if (m_dmm && m_dmm->format() == FrameFormat::SiglentSDG)
  {
    m_generator = new SiglentSdgGenerator(m_dmm, m_dmm->dmmInfo().model, this);
  }
  else if (m_dmm && m_dmm->format() == FrameFormat::JDS6600)
  {
    m_generator = new Jds6600Generator(m_dmm, this);
  }
  else if (const ScpiGenerator *described = describedGenerator(m_dmm))
  {
    m_generator = new ScpiFunctionGenerator(m_dmm, *described, this);
  }
  m_scpiDevice->setFunctionGenerator(m_generator);   // SOURce, OUTPut
  delete m_load;
  m_load = nullptr;
  if (m_dmm && m_dmm->format() == FrameFormat::ScpiLoad)
    m_load = new ScpiElectronicLoad(m_dmm, DecoderScpiLoad::loadOf(m_dmm->dmmInfo().model), this);
  else if (const ScpiLoad *described = describedLoad(m_dmm))
    m_load = new ScpiElectronicLoad(m_dmm, *described, this);
  m_scpiDevice->setElectronicLoad(m_load);   // FUNCtion, CURRent ..., INPut
  delete m_relays;
  m_relays = nullptr;
  if (m_dmm && !m_dmm->relayOutputs().isEmpty())
  {
    m_relays = new MeterRelayCard(m_dmm, this);
    // the names and exemptions of the entry, and back to it when changed
    m_relays->setSettingsJson(m_relaySettings);
    connect(m_relays, &RelayCard::settingsChanged, this, [this]
    {
      m_relaySettings = m_relays->settingsJson();
      Q_EMIT relaySettingsChanged(m_relaySettings);
    });
  }
  if (m_dmm)   // a node's card is the node's (setScpiRelayCard())
    m_scpiDevice->setRelayCard(m_relays);   // ROUTe, OUTPut
  // whichever it is: for the emergency off (E-Stop in the status bar, Ctrl+Pause, closing
  // the bench); it leaves the registry on its own when deleted (R21-01)
  OutputRegistry::instance().add(m_powerSupply);
  OutputRegistry::instance().add(m_generator);
  OutputRegistry::instance().add(m_load);
  OutputRegistry::instance().add(m_relays);
}

bool MeterController::connectMeter(bool on, bool waitForDevice)
{
  bool ok = true;
  m_stale.reset();   // a new connection has its own rhythm
  if (!m_dmm)
  {
    // a node runs or stops; NodeRunner follows linkStateChanged()
    m_nodeWanted = on;
    setNodeState(on ? MeterConnection::LinkState::Connecting : MeterConnection::LinkState::Closed);
  }
  else if (on)
    ok = m_dmm->open(waitForDevice);
  else
    m_dmm->close();
  const bool open = m_dmm ? m_dmm->isOpen() : m_nodeWanted;
  // a "no readings" alarm watches a connected meter, so its clock starts here
  m_alarms->setConnected(open, QDateTime::currentMSecsSinceEpoch());
  if (!open && m_verdict != LimitTest::NoVerdict)
  {
    m_verdict = LimitTest::NoVerdict;
    Q_EMIT limitJudged(m_limitTest.value.id, m_verdict, std::nan(""));
  }
  return ok;
}

bool MeterController::isWanted() const
{
  return m_dmm ? m_dmm->isWanted() : m_nodeWanted;
}

MeterConnection::LinkState MeterController::linkState() const
{
  return m_dmm ? m_dmm->linkState() : m_nodeState;
}

QString MeterController::errorString() const
{
  return m_dmm ? m_dmm->errorString() : m_nodeError;
}

QString MeterController::shortState() const
{
  if (m_dmm)
    return m_dmm->shortState();
  // a node: "off" while stopped, "waiting" while an input is missing
  switch (m_nodeState)
  {
    case MeterConnection::LinkState::Closed: return tr("off");
    case MeterConnection::LinkState::Timeout: return tr("waiting");
    default: return QString();
  }
}

const DmmDecoder::DMMInfo &MeterController::sourceInfo() const
{
  return m_dmm ? m_dmm->dmmInfo() : m_nodeInfo;
}

void MeterController::setNodeInfo(const DmmDecoder::DMMInfo &info)
{
  m_nodeInfo = info;
}

void MeterController::setNodeState(MeterConnection::LinkState state, const QString &detail, const QString &brief)
{
  if (m_dmm || (state == m_nodeState && detail == m_nodeError && brief == m_nodeBrief))
    return;
  m_nodeState = state;
  m_nodeError = detail;
  m_nodeBrief = brief;
  Q_EMIT linkStateChanged(state, detail);
}

bool MeterController::pressKey(const QString &key)
{
  return m_dmm && m_dmm->sendKey(key);
}

void MeterController::setRecording(bool on)
{
  m_scpiDevice->setRecording(on);
}

void MeterController::timerEvent(QTimerEvent *)
{
  // a value older than the meter's rhythm allows is no value any more
  // (kern_spezifikation §4.3): the recorder gets a gap, not the old value
  const qint64 t = m_clock.elapsed();
  m_recorder->setStaleAfter(int(m_stale.maxAgeMs()));
  // a held value stays: a meter in HOLD may send nothing (OWON CM2100B)
  const bool stale = m_stale.stale(t) && !m_lastMain.hold;
  if (stale != m_staleShown)
  {
    m_staleShown = stale;
    Q_EMIT staleChanged(stale);
  }
  m_alarms->tick(QDateTime::currentMSecsSinceEpoch());
}

void MeterController::responseSLOT(const DmmDecoder::DmmResponse &response)
{
  // the one place the decoders' strings are read is ReadingAdapter
  m_adapter.setFormat(m_dmm ? m_dmm->format() : FrameFormat::Invalid);
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  const QString from = source();
  for (const PortSample &ps : m_adapter.adapt(response, now))
  {
    Reading rd = ReadingAdapter::reading(ps);
    rd.source = from;
    publish(rd);
  }
}

void MeterController::setInstanceId(const QString &id)
{
  m_instanceId = id;
  updateScpiName();
}

void MeterController::setDevice(const QString &id, const QString &name)
{
  m_deviceId = id;
  const bool renamed = name != m_deviceName;
  m_deviceName = name;
  if (m_dmm)
    m_dmm->setConsoleName(name);
  updateScpiName();
  if (renamed)
    Q_EMIT deviceNameChanged(name);
}

void MeterController::updateScpiName()
{
  m_scpiDevice->setName(m_deviceName.isEmpty() ? m_instanceId : m_deviceName);
}

QString MeterController::source() const
{
  return m_deviceId.isEmpty() ? "instance:" + m_instanceId : "device:" + m_deviceId;
}

void MeterController::publish(const Reading &in)
{
  // the limit test's verdict goes with the reading as flags, so the
  // recording and the readings table keep it
  Reading rd = in;
  const bool judged = m_limitTest.enabled && m_limitTest.value.matches(rd) && !(rd.id > 0 && rd.text.isEmpty());
  if (judged)
  {
    m_verdict = rd.noNumber() ? LimitTest::NoVerdict : m_limitTest.judge(rd.value, rd.overload, rd.text.trimmed().startsWith('-'));
    rd.flags = (rd.flags & ~quint32(SampleFlag::Limit)) | LimitTest::flags(m_verdict);
    if (m_verdict != LimitTest::NoVerdict)
    {
      m_limitCount.add(m_verdict);
      Q_EMIT limitCountChanged(m_limitCount);
    }
  }
  const double dval = rd.value;
  const QString &val = rd.text;
  const QString &unit = rd.unit;
  const bool hold = rd.hold;
  const int id = rd.id;
  const qint64 now = rd.msecs;
  const bool overload = rd.overload;
  const QString &baseUnit = rd.baseUnit;

  // the meter's secondary display is off (an empty second value): the views
  // clear it, but it is no reading - not logged, not published
  if (id > 0 && val.isEmpty())
  {
    Q_EMIT reading(rd);
    return;
  }

  // min/max follow their value (setMinMaxValue()); a held display is the
  // old reading again, so it does not count
  bool newMin = false;
  bool newMax = false;
  if (id == 0 && !hold)
  {
    // the unit of the value (prefix and base unit), which is the display's
    // but for Victron's time to go: shown in h from an hour on, its values min
    const QString valueUnit = rd.prefix + baseUnit;
    if (m_lastUnit != valueUnit)
      Q_EMIT unitChanged(valueUnit);
    m_lastUnit = valueUnit;
  }
  bool valueMinMaxNew = false;
  if (!hold && id >= 0 && id < kMaxValues)
  {
    const MinMaxMemory::Result mm = m_valueMinMax[size_t(id)].feed(rd);
    valueMinMaxNew = mm.reset || mm.newMin || mm.newMax;
  }
  if (id == m_minMaxId && !hold)
  {
    // kept across a range change (mV -> V), afresh on another port
    const MinMaxMemory::Result mm = m_minMax.feed(rd);
    if (mm.reset)
      Q_EMIT minMaxReset();
    newMin = mm.newMin;
    newMax = mm.newMax;
  }

  Q_EMIT reading(rd);
  // a fault word ("FUSE"): said once when it comes, a mark where it began
  const QString fault = rd.fault() ? val.trimmed() : QString();
  if (fault != m_valueFault.value(id))
  {
    if (!fault.isEmpty())
    {
      Q_EMIT error(tr("The meter shows %1").arg(fault));
      Q_EMIT markRequested(QColor(0xd3, 0x2f, 0x2f), fault, true, true);
    }
    m_valueFault[id] = fault;
  }
  if (newMax)
    Q_EMIT maximumChanged(m_minMax.maximum(), val, unit);
  if (newMin)
    Q_EMIT minimumChanged(m_minMax.minimum(), val, unit);
  if (valueMinMaxNew)
    emitValueMinMax(id);

  m_lastReadings[id] = rd;
  if (id == 0)
  {
    m_lastMain = rd;
    m_stale.arrived(m_clock.elapsed());
    m_overload = overload;
    if (m_baseUnit != baseUnit)
    {
      m_baseUnit = baseUnit;
      Q_EMIT baseUnitChanged(baseUnit);
    }
  }

  // the alarms on this value
  if (!baseUnit.isEmpty())
    m_valueUnits[id] = baseUnit;
  m_valueOverload[id] = overload;
  m_alarms->feed(dval, overload, now, id, rd.source);

  // the limit test's verdict (judged above) to the views
  if (judged)
    Q_EMIT limitJudged(id, m_verdict, overload || m_verdict == LimitTest::NoVerdict ? std::nan("") : m_limitTest.deviation(dval));

  ScpiServer::Reading r;
  r.value = dval;
  r.unit = baseUnit;
  r.port = rd.port;
  r.range = rd.range;
  r.hold = hold;
  r.overload = overload;
  r.valid = !rd.noNumber();   // no number shown: no measurement (NaN)
  r.msecs = now;
  m_scpiDevice->setReading(id, r);
}

bool MeterController::mayStartRecording(QString *why) const
{
  QString reason;
  if (m_recorder->state() == RecordingStore::Record)
    reason = tr("already recording, the recording goes on");
  else if (m_recorder->state() == RecordingStore::View && m_recorder->dirty() && !m_followsWindow)
    reason = tr("start ignored, the recording shown is not saved yet");
  if (why)
    *why = reason;
  return reason.isEmpty();
}

namespace
{
// a file name only, and one on every system: letters, digits, " _.()-";
// no drive or stream (':'), no device name of Windows, no other format
bool plainFileName(const QString &name)
{
  static const QRegularExpression chars(R"(^[\w .()-]+$)", QRegularExpression::UseUnicodePropertiesOption);
  static const QRegularExpression device(R"(^(CON|PRN|AUX|NUL|COM\d|LPT\d)$)", QRegularExpression::CaseInsensitiveOption);
  const QString suffix = QFileInfo(name).suffix().toLower();
  return chars.match(name).hasMatch() && !name.startsWith('.') && !name.endsWith('.') && !name.endsWith(' ')
         && !device.match(name.section('.', 0, 0).trimmed()).hasMatch()
         && (suffix.isEmpty() || suffix == "csv" || suffix == "xlsx" || suffix == "ods"
             || suffix == RecordingFile::kSuffix || suffix == RecordingFile::kLabPlotProjectSuffix);
}
}

void MeterController::saveRecording(const QString &name, bool raw, const std::function<void(const QString &)> &done)
{
  // a client on the network names a file, no place: only into the folder
  // for recordings, and nothing there is overwritten
  if (!plainFileName(name))
    return done("-257,File name error; a file name only, .csv, .xlsx, .ods, .qtdmm-rec or .lml: " + name);
  if (m_recorder->state() == RecordingStore::Record)
    return done("-221,Settings conflict; recording, stop it first");
  if (m_recorder->state() != RecordingStore::View || m_recorder->count() == 0)
    return done("-221,Settings conflict; nothing recorded");
  const QString dir = m_saveDir.isEmpty()
                        ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/QtDMM"
                        : m_saveDir;
  const QString path = dir + '/' + (QFileInfo(name).suffix().isEmpty() ? name + ".csv" : name);
  // one being written is not there yet, for no meter of this process; not
  // every system tells "a" from "A"
  static QSet<QString> writing;
  const QString key = path.toCaseFolded();
  if (QFileInfo::exists(path) || writing.contains(key))
    return done("-257,File name error; exists already: " + QFileInfo(path).fileName());
  if (!QDir().mkpath(dir))
    return done("-250,Mass storage error; " + dir);
  writing.insert(key);
  // goes with the export, also when this meter is closed meanwhile
  const std::shared_ptr<void> taken(nullptr, [key](void *) { writing.remove(key); });
  auto *save = new RecordingExport(this);
  save->start(exportJob(path, raw), [this, save, path, done, taken](bool ok, const QString &error)
  {
    save->deleteLater();
    if (!ok)
      return done("-250,Mass storage error; " + (error.isEmpty() ? QStringLiteral("cancelled") : error));
    // the name in the status line, the path in its tooltip (the second line)
    Q_EMIT info(tr("SCPI: recording saved as %1").arg(QFileInfo(path).fileName()) + '\n' +
                QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()));
    done({});
  });
}

RecordingExport *MeterController::savingRecording() const
{
  const QList<RecordingExport *> saves = findChildren<RecordingExport *>(Qt::FindDirectChildrenOnly);
  const auto it = std::find_if(saves.cbegin(), saves.cend(), [](const RecordingExport *s) { return s->running(); });
  return it == saves.cend() ? nullptr : *it;
}

void MeterController::recordingSources(QList<int> &extras, QList<RecordingStore::Foreign> &foreign,
                                       QJsonArray &devices, const QList<ValueRef> &only) const
{
  auto wanted = [&only](const QString &source, int id) { return only.isEmpty() || only.contains(ValueRef(id, source)); };
  for (int i = 0; i < m_recorder->extraCount(); ++i)
    if (wanted(source(), m_recorder->extra(i).id))
      extras << i;
  // all values of the meters that recorded with it (or the ones asked for)
  devices << recordingInfo();
  for (MeterController *other : m_recordedWith ? m_recordedWith() : QList<MeterController *>())
  {
    RecordingStore *store = other->recorder();
    QList<int> ids{ 0 };
    for (int i = 0; i < store->extraCount(); ++i)
      if (!ids.contains(store->extra(i).id))
        ids << store->extra(i).id;
    bool any = false;
    for (int id : std::as_const(ids))
      if (wanted(other->source(), id))
      {
        foreign << RecordingStore::Foreign{ store, id, other->deviceName() };
        any = true;
      }
    if (any)
      devices << other->recordingInfo();
  }
}

RecordingExport::Job MeterController::exportJob(const QString &path, bool raw, const QList<ValueRef> &only,
                                                const RecordingFile::Columns &columns) const
{
  QList<int> extras;
  QList<RecordingStore::Foreign> foreign;
  QJsonArray devices;
  recordingSources(extras, foreign, devices, only);
  RecordingExport::Job job;
  job.snapshot = m_recorder->snapshot(raw, extras, foreign, m_deviceName, QJsonObject{ { "devices", devices } });
  job.path = path;
  job.columns = columns;
  job.add(m_recorder);
  for (const RecordingStore::Foreign &f : std::as_const(foreign))
    job.add(f.store);
  return job;
}

Recording MeterController::recording() const
{
  QList<int> extras;
  QList<RecordingStore::Foreign> foreign;
  QJsonArray devices;
  recordingSources(extras, foreign, devices);
  return m_recorder->toRecording(false, extras, foreign, m_deviceName);
}

QJsonObject MeterController::recordingInfo() const
{
  QJsonObject o;
  if (!m_deviceName.isEmpty())
    o["name"] = m_deviceName;
  if (!m_model.isEmpty())
    o["model"] = m_model;
  // a logic node has no dmm(), no protocol
  if (m_dmm && m_dmm->format() != FrameFormat::Invalid)
    o["protocol"] = FrameFormat::toString(m_dmm->format());
  QJsonArray values;
  auto value = [this, &values](int id, const QString &unit)
  {
    // the quantity by its key ("voltage.dc"), not in the UI's language; the
    // meter's own name of it as the meter says it
    QJsonObject v{ { "id", id }, { "unit", unit } };
    const Reading r = lastReading(id);
    if (r.msecs > 0)
    {
      v["quantity"] = r.port.toString();
      if (!r.name.isEmpty())
        v["name"] = r.name;
    }
    values << v;
  };
  value(0, m_recorder->unit());
  for (int i = 0; i < m_recorder->extraCount(); ++i)
    value(m_recorder->extra(i).id, m_recorder->extra(i).unit);
  o["values"] = values;
  // what an alarm watches and when it rings, not what it does here
  QJsonArray alarms;
  for (const Alarm &al : m_alarms->alarms())
    alarms << al.toSharedJson();
  if (!alarms.isEmpty())
    o["alarms"] = alarms;
  if (m_limitTest.enabled)
  {
    QJsonObject t = m_limitTest.toJson();
    for (const char *key : { "high-sound", "low-sound", "pass-sound" })
      t.remove(QLatin1String(key));
    o["limit-test"] = t;
  }
  return o;
}

QString MeterController::valueName(int id) const
{
  const Reading r = lastReading(id);
  if (r.msecs <= 0)
    return QString();
  return r.name.isEmpty() ? RecordingStore::describe(r.port, r.baseUnit) : r.name;
}

int MeterController::valueCount() const
{
  const int seen = m_lastReadings.isEmpty() ? 0 : m_lastReadings.lastKey() + 1;
  return qBound(1, qMax(seen, qMax(m_valueCount, sourceInfo().valueCount())), kMaxValues);
}

void MeterController::setValueCount(int count)
{
  m_valueCount = count;
  m_scpiDevice->setChannelCount(count);
}

void MeterController::setMinMaxValue(int id)
{
  if (id == m_minMaxId)
    return;
  m_minMaxId = id;
  // the display's memory follows another value; those of the values go on
  m_minMax.clear();
  Q_EMIT minMaxReset();
}

void MeterController::resetMinMax()
{
  m_minMax.clear();
  for (MinMaxMemory &m : m_valueMinMax)
    m.clear();
  Q_EMIT minMaxReset();
  for (int id = 0; id < kMaxValues; ++id)
    emitValueMinMax(id);
  resetLimitCount();   // the counter goes with min/max
}

void MeterController::emitValueMinMax(int id)
{
  const MinMaxMemory &m = valueMinMax(id);
  const double nan = std::numeric_limits<double>::quiet_NaN();
  Q_EMIT valueMinMaxChanged(id, m.isEmpty() ? nan : m.minimum(), m.isEmpty() ? nan : m.maximum());
}

void MeterController::forgetUnit()
{
  m_lastUnit.clear();
  m_baseUnit.clear();
  m_valueUnits.clear();
  m_scpiDevice->clearReadings();   // CHANnel:CATalog? and UNIT? (@4) must not keep the previous meter
  Q_EMIT unitChanged(QString());
  Q_EMIT baseUnitChanged(QString());
}

// ---------------------------------------------------------------- alarms

QString MeterController::valueUnit(int id) const
{
  return id == 0 ? m_baseUnit : m_valueUnits.value(id);
}

void MeterController::onAlarmRaised(int index, const Alarm &alarm, double value)
{
  const QString unit = valueUnit(alarm.value.id);
  const bool overload = m_valueOverload.value(alarm.value.id);
  const QString shown = overload ? QStringLiteral("OL") : EngNumberValidator::engValue(value) + unit;
  const QString text = alarm.message.isEmpty() ? alarm.describe(unit) : alarm.message;
  Q_EMIT error(tr("%1: %2 (%3)").arg(Alarm::title(alarm.name), text, shown));

  m_actions->raised(alarm, value, unit);
  Q_EMIT alarmRaised(index, alarm, shown, text);
  updateBanner();
}

// Only a script approved on the screen before: nobody may be there to ask
// (ScriptService::runApproved()). It learns the device by its SCPI name.
QString MeterController::runAlarmScript(const QString &name, const QProcessEnvironment &env)
{
  ScriptService *scripts = m_host ? m_host->scripts() : nullptr;
  if (!scripts)
    return tr("no scripts here");
  QProcessEnvironment all = env;
  all.insert("QTDMM_ALARM_DEVICE", m_scpiDevice->scpiName());
  QString error;
  switch (scripts->runApproved(scripts->find(name), std::nullopt, &error, all))
  {
    case ScriptService::Start::Started:
      return {};
    case ScriptService::Start::Unknown:
      return tr("there is no such script");
    case ScriptService::Start::NotApproved:
      return tr("run it once from Scripts first, to approve it");
    case ScriptService::Start::Running:
      return tr("it is still running");
    case ScriptService::Start::Failed:
      break;
  }
  return error;
}

void MeterController::acknowledgeAlarms()
{
  m_alarms->acknowledgeAll();
  updateBanner();
}

// One line per raised alarm (acknowledged ones are silent), on the colour
// of the first one.
void MeterController::updateBanner()
{
  QStringList lines;
  QColor color;
  const QList<Alarm> &list = m_alarms->alarms();
  for (int i = 0; i < list.size(); ++i)
  {
    if (m_alarms->state(i) != AlarmManager::Raised || !list[i].banner)
      continue;
    const Alarm &al = list[i];
    lines << QString("%1: %2").arg(al.name, al.message.isEmpty() ? al.describe(valueUnit(al.value.id)) : al.message);
    if (!color.isValid())
      color = al.color;
  }
  Q_EMIT alarmBannerChanged(lines.join('\n'), color);

  // the display: the newest raised alarm that colours it, acknowledged or not
  const QColor alert = m_alarms->displayColor();
  if (alert != m_alertColor)
  {
    m_alertColor = alert;
    Q_EMIT alertColorChanged(alert);
  }
}

// ---------------------------------------------------------------- SCPI

// What the QTDMM: and CALCulate queries read: the min/max memory, the
// recording, the alarms and the meter's keys
void MeterController::installScpiSources()
{
  ScpiServer::Sources s;
  auto statsOf = [](const MinMaxMemory &m)
  {
    ScpiServer::Stats st;
    if (!m.isEmpty())
    {
      st.count = m.count();
      st.min = m.minimum();
      st.max = m.maximum();
      st.mean = m.mean();
    }
    return st;
  };
  s.stats = [this, statsOf] { return statsOf(m_minMax); };
  s.channelStats = [this, statsOf](int channel) { return statsOf(valueMinMax(channel - 1)); };
  s.clearChannelStats = [this](int channel)
  {
    if (channel >= 1 && channel <= kMaxValues)
    {
      m_valueMinMax[size_t(channel - 1)].clear();
      emitValueMinMax(channel - 1);
    }
  };
  s.recording = [this]
  {
    ScpiServer::RecordingState r;
    r.count = m_recorder->count();
    switch (m_recorder->state())
    {
      case RecordingStore::Live:   r.mode = ScpiServer::RecordingState::Live; break;
      case RecordingStore::Record: r.mode = ScpiServer::RecordingState::Record; break;
      default: r.mode = r.count ? ScpiServer::RecordingState::View : ScpiServer::RecordingState::Idle;
    }
    r.seconds = m_recorder->duration() / 1000.0;
    r.unit = m_recorder->unit();
    return r;
  };
  s.saveRecording = [this](const QString &name, bool raw, const std::function<void(const QString &)> &done)
  { saveRecording(name, raw, done); };
  s.recordingData = [this](int count, int channel)
  {
    // channel 2 and on: the series of that value used last, as the graph
    // and the export have it
    const RecordingSeries *series = channel <= 1 ? &m_recorder->series() : nullptr;
    for (int i = m_recorder->extraCount() - 1; i >= 0 && !series; --i)
      if (m_recorder->extra(i).id == channel - 1)
        series = &m_recorder->extra(i);
    QList<ScpiServer::Point> points;
    if (!series)
      return points;
    for (int i = std::max(0, series->count() - count); i < series->count(); ++i)
    {
      const RawPoint &p = series->at(i);
      points.append({ p.t / 1000.0, p.value, p.quality == Quality::Overload });
    }
    return points;
  };
  s.alarms = [this]
  {
    QList<ScpiServer::AlarmState> alarms;
    const QList<Alarm> &list = m_alarms->alarms();
    for (int i = 0; i < list.size(); ++i)
      alarms.append({ list[i].name, ScpiServer::AlarmState::Level(m_alarms->state(i)) });
    return alarms;
  };
  s.alarmDefinitions = [this]
  {
    QJsonArray out;
    for (const Alarm &al : m_alarms->alarms())
      out << al.toSharedJson();
    return out;
  };
  // a client sets what an alarm watches and when it rings; what it does on
  // this computer (sound, program, scripts) stays as it was, a new one beeps.
  // A script would start with its own approval, past the settings for
  // starting scripts and switching outputs over SCPI
  s.defineAlarm = [this](const QJsonObject &o, bool outputs)
  {
    QList<Alarm> list = m_alarms->alarms();
    Alarm al = Alarm::fromJson(o);
    const auto it = std::find_if(list.begin(), list.end(), [&](const Alarm &a) { return a.name == al.name; });
    const Alarm local = it != list.end() ? *it : Alarm();
    al.sound = local.sound;
    al.clearSound = local.clearSound;
    al.command = local.command;
    al.script = local.script;
    al.clearScript = local.clearScript;
    al.disconnect = local.disconnect;
    // without the permission to switch outputs the switching stays as it was
    if (!outputs)
    {
      if (al.output != local.output || (al.output != Alarm::OutputNone
          && (al.outputDevice != local.outputDevice || al.outputChannel != local.outputChannel)))
        return QStringLiteral("-203,Command protected; remote control of outputs is off, the alarm may not switch one");
      al.outputDevice = local.outputDevice;
      al.outputChannel = local.outputChannel;
    }
    if (it != list.end())
      *it = al;
    else
      list << al;
    setAlarms(list);
    return QString();
  };
  s.deleteAlarm = [this](const QString &name)
  {
    QList<Alarm> list = m_alarms->alarms();
    if (name.isEmpty())
      list.clear();
    else if (!list.removeIf([&](const Alarm &a) { return a.name == name; }))
      return QStringLiteral("-224,Illegal parameter value; no such alarm");
    setAlarms(list);
    return QString();
  };
  s.keys = [this] { return m_dmm ? m_dmm->keys() : QStringList(); };
  s.pressKey = [this](const QString &key) { return pressKey(key); };
  s.resetNode = [this]
  {
    NodeRunner *runner = NodeRunner::of(this);
    if (runner)
      runner->reset();
    return runner != nullptr;
  };
  s.limitTest = [this] { return m_limitTest; };
  s.setLimitTest = [this](const LimitTest &test) { setLimitTest(test); };
  s.verdict = [this] { return m_verdict; };
  s.limitCount = [this] { return m_limitCount; };
  s.clearLimitCount = [this] { resetLimitCount(); };
  m_scpiDevice->setSources(std::move(s));
}

void MeterController::setScpiPowerSupply(PowerSupply *supply)
{
  m_scpiDevice->setPowerSupply(supply);
}

void MeterController::setScpiFunctionGenerator(FunctionGenerator *generator)
{
  m_scpiDevice->setFunctionGenerator(generator);
}

void MeterController::setScpiElectronicLoad(ElectronicLoad *load)
{
  m_scpiDevice->setElectronicLoad(load);
}

void MeterController::setRelaySettings(const QJsonObject &settings)
{
  m_relaySettings = settings;
  if (m_relays)
  {
    const QSignalBlocker block(this);   // not back to the entry it came from
    m_relays->setSettingsJson(settings);
  }
}

void MeterController::setScpiRelayCard(RelayCard *relays)
{
  m_scpiDevice->setRelayCard(relays);
}

void MeterController::applyScpi(const ScpiConfig &config)
{
  m_host->apply(config, m_instanceId, m_model);
}

QList<ServiceState> MeterController::services() const
{
  return m_host->services();
}

void MeterController::setScreenshotSource(std::function<QByteArray(const QByteArray &)> source)
{
  m_host->setScreenshotSource(std::move(source));
}
