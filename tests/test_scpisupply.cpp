// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SCPI supplies QtDMM knows (DecoderScpiPsu): for every model its
// channels with their ratings, the questions of the first rounds and the
// lines that set something, as in tests/data/scpi_supplies.txt.
//
// Usage: test_scpisupply <scpi_supplies.txt> [--update]

#include <QCoreApplication>
#include <QFile>
#include <QTextStream>

#include "device/decoders/scpi_psu.h"

static QString line(const QByteArray &sent)
{
  return QString::fromLatin1(sent).trimmed().replace('\n', QLatin1String(" | "));
}

static QString describe(const DecoderScpiPsu::Profile &p)
{
  QString text;
  QTextStream out(&text);
  const QString model = QStringLiteral("%1 %2 *").arg(QLatin1String(p.vendor), QLatin1String(p.model));
  const ScpiSupply cmd = DecoderScpiPsu::supplyOf(model);
  out << "== " << model << '\n';
  for (const ScpiSupply::Channel &ch : cmd.channels)
    out << ch.name << ' ' << ch.uMin << ".." << ch.uMax << " V, " << ch.iMax << " A\n";

  // what is asked, every question answered
  const std::shared_ptr<DmmDecoder> decoder = DmmDecoder::getInstance(FrameFormat::ScpiPsu);
  decoder->setModel(model);
  for (int k = 0; k < 60; ++k)
  {
    const QByteArray sent = decoder->pollRequest();
    out << "ask " << line(sent) << '\n';
    decoder->decode(sent.contains("SYST:ERR?") ? "0,\"No error\"\n" : "1\n", 0);
  }

  // what is set, on the last channel
  auto set = [&](const char *what, const QByteArray &command)
  {
    out << what << ' ' << (command.isEmpty() ? QStringLiteral("-") : line(cmd.onChannel(cmd.channelCount(), command))) << '\n';
  };
  set("voltage", cmd.voltage);
  set("current", cmd.current);
  set("ovp", cmd.ovp);
  set("ocp", cmd.ocp);
  set("on", cmd.outputOn);
  set("off", cmd.outputOff);
  set("output", cmd.outputQuery);
  set("mode", cmd.mode);
  return text;
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  const QStringList args = app.arguments();
  if (args.size() < 2)
    return 2;
  QString now;
  for (const DecoderScpiPsu::Profile &p : DecoderScpiPsu::profiles())
    now += describe(p);

  // the question of a read-back names its channel
  {
    const ScpiSupply hmp = DecoderScpiPsu::supplyOf("HMP4040");
    const ScpiSupply one = DecoderScpiPsu::supplyOf("DP711");
    QByteArray asked;
    const bool many = hmp.channelOf(" :inst:nsel 3;:VOLT?\n", &asked) == 3 && asked == "VOLT?";
    const bool single = one.channelOf(":SOUR:VOLT?", &asked) == 1 && asked == ":SOUR:VOLT?";
    if (!many || !single)
    {
      qWarning("FAILED: the channel of a question");
      return 1;
    }
  }

  QFile file(args.at(1));
  if (args.contains(QLatin1String("--update")))
    return file.open(QIODevice::WriteOnly) && file.write(now.toUtf8()) > 0 ? 0 : 2;
  if (!file.open(QIODevice::ReadOnly))
  {
    qWarning("cannot read %s", qPrintable(file.fileName()));
    return 2;
  }
  const QStringList want = QString::fromUtf8(file.readAll()).split('\n');
  const QStringList have = now.split('\n');
  QString model;
  for (int k = 0; k < qMax(want.size(), have.size()); ++k)
  {
    if (want.value(k).startsWith(QLatin1String("== ")))
      model = want.value(k).mid(3);
    if (want.value(k) == have.value(k))
      continue;
    qWarning("FAILED: %s, line %d: \"%s\" instead of \"%s\"", qPrintable(model), k + 1, qPrintable(have.value(k)), qPrintable(want.value(k)));
    return 1;
  }
  qInfo("All %d SCPI supplies as before.", int(DecoderScpiPsu::profiles().size()));
  return 0;
}
