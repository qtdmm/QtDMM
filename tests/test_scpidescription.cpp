// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// SCPI instruments described in a JSON file (ScpiDescription): what a file
// may say and how a wrong one is refused, the folder's files in the device
// table, the questions and readings of DecoderScpiCustom, and an instrument
// on a local socket read by its file - also one whose file is gone.

#include <QtCore>
#include <QtNetwork>

#include "device/decoders/scpi_custom.h"
#include "device/discovery/discovery.h"
#include "device/meterconnection.h"
#include "device/metersetup.h"
#include "device/scpi/scpidescription.h"
#include "testutil.h"

namespace
{
QByteArray file(const QByteArray &values, const QByteArray &more = {})
{
  return R"({ "vendor": "Acme", "model": "T1", )" + more + R"("values": [)" + values + "] }";
}

/// What fromJson() says is wrong with @p json; empty: nothing.
QString problem(const QByteArray &json)
{
  QString error;
  const bool ok = ScpiDescription::fromJson(json, &error).has_value();
  check(ok == error.isEmpty(), "a description or an error: " + error);
  return error;
}

void refused(const QByteArray &json, const QString &part)
{
  const QString error = problem(json);
  check(error.contains(part), QString("\"%1\" in the error, got \"%2\"").arg(part, error));
}

void write(const QString &path, const QByteArray &data)
{
  QFile f(path);
  check(f.open(QIODevice::WriteOnly) && f.write(data) == data.size(), path + " written");
}

/// The next question of @p d, answered with @p answer.
std::optional<DmmDecoder::DmmResponse> ask(DecoderScpiCustom &d, const QByteArray &question, const QByteArray &answer)
{
  const QByteArray sent = d.pollRequest();
  check(sent == question + '\n', "asked " + question + ", got " + sent.trimmed());
  return d.decode(answer + '\n', 0);
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  // 1. what a file says
  {
    QString error;
    QStringList unknown;
    const auto d = ScpiDescription::fromJson(R"({ "comment": "x", "vendor": "Acme", "model": "DMM100 *", "type": "thermometer",
      "interval": 200, "serial": { "baud": 19200, "bits": 7, "stopBits": 2, "parity": "odd", "flow": "rts" }, "colour": "red",
      "values": [ { "query": "MEAS:VOLT?", "unit": "V", "mode": "DC", "name": "Input" },
                  { "query": "MEAS:ALL?", "unit": "Ω", "field": 2, "factor": 1000 },
                  { "query": "MEAS:ALL?", "unit": "°C", "field": 3 },
                  { "query": "READ?", "function": "CONF?", "before": "INST:SEL 2", "settle": 50, "every": 4 } ] })", &error, &unknown);
    check(d.has_value(), "the example is read: " + error);
    if (d)
    {
      const DmmDecoder::DMMInfo info = d->info();
      check(info.vendor == "Acme" && info.model == "DMM100" && info.protocol == FrameFormat::ScpiCustom && info.baud == 19200
              && info.bits == 7 && info.stopBits == 2 && info.parity == 2 && info.valueCount() == 4,
            "its row of the device table");
      check(d->type == DeviceType::Thermometer && d->interval == 200, "type and interval");
      check(d->queries.size() == 3 && d->queries[1].values == QList<int>({ 1, 2 }), "the same question is asked once");
      check(d->values[1].unit == "Ohm" && d->values[1].special == "OH" && d->values[2].unit == "C" && d->values[2].special == "TE",
            "units as the decoders spell them");
      check(d->queries[2].before == "INST:SEL 2" && d->queries[2].settleMs == 50 && d->queries[2].every == 4, "before, settle, every");
    }
    check(unknown == QStringList({ "\"serial\" \"flow\"", "\"colour\"" }), "fields not known: " + unknown.join(", "));
  }

