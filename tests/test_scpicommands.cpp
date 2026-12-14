// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
// ScpiCommands: the model key from *IDN?, the shipped files, the user's own
// file before them, a broken file, a typed line found in short and long form.
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QTemporaryDir>

#include "core/safefile.h"
#include "service/scpicommands.h"
#include "testutil.h"

namespace
{
QStringList names(const QList<ScpiCommands::Command> &commands)
{
  QStringList list;
  for (const ScpiCommands::Command &c : commands)
    list << c.command;
  return list;
}
}   // namespace

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  check(ScpiCommands::modelKey("OWON,SPM6103,2412345,FV1.2.0") == "OWON,SPM6103", "model key: manufacturer and model");
  check(ScpiCommands::modelKey(" RIGOL TECHNOLOGIES , DP832 ,DP8C1,00.01\n") == "RIGOL TECHNOLOGIES,DP832", "model key: trimmed");
  check(ScpiCommands::modelKey("JUSTONE") == "JUSTONE", "model key: one field");

  check(ScpiCommands::matches("MEASure:VOLTage?", "MEAS:VOLT?"), "short form");
  check(ScpiCommands::matches("MEASure:VOLTage?", ":measure:voltage?"), "long form, any case, leading colon");
  check(ScpiCommands::matches("OUTPut", "OUTP1"), "a channel number on the typed node");
  check(!ScpiCommands::matches("MEASure:VOLTage?", "MEAS:VOLT"), "a query is not the command");
  check(!ScpiCommands::matches("MEASure:VOLTage?", "MEASU:VOLT?"), "neither form");
  check(!ScpiCommands::matches("VOLTage", "VOLT:LIM"), "node count");
  check(ScpiCommands::matches("*IDN?", "*idn?"), "common command");

  // the shipped files
  ScpiCommands shipped;
  QStringList errors;
  shipped.load({}, &errors);
  check(errors.isEmpty(), "shipped files load: " + errors.join(" | "));
  const QStringList any = names(shipped.commandsFor("ACME,PSU1"));
  check(any.contains("*IDN?") && any.contains("SYSTem:ERRor?") && !any.contains("MEASure:ALL:INFO?"), "unknown model: the common ones only");
  const QStringList spm = names(shipped.commandsFor("OWON,SPM6103"));
  check(spm.first() == "MEASure:ALL:INFO?" && spm.contains("*RST"), "OWON SPM: its own first, then the common: " + spm.join(" "));
  check(names(shipped.commandsFor("RIGOL TECHNOLOGIES,DP832")).contains("OUTPut:MODE?"), "Rigol DP800");

  // the user's own file: before the shipped ones, a command only once
  QTemporaryDir dir;
  const QString user = QDir(dir.path()).filePath("scpi-commands.json");
  check(SafeFile::write(user, R"({"sets":[{"models":["OWON,SPM"],"commands":[
      {"command":"VOLTage","usage":"<volts> - mine"},{"command":"SYSTem:BEEPer","usage":"beeps"}]}]})", nullptr), "user file written");
  ScpiCommands withUser;
  withUser.load(user);
  const QList<ScpiCommands::Command> mine = withUser.commandsFor("OWON,SPM6103");
  check(names(mine).count("VOLTage") == 1 && ScpiCommands::find(mine, "volt 5")->usage == "<volts> - mine", "user's usage wins");
  check(names(mine).contains("SYSTem:BEEPer") && names(mine).contains("MEASure:ALL:INFO?"), "user's and shipped together");

  // a broken file is reported, the others still load
  check(SafeFile::write(user, "{ nope", nullptr), "broken file written");
  ScpiCommands broken;
  errors.clear();
  broken.load(user, &errors);
  check(errors.size() == 1 && errors.first().contains("scpi-commands.json"), "broken file reported: " + errors.join(" | "));
  check(names(broken.commandsFor({})).contains("*IDN?"), "shipped files still there");
  check(!broken.add(R"({"commands":[]})", nullptr), "no sets: refused");

  // a line: its last command, arguments left out
  const QList<ScpiCommands::Command> list = shipped.commandsFor("OWON,SPM6103");
  check(ScpiCommands::find(list, "VOLT 5;:OUTP ON")->command == "OUTPut", "last command of a line");
  check(ScpiCommands::find(list, "  meas:all:info?") != nullptr, "leading blanks");
  check(ScpiCommands::find(list, "FOO:BAR") == nullptr && ScpiCommands::find(list, "") == nullptr, "nothing for unknown and empty");

  if (failed == 0)
    qInfo() << "All SCPI command catalog tests passed.";
  return failed == 0 ? 0 : 1;
}