  // 2. what is refused, and the field named
  const QByteArray volt = R"({ "query": "V?", "unit": "V" })";
  check(problem(file(volt)).isEmpty(), "the shortest one");
  check(!problem("{ broken").isEmpty(), "no JSON");
  refused("[]", "object");
  refused(R"({ "model": "T1", "values": [ { "query": "V?" } ] })", "vendor");
  refused(R"({ "vendor": "Acme", "values": [ { "query": "V?" } ] })", "model");
  refused(file(""), "values");
  refused(file((volt + ",").repeated(16) + volt), "values");
  refused(file(volt, R"("type": "toaster", )"), "toaster");
  refused(file(volt, R"("interval": 1, )"), "interval");
  refused(file(volt, R"("interval": 10001, )"), "interval");
  refused(file(volt, R"("serial": { "parity": "mark" }, )"), "parity");
  refused(file(volt, R"("serial": 9600, )"), "serial");
  refused(file(R"({ "unit": "V" })"), "query");
  refused(file(R"({ "query": "VOLT 5" })"), "query");
  refused(file(volt + R"(, { "query": "A?\nOUTP ON;B?" })"), "value 2 \"query\"");
  refused(file(R"({ "query": "V?", "before": "X?" })"), "before");
  refused(file(R"({ "query": "V?", "mode": "XY" })"), "mode");
  refused(file(R"({ "query": "V?", "factor": 0 })"), "factor");
  refused(file(R"({ "query": "V?", "factor": "2" })"), "factor");
  refused(file(R"({ "query": "V?", "field": 1.5 })"), "field");
  refused(file(R"({ "query": "V?", "function": "CONF?", "unit": "V" })"), "function");
  refused(file(R"({ "query": "V?", "every": 2 })"), "every round");
  auto keys = [&](const QByteArray &list) { return file(volt, R"("keys": [)" + list + "], "); };
  check(problem(keys(R"({ "key": "dcv", "command": "CONF:VOLT" }, { "label": "Auto zero", "command": "ZERO:AUTO ON", "settle": 9 })")).isEmpty(), "keys");
  refused(keys(R"({ "command": "X" })"), "\"key\"");
  refused(keys(R"({ "key": "dcv", "label": "V", "command": "X" })"), "\"key\"");
  refused(keys(R"({ "key": "zap", "command": "X" })"), "zap");
  refused(keys(R"({ "label": "a;b", "command": "X" })"), "label");
  refused(keys(R"({ "label": "much too long a label", "command": "X" })"), "label");
  refused(keys(R"({ "label": "Zero", "command": "X" }, { "label": "ZERO", "command": "Y" })"), "key 2 \"label\"");
  refused(keys(R"({ "key": "dcv", "command": "X?" })"), "command");
  refused(keys(R"({ "key": "dcv" })"), "command");
  refused(file(volt, R"("idn": "ACME", )"), "idn");
  refused(file(volt, R"("idn": [ "ACME,T1", 5 ], )"), "idn");
  for (const char *bad : { "*RST", "*rst;CONF:VOLT", "*RCL 1", ":SYST:PRES", "OUTP ON", "OUTP2:STAT 0", ":SOUR1:OUTP 1", "INST CH1;:OUTPut ON", "OP1 1",
                           "INP ON", ":SOUR:INP:STAT 1", "LOAD ON", "VOLT 5", ":SOUR2:CURR:LEV:IMM 1", "APPL 5,1" })
    refused(file(volt, QByteArray(R"("init": [ "TRIG:COUN INF", ")") + bad + R"(" ], )"), "each connecting");
  for (const char *good : { "TRIG:COUN INF", "INIT", "VOLT:DC:NPLC 10", "INP:IMP:AUTO ON", ":SENS:VOLT:RANG:AUTO ON", "SYST:REM", "STAT:PRES", "*CLS" })
    check(ScpiDescription::notAtStart(good).isEmpty(), QString("may be sent at the start: ") + good);
  refused(file(volt, R"("init": "INIT", )"), "init");
  refused(file(volt, R"("init": [ "INIT?" ], )"), "init");
  refused(file(volt, R"("init": [ 5 ], )"), "init");
  refused(file(volt, R"("errors": 1, )"), "errors");
  refused(file(volt, R"("confirm": "X", )"), "confirm");

  // 2b. a supply: what it needs to be set, else only measured
  {
    const QByteArray limits = R"({ "uMax": 30, "iMax": 3 })";
    const QByteArray measure = R"("measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?" })";
    const QByteArray output = R"("output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" })";
    auto supply = [&](const QByteArray &channels, const QByteArray &more, const QByteArray &root = {})
    {
      return R"({ "vendor": "Acme", "model": "PSU", )" + root + R"("supply": { "channels": [ )" + channels + " ], " + measure
             + (more.isEmpty() ? "" : ", ") + more + " } }";
    };
    const QByteArray sets = R"("voltage": "VOLT", "current": "CURR", )" + output;
    QString error;
    const auto d = ScpiDescription::fromJson(supply(limits + R"(, { "name": "Aux", "uMin": -5, "uMax": 0, "iMax": 1 })",
                                                    R"("select": "INST:NSEL {ch}", "ovp": "VOLT:PROT", "mode": "OUTP:MODE?", )" + sets, R"("errors": true, )"), &error);
    check(d && d->supply && d->supply->settable() && d->readOnly.isEmpty() && d->supply->errors, "a supply that is set: " + error);
    if (d && d->supply)
    {
      check(d->type == DeviceType::PowerSupply && d->interval == 200 && d->info().valueCount() == 6, "its kind, interval and U, I, P per channel");
      check(d->supply->channels[0].name == "CH1" && d->supply->channels[1].name == "Aux" && d->supply->channels[1].uMin == -5, "its channels");
      check(d->supply->onChannel(2, "VOLT -3") == ":INST:NSEL 2;:VOLT -3", "a command for a channel");
    }
    const auto numbered = ScpiDescription::fromJson(
      R"({ "vendor": "Acme", "model": "PSU", "supply": { "channels": [ {"uMax": 30, "iMax": 3}, {"uMax": 30, "iMax": 3} ],
         "measure": { "voltage": "MEAS:VOLT? CH{ch}", "current": "MEAS:CURR? CH{ch}" }, "voltage": "CH{ch}:VOLT",
         "output": { "query": "OUTP? CH{ch}", "on": "OUTP CH{ch},ON", "off": "OUTP CH{ch},OFF" } } })", &error);
    check(numbered && numbered->supply->settable() && numbered->supply->onChannel(2, "CH{ch}:VOLT 5") == "CH2:VOLT 5"
            && numbered->supply->channelAsked("CH2:VOLT?", "CH{ch}:VOLT?") == 2, "the channel in the command: " + error);
    // only measured, and why
    auto readOnly = [&](const QByteArray &json, const QString &why)
    {
      const auto r = ScpiDescription::fromJson(json, &error);
      const bool nothing = r && r->supply && !r->supply->settable() && r->supply->plan().size() == 2
                           && (r->supply->voltage + r->supply->ovp + r->supply->outputOn).isEmpty();
      check(nothing && r->readOnly.contains(why) && r->readOnly.isEmpty() == why.isEmpty(), "only measured, \"" + why + "\": " + (r ? r->readOnly : error));
    };
    readOnly(supply(limits, ""), "");
    readOnly(supply("{}", ""), "");
    readOnly(supply(R"({ "iMax": 3 })", sets), "uMax");
    readOnly(supply(R"({ "uMax": 30 })", sets), "iMax");
    readOnly(supply(limits, R"("voltage": "VOLT")"), "query");
    readOnly(supply(limits, R"("voltage": "VOLT", "output": { "query": "OUTP?", "on": "OUTP ON" })"), "off");
    readOnly(supply(limits, R"("current": "CURR", )" + output), "voltage");
    // mistakes
    refused(supply("", sets), "channels");
    refused(supply((limits + ",").repeated(4) + limits, sets), "channels");
    refused(supply(R"({ "uMax": "30", "iMax": 3 })", sets), "uMax");
    refused(supply(R"({ "uMin": 5, "uMax": 5, "iMax": 3 })", sets), "uMax");
    refused(supply(R"({ "uMax": 30, "iMax": 0 })", sets), "iMax");
    refused(supply(limits + "," + limits, sets), "{ch}");
    refused(supply(limits, R"("select": "INST:NSEL 1")"), "select");
    refused(supply(limits, R"("select": "OUTP{ch} ON")"), "select");
    refused(supply(limits, R"("voltage": "VOLT 5")"), "voltage");
    refused(supply(limits, R"("voltage": "VOLT?")"), "voltage");
    refused(supply(limits, R"("mode": "OUTP:MODE")"), "mode");
    refused(supply(limits, R"("voltage": "VOLT", "output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP ON" })"), "off");
    refused(supply(limits, sets, R"("values": [ { "query": "V?" } ], )"), "values");
    refused(supply(limits, sets, R"("interval": 1000, )"), "interval");
    refused(R"({ "vendor": "Acme", "model": "PSU", "supply": { "channels": [ {} ] } })", "measure");
    refused(R"({ "vendor": "Acme", "model": "PSU", "supply": 5 })", "supply");
    // the log names what a file lacks, the supply is there all the same
    QTemporaryDir folder;
    write(folder.filePath("psu.json"), supply(R"({ "uMax": 30 })", sets));
    const QStringList said = ScpiDescription::loadDir(folder.path());
    check(said.size() == 1 && said[0].contains("only measured") && said[0].contains("iMax") && ScpiDescription::of("PSU"), "told: " + said.join(" | "));
  }

  // 2c. a function generator: the same rules
  {
    const QByteArray limits = R"({ "fMax": { "sine": 2e6, "square": 1e6 }, "ampMax": 10, "offsetMax": 5 })";
    const QByteArray reads = R"("frequency": "FREQ", "amplitude": "VOLT", )";
    const QByteArray output = R"("output": { "query": "OUTP?", "on": "OUTP ON", "off": "OUTP OFF" })";
    const QByteArray sets = reads + R"("shape": "FUNC", "offset": "VOLT:OFFS", )" + output;
    auto generator = [](const QByteArray &channels, const QByteArray &more, const QByteArray &root = {})
    { return R"({ "vendor": "Acme", "model": "AWG", )" + root + R"("generator": { "channels": [ )" + channels + " ], " + more + " } }"; };
    QString error;
    const auto d = ScpiDescription::fromJson(generator(limits, sets), &error);
    check(d && d->generator && d->generator->settable() && d->readOnly.isEmpty(), "a generator that is set: " + error);
    if (d && d->generator)
    {
      const FunctionGenerator::ChannelInfo c = d->generator->channels[0];
      check(d->type == DeviceType::FunctionGenerator && d->interval == 200 && d->info().valueCount() == 2, "its kind, interval and two values");
      check(c.name == "CH1" && c.fMax[0] == 2e6 && c.fMax[size_t(FunctionGenerator::Shape::Arbitrary)] == 1e6 && !c.duty && !c.symmetry, "its channel");
    }
    auto readOnly = [&](const QByteArray &json, const QString &why)
    {
      const auto r = ScpiDescription::fromJson(json, &error);
      check(r && r->generator && !r->generator->settable() && r->generator->plan().size() == 2 && r->readOnly.contains(why)
              && r->readOnly.isEmpty() == why.isEmpty(),
            "only read, \"" + why + "\": " + (r ? r->readOnly : error));
    };
    const QByteArray only = R"("frequency": "FREQ", "amplitude": "VOLT")";
    readOnly(generator("{}", only), "");
    readOnly(generator(R"({ "ampMax": 10, "offsetMax": 5 })", sets), "fMax");
    readOnly(generator(R"({ "fMax": { "sine": 1e6 }, "offsetMax": 5 })", sets), "ampMax");
    readOnly(generator(limits, reads + R"("shape": "FUNC", )" + output), "offset");
    readOnly(generator(limits, only + R"(, "shape": "FUNC", "offset": "O", "output": { "query": "OUTP?", "on": "OUTP ON" })"), "off");
    // mistakes
    refused(generator("", sets), "channels");
    refused(generator(limits + "," + limits + "," + limits, sets), "channels");
    refused(generator(limits + "," + limits, sets), "{ch}");
    refused(generator(limits, R"("frequency": "FREQ", )" + output), "amplitude");
    refused(generator(limits, sets + R"(, "duty": "DCYC?")"), "duty");
    refused(generator(limits, sets + R"(, "shapes": { "sine": "SIN;OUTP ON" })"), "sine");
    refused(generator(R"({ "fMax": {}, "ampMax": 10, "offsetMax": 5 })", sets), "fMax");
    refused(generator(R"({ "fMax": { "sine": 0 }, "ampMax": 10, "offsetMax": 5 })", sets), "sine");
    refused(generator(R"({ "fMax": { "sine": 1e6 }, "ampMax": 0, "offsetMax": 5 })", sets), "ampMax");
    refused(generator(R"({ "fMax": { "sine": 1e6 }, "ampMax": 10, "offsetMax": -5 })", sets), "offsetMax");
    refused(generator(limits, sets, R"("interval": 1000, )"), "interval");
    refused(generator(limits, sets, R"("values": [ { "query": "V?" } ], )"), "values");
    refused(generator(limits, sets, R"("supply": {}, )"), "supply");
  }

  // 2d. an electronic load: the same rules
  {
    const QByteArray ratings = R"({ "iMax": 30, "uMax": 150, "pMax": 300, "rMin": 0.1, "rMax": 5000 })";
    const QByteArray measure = R"("measure": { "voltage": "MEAS:VOLT?", "current": "MEAS:CURR?" })";
    const QByteArray mode = R"("mode": { "set": "FUNC", "cc": "CURR", "cr": "RES" })";
    const QByteArray input = R"("input": { "query": "INP?", "on": "INP ON", "off": "INP OFF" })";
    const QByteArray sets = R"("current": "CURR", "resistance": "RES", )" + mode + ", " + input;
    auto load = [&](const QByteArray &channels, const QByteArray &more, const QByteArray &root = {})
    {
      return R"({ "vendor": "Acme", "model": "EL", )" + root + R"("load": { "channels": [ )" + channels + " ], " + measure
             + (more.isEmpty() ? "" : ", ") + more + " } }";
    };
    using Mode = ElectronicLoad::Mode;
    QString error;
    const auto d = ScpiDescription::fromJson(load(ratings + ", " + ratings, R"("select": "INST:NSEL {ch}", )" + sets), &error);
    check(d && d->load && d->load->settable() && d->readOnly.isEmpty(), "a load that is set: " + error);
    if (d && d->load)
    {
      check(d->type == DeviceType::ElectronicLoad && d->interval == 200 && d->info().valueCount() == 6, "its kind, interval and U, I, P per channel");
      check(d->load->sets(1, Mode::CC) && d->load->sets(1, Mode::CR) && !d->load->sets(1, Mode::CV) && !d->load->sets(2, Mode::CC), "the modes it sets");
      check(d->load->modeIn("CURRENT") == Mode::CC && d->load->modeIn("\"res\"") == Mode::CR && !d->load->modeIn("LED") && !d->load->modeIn(""), "the mode in an answer");
      check(d->load->onChannel(2, "CURR 3") == ":INST:NSEL 2;:CURR 3", "a command for a channel");
    }
    auto readOnly = [&](const QByteArray &json, const QString &why)
    {
      const auto r = ScpiDescription::fromJson(json, &error);
      const bool nothing = r && r->load && !r->load->settable() && r->load->plan().size() == 2;
      check(nothing && r->readOnly.contains(why) && r->readOnly.isEmpty() == why.isEmpty(), "only measured, \"" + why + "\": " + (r ? r->readOnly : error));
    };
    readOnly(load("{}", ""), "");
    readOnly(load(R"({ "iMax": 30 })", sets), "rMax");
    readOnly(load(ratings + ", {}", R"("select": "INST:NSEL {ch}", )" + sets), "channel 2 \"iMax\"");
    readOnly(load(ratings, R"("power": "POW", )" + sets), "cp");
    readOnly(load(ratings, R"("current": "CURR", "mode": { "cc": "CURR" }, )" + input), "set");
    readOnly(load(ratings, mode + ", " + input), "current");
    readOnly(load(ratings, R"("current": "CURR", )" + mode), "query");
    readOnly(load(ratings, R"("current": "CURR", )" + mode + R"(, "input": { "query": "INP?", "on": "INP ON" })"), "off");
    // mistakes
    refused(load("", sets), "channels");
    refused(load(ratings + "," + ratings, sets), "{ch}");
    refused(load(R"({ "iMax": 0 })", sets), "iMax");
    refused(load(R"({ "rMin": 5, "rMax": 5 })", sets), "rMax");
    refused(load(ratings, R"("current": "CURR?")"), "current");
    refused(load(ratings, R"("input": { "query": "INP?", "on": "INP ON", "off": "INP ON" })"), "off");
    refused(load(ratings, sets, R"("supply": {}, )"), "load");
    refused(load(ratings, sets, R"("values": [ { "query": "V?" } ], )"), "values");
    refused(R"({ "vendor": "Acme", "model": "EL", "load": { "channels": [ {} ] } })", "measure");
    QTemporaryDir folder;
    write(folder.filePath("el.json"), load(R"({ "iMax": 30 })", sets));
    const QStringList said = ScpiDescription::loadDir(folder.path());
    check(said.size() == 1 && said[0].contains("the load is only measured") && said[0].contains("rMax") && ScpiDescription::of("EL"), "told: " + said.join(" | "));
  }

  // 3. the folder: good files in the device table, a message for the others
  QTemporaryDir dir;
  const size_t before = DmmDecoder::getDeviceConfigurations().size();
  check(ScpiDescription::loadDir(dir.filePath("none")).isEmpty(), "no folder: nothing to say");
  write(dir.filePath("a.json"), R"({ "vendor": "Acme", "model": "Multi", "type": "power_supply", "interval": 50, "values": [
    { "query": "MEAS:ALL?", "unit": "V", "mode": "DC", "name": "Out" },
    { "query": "MEAS:ALL?", "unit": "A", "mode": "DC", "field": 2, "factor": 0.001 },
    { "query": "MEAS:HUM?", "unit": "%RH", "every": 2 },
    { "query": "READ?", "function": "CONF?" } ],
    "errors": true, "keys": [ { "key": "ohm", "command": "CONF:RES" }, { "label": "R&D", "command": "CAL:ZERO", "settle": 30 } ] })");
  write(dir.filePath("b.json"), "{ broken");
  write(dir.filePath("c.json"), R"({ "vendor": "Other", "model": "Multi", "values": [ { "query": "V?" } ] })");
  write(dir.filePath("d.json"), R"({ "vendor": "HP", "model": "34401A", "values": [ { "query": "V?" } ] })");
  write(dir.filePath("e.json"), R"({ "vendor": "Acme", "model": "Odd", "colour": 1, "values": [ { "query": "V?" } ] })");
  const QStringList problems = ScpiDescription::loadDir(dir.path());
  check(problems.size() == 4 && problems[0].contains("b.json") && problems[1].contains("c.json") && problems[1].contains("exists")
          && problems[2].contains("d.json") && problems[2].contains("exists") && problems[3].contains("colour"),
        "one line per problem: " + problems.join(" | "));
  check(DmmDecoder::getDeviceConfigurations().size() == before + 2, "the good ones are in the table");
  const MeterSetup setup = MeterSetup::fromKeys({ { "DMM/model", "Acme Multi" } });
  check(setup.knownModel && setup.format == FrameFormat::ScpiCustom && setup.valueCount == 4, "opened from its keys");
  check(DeviceType::of(setup.info) == DeviceType::PowerSupply, "the kind its file says");

  // 4. the decoder: questions in order, values with their ids
  {
    DecoderScpiCustom d(FrameFormat::ScpiCustom);
    check(d.pollRequest().isEmpty(), "without a model nothing is asked");
    d.setModel("Multi");
    check(d.pollInterval() == 50, "the file's interval");
    check(!ask(d, "CONF?", "\"VOLT:AC +1.0E+01,+3.0E-06\"") && d.lastWasQueuedAnswer(), "the function is no reading, and no error");
    auto r = ask(d, "MEAS:ALL?", "12.5,250");
    check(r && r->channels.size() == 2 && r->main().id == 0 && r->main().val == "12.5" && r->main().unit == "V"
            && r->main().special == "DC" && r->main().name == "Out",
          "the first element");
    check(r && r->channels[1].id == 1 && r->channels[1].unit == "mA" && qFuzzyCompare(r->channels[1].dval, 0.25), "the second, times its factor");
    r = ask(d, "MEAS:HUM?", "0.5");
    check(r && r->main().id == 2 && r->main().val == "0.5" && r->main().unit == "%RH", "no prefix for %RH");
    r = ask(d, "READ?", "+2.30120000E+02");
    check(r && r->main().id == 3 && r->main().val == "230.12" && r->main().unit == "V" && r->main().special == "AC", "unit and mode by CONF?");
    ask(d, "SYST:ERR?", "0,\"No error\"");   // emptied once after connecting
    r = ask(d, "MEAS:ALL?", "9.9E37;9.91E37");
    check(r && r->main().val == "OL" && r->channels.size() == 2 && r->channels[1].noValue, "overload and no value, split at ; too");
    check(!ask(d, "READ?", "what?"), "every 2nd round only; text is no reading");
    check(!d.decode("1.5\n", 0), "a number nobody asked for is none");
  }

  // 4b. its keys: the command, what is measured asked again, then the errors
  {
    DecoderScpiCustom other(FrameFormat::ScpiCustom);   // as ControlBar asks, without setModel()
    check(other.keysOf("Multi") == QStringList({ "ohm", "own:r&d" }) && other.keysOf("Odd").isEmpty(), "the model's keys: " + other.keysOf("Multi").join(' '));
    check(other.ownKeys("Multi").size() == 1 && other.ownKeys("Multi")[0].label == "R&D", "with its label");
    DecoderScpiCustom d(FrameFormat::ScpiCustom);
    d.setModel("Multi");
    QStringList refusals;
    QObject::connect(&d, &DecoderScpi::commandRefused, [&](const QByteArray &, const QString &why) { refusals << why; });
    ask(d, "CONF?", "\"VOLT +1.0E+01,+3.0E-06\"");
    check(d.pressKey("ohm") && !d.pressKey("dcv") && !d.pressKey("own:zero"), "only the keys it has");
    ask(d, "SYST:ERR?", "0,\"No error\"");   // what was there before
    check(!ask(d, "CONF:RES\nCONF?", "\"RES +1.0E+04,+1.0E-02\"") && d.lastWasQueuedAnswer(), "no reading, no error");
    ask(d, "SYST:ERR?", "0,\"No error\"");
    ask(d, "MEAS:ALL?", "1,2");
    ask(d, "MEAS:HUM?", "50");
    const auto r = ask(d, "READ?", "+4.70000000E+03");
    check(r && r->main().unit == "kOhm", "ohms at once, not after ten rounds");
    check(d.pressKey("own:r&d"), "its own key");
    check(d.pollRequest() == "CAL:ZERO\n" && d.followUpMs() == 30 && d.followUp() == "CONF?\n", "waits before it asks");
    d.decode("\"RES +1.0E+04,+1.0E-02\"\n", 0);
    ask(d, "SYST:ERR?", "-221,\"Settings conflict\"");
    check(refusals == QStringList("Settings conflict"), "refused: " + refusals.join(" | "));
  }

  // 4b2. commands at the start: once, and again after the instrument was off
  {
    const auto started = ScpiDescription::fromJson(R"({ "vendor": "Acme", "model": "Start", "init": [ "TRIG:COUN INF", "INIT" ], "initSettle": 40,
      "values": [ { "query": "V?" } ] })");
    check(started && ScpiDescription::add(*started), "a description with a start");
    DecoderScpiCustom d(FrameFormat::ScpiCustom);
    d.setModel("Start");
    auto start = [&](const QString &when)
    {
      const QByteArray sent = d.pollRequest();
      check(sent == "TRIG:COUN INF\nINIT\n" && d.followUpMs() == 40 && d.followUp() == "*OPC?\n", when + ": sent " + sent);
      check(!d.decode("1\n", 0) && d.lastWasQueuedAnswer(), when + ": no reading");
    };
    start("connected");
    check(ask(d, "V?", "1").has_value() && ask(d, "V?", "2").has_value(), "then the plan, once only");
    for (int i = 0; i < 6; ++i)
      check(d.pollRequest() == "V?\n", "switched off: asked on, nothing else");
    check(d.decode("3\n", 0).has_value(), "on again: its answer");
    start("switched on again");
    check(ask(d, "V?", "4").has_value(), "and on with the plan");
    d.pollRequest();
    d.connectionClosed();
    start("connected again");
    // no answer to what follows the start: given up, not sent over and over
    d.connectionClosed();
    QByteArrayList sent;
    for (int i = 0; i < 12; ++i)
    {
      sent << d.pollRequest();
      if (d.followUpMs() > 0)
        d.followUp();
    }
    check(sent.count("TRIG:COUN INF\nINIT\n") == 1 && sent.last() == "V?\n", "an instrument without *OPC?: " + QString(sent.join('|')));
  }

  // 4c. the files QtDMM brings as examples, and the model an *IDN? answer names
  {
    const QString examples = QString::fromLocal8Bit(argc > 1 ? argv[1] : "");
    check(QDir(examples).entryList({ "*.json" }).size() >= 2, "the examples are there: " + examples);
    const QStringList wrong = ScpiDescription::loadDir(examples);
    check(wrong.isEmpty(), "the examples have no mistake: " + wrong.join(" | "));
    // what tools/testcontroller2qtdmm.py makes (tests/test_testcontroller.py)
    const QString converted = QString::fromLocal8Bit(argc > 2 ? argv[2] : "");
    const QStringList notRead = ScpiDescription::loadDir(converted);
    check(QDir(converted).entryList({ "*.json" }).size() == 6, "the converted files are there");
    check(notRead.size() == 1 && notRead[0].contains("acme_ps60") && notRead[0].contains("iMax"), "read, but for one limit: " + notRead.join(" | "));
    const ScpiDescription *ps30 = ScpiDescription::of("PS30");
    check(ps30 && ps30->supply && ps30->supply->settable() && ps30->supply->channels.value(1).uMin == -5
            && ps30->supply->onChannel(2, "VOLT 1") == ":INST OUT2;:VOLT 1",
          "a converted supply is set");
    check(Families::modelsForIdn("KEITHLEY INSTRUMENTS INC., MODEL 2010 ,0612345,A09 /A02").value(0) == "Keithley 2010", "the Keithley by its answer");
    check(Families::modelsForIdn("Siglent Technologies,SDL1020X-E,SDL13,1.1").value(0) == "Siglent SDL1020X-E *", "QtDMM's own load by its answer");
    const auto two = ScpiDescription::fromJson(R"({ "vendor": "Acme", "model": "Two", "idn": [ "ACME,TWO-A,", "ACME,TWO-B," ], "values": [ { "query": "V?" } ] })");
    check(two && ScpiDescription::add(*two) && Families::modelsForIdn("ACME,TWO-B,1,1").value(0) == "Acme Two", "the second of two answers");
    check(Families::modelsForIdn("KEITHLEY INSTRUMENTS INC.,MODEL 20100,1,1").isEmpty(), "another model with the same start is not it");
    for (const char *idn : { "ACME,X", "ACME,X1," })
    {
      const auto d = ScpiDescription::fromJson(QString(R"({ "vendor": "Acme", "model": "by %1", "idn": "%1", "values": [ { "query": "V?" } ] })").arg(idn).toUtf8());
      check(d && ScpiDescription::add(*d), "added");
    }
    check(Families::modelsForIdn("Acme,x1,7,2") == QStringList({ "Acme by ACME,X1,", "Acme by ACME,X" }), "the closer match first, any case");
    check(Families::modelsForIdn("OWON,SPM6103,1,1").value(0).startsWith("OWON SPM6103"), "QtDMM's own models as before");
    DecoderScpiCustom d(FrameFormat::ScpiCustom);
    d.setModel("2010");
    ask(d, "FUNC?", "\"VOLT:AC\"");
    const auto r = ask(d, "FETC?", "+2.30120000E+02");
    check(r && r->main().unit == "V" && r->main().special == "AC" && d.keyRequest("ohm") == ":FUNC \"RES\"", "the Keithley's reading and keys");
  }

  // 5. an instrument on a socket, read by its file
  {
    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost, 0), "the server listens");
    QByteArrayList asked;
    int late = 0;       // ms until an answer
    int lateOnce = 0;   // only to the n-th question; 0: to all
    qint64 free = 0;    // the device is busy until then
    QByteArray mute;    // not answered at all
    QElapsedTimer clock;
    clock.start();
    QObject::connect(&server, &QTcpServer::newConnection, [&]
    {
      QTcpSocket *client = server.nextPendingConnection();
      const auto due = std::make_shared<QQueue<QByteArray>>();
      QObject::connect(client, &QTcpSocket::readyRead, client, [&, client, due]
      {
        while (client->canReadLine())
        {
          asked << client->readLine().trimmed();
          static const QHash<QByteArray, QByteArray> answers { { "CONF?", "\"RES +1.0E+04,+1.0E-02\"\n" },
                                                                { "MEAS:ALL?", "5.0,100\n" }, { "MEAS:HUM?", "45\n" },
                                                                { "READ?", "+4.70000000E+03\n" }, { "*OPC?", "1\n" },
                                                                { "SYST:ERR?", "0,\"No error\"\n" } };
          if (asked.last() == mute)
            continue;
          // in order, each as late as the test says
          const int wait = !lateOnce ? late : asked.size() == lateOnce ? late : 0;
          const qint64 now = clock.elapsed();
          free = qMax(free, now + wait);
          // two timers due at once may come in either order
          due->enqueue(answers.value(asked.last()));
          QTimer::singleShot(int(free - now), Qt::PreciseTimer, client, [client, due] { client->write(due->dequeue()); });
        }
      });
    });
    const QString port = QString("TCPIP 127.0.0.1:%1").arg(server.serverPort());
    auto configure = [&](MeterConnection &meter, const QString &model)
    {
      const MeterSetup s = MeterSetup::fromKeys({ { "DMM/model", model }, { "DMM/data-format", "ScpiCustom" },
                                                  { "Port settings/device", port } });
      meter.setDmmInfo(s.info);
      meter.setFormat(s.format);
      meter.setDevice(s.device);
    };
    MeterConnection meter(nullptr);
    configure(meter, "Acme Multi");
    int readings = 0;
    QObject::connect(&meter, &MeterConnection::value, [&] { ++readings; });
    QStringList errors;
    QObject::connect(&meter, &MeterConnection::error, [&](const QString &text) { errors << text; });
    check(meter.open(), "the instrument opens: " + errors.join(" | "));
    check(waitFor([&] { return readings >= 6; }, 5000), QString("readings: %1, asked %2").arg(readings).arg(QString(asked.join(' '))));
    check(errors.filter("Error").isEmpty(), "no errors, also not by the answer to CONF?: " + errors.join(" | "));
    meter.close();

    // a slow one, or a network that stalls: an answer later than two ticks
    // (100 ms), and one given up, is never taken for the next question's
    struct Late
    {
      const char *what;
      int ms;
      int once;
      QByteArray mute;
    };
    for (const Late &l : { Late { "each 130 ms", 130, 0, {} }, Late { "each 400 ms", 400, 0, {} }, Late { "once 300 ms", 300, 3, {} },
                           Late { "once 1.3 s", 1300, 4, {} }, Late { "once 2.4 s", 2400, 4, {} }, Late { "one never", 0, 0, "MEAS:HUM?" } })
    {
      asked.clear();
      late = l.ms;
      lateOnce = l.once;
      mute = l.mute;
      MeterConnection slow(nullptr);
      configure(slow, "Acme Multi");
      QSet<QString> seen;
      QStringList said;
      QObject::connect(&slow, &MeterConnection::value, [&](double, const QString &val, const QString &unit, const QString &, const QString &, bool, bool, int id)
                       { seen << QString("%1: %2 %3").arg(id).arg(val, unit); });
      QObject::connect(&slow, &MeterConnection::error, [&](const QString &text) { said << text; });
      QSet<QString> right { "0: 5 V", "1: 100 mA", "3: 4.7 kOhm" };
      if (l.mute.isEmpty())
        right << "2: 45 %RH";
      check(slow.open(), QString(l.what) + ": opens");
      const bool all = waitFor([&] { return seen.size() >= right.size() && asked.size() >= 12; }, 12000);
      check(all && seen == right, QString("%1: each value its own: %2").arg(l.what, QStringList(seen.values()).join(", ")));
      check(said.filter("Error").isEmpty(), QString("%1: no errors: %2").arg(l.what, said.join(" | ")));
      slow.close();
      waitFor([&] { return clock.elapsed() > free; }, 3000);
    }
    late = lateOnce = 0;
    mute.clear();

    // asked every 2.5 s: at that pace, no "no data" between, a key at once
    const auto slow = ScpiDescription::fromJson(R"({ "vendor": "Acme", "model": "Slow", "interval": 2500, "values": [ { "query": "MEAS:HUM?" } ],
      "keys": [ { "label": "Zero", "command": "ZERO" } ] })");
    check(slow && ScpiDescription::add(*slow), "a slow one");
    asked.clear();
    MeterConnection lazy(nullptr);
    lazy.setTimeout(1000);
    configure(lazy, "Acme Slow");
    bool silent = false;
    QObject::connect(&lazy, &MeterConnection::linkStateChanged, [&](MeterConnection::LinkState state) { silent |= state == MeterConnection::LinkState::Timeout; });
    QElapsedTimer since;
    check(lazy.open() && waitFor([&] { return asked.count("MEAS:HUM?") == 1; }, 2000), "2.5 s: asked soon after connecting");
    since.start();
    check(waitFor([&] { return asked.count("MEAS:HUM?") == 2; }, 5000) && since.elapsed() > 2000, QString("2.5 s: again after %1 ms").arg(since.elapsed()));
    waitFor([] { return false; }, 100);   // its answer
    since.start();
    check(lazy.sendKey("own:zero") && waitFor([&] { return asked.contains("ZERO"); }, 3000) && since.elapsed() < 1500,
          QString("2.5 s: a key after %1 ms").arg(since.elapsed()));
    check(waitFor([&] { return asked.count("MEAS:HUM?") == 3; }, 5000) && !silent, "2.5 s: never without data");
    lazy.close();

    // its file is gone: not read with whatever the keys say, but told
    asked.clear();
    MeterConnection lost(nullptr);
    QStringList said;
    QObject::connect(&lost, &MeterConnection::error, [&](const QString &text) { said << text; });
    configure(lost, "Acme Gone");
    check(!lost.open() && said.join(' ').contains("Acme Gone"), "a missing description is named: " + said.join(" | "));
    waitFor([] { return false; }, 200);
    check(asked.isEmpty(), "and nothing is sent");
  }

  return failed == 0 ? 0 : 1;
}
