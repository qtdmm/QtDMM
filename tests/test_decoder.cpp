// Copyright (c) 2025 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include "device/scpi/decoderscpi.h"
#include "device/decoders/korad.h"
#include "device/decoders/oksupply.h"
#include "device/decoders/rdtech.h"
#include "device/decoders/owon_spm.h"
#include "device/decoders/owon_vds.h"
#include "device/decoders/qtdmm_remote.h"
#include "device/decoders/rigol_dg.h"
#include "device/decoders/scpi_psu.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QtTest>
#include <QRegularExpression>

#include "device/devicetype.h"
#include "device/dmmdecoder.h"
#include "device/protocols.h"
#include "device/decoders/uni_t_ienv.h"
#include "device/decoders/text_lines.h"
#include "device/decoders/bthome.h"
#include "device/decoders/uni_t_ut117c.h"
#include "device/decoders/uni_t_ut219pv.h"
#include "device/decoders/uni_t_ut320i.h"
#include "device/decoders/uni_t_ut325f.h"
#include "device/decoders/brymen_bm78xbt.h"
#include "device/decoders/uni_t_ut181a.h"
#include "core/readingadapter.h"
#include "device/scpi/scpi.h"

// The second value of a frame, as the golden data names it (dval2, val2,
// unit2, id2): a default one (id 0) when the frame has none.
static DmmDecoder::DmmChannel second(const DmmDecoder::DmmResponse &r)
{
  return r.channels.value(1);
}

QByteArray parseHexStringToByteArray(const QString &hexString)
{
  QByteArray result;
  QStringList tokens = hexString.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
  for (const QString &token : tokens)
  {
    bool ok = false;
    char byte = static_cast<char>(token.toUInt(&ok, 16));
    if (ok)
      result.append(byte);
  }
  return result;
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  if (argc == 2 && QString::fromLocal8Bit(argv[1]) == "--keys")
  {
    // the meter's keys: UNI-T iDMM frames AB CD 03 <cmd> <16-bit BE sum>,
    // the codes ble-multimeter tried on a UT60BTk (ablage/ut60bt/uni-t.md)
    int problems = 0;
    auto expect = [&](FrameFormat::DataFormat df, const QString &key, const char *hex)
    {
      const QByteArray got = DmmDecoder::getInstance(df)->keyRequest(key);
      if (got != QByteArray::fromHex(hex))
      {
        qWarning() << FrameFormat::toString(df) << key << "gives" << got.toHex(' ') << "expected" << hex;
        ++problems;
      }
    };
    const FrameFormat::DataFormat ut60bt = FrameFormat::UniTiDMM, ut61plus = FrameFormat::UniTUT61Plus;
    expect(ut60bt, "lamp", "abcd034b01c6");
    expect(ut60bt, "range", "abcd034601c1");
    expect(ut60bt, "auto", "abcd034701c2");
    expect(ut60bt, "rel", "abcd034801c3");
    expect(ut60bt, "hold", "abcd034a01c5");
    expect(ut60bt, "select1", "abcd034c01c7");
    // the UT60BT has no Hz/%, MAX/MIN and PEAK keys (tried: they do nothing)
    expect(ut60bt, "select2", "");
    expect(ut60bt, "minmax", "");
    expect(ut60bt, "peak", "");
    expect(ut60bt, "nosuchkey", "");
    // UT381A (synthetic frames, ut381a.md): HOLD sends 0x31 with the other
    // state than the meter's last; the settings frame switches the unit to
    // fc (lux x 0.093); the live frame's mode reaches the states
    {
      auto ut381a = DmmDecoder::getInstance(FrameFormat::UniTUT381A);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT381A:" << what;
        ++problems;
      };
      const QByteArray live = QByteArray::fromHex("aabb0c0100054402d99a0000000330");
      if (ut381a->keyRequest("hold") != QByteArray::fromHex("aabb043101019b"))
        bad("HOLD while not held is not 31 01");
      if (ut381a->decode(QByteArray::fromHex("aabb040301016d"), 0))
        bad("the HOLD frame gives a reading");
      if (ut381a->keyRequest("hold") != QByteArray::fromHex("aabb043100019a"))
        bad("HOLD while held is not 31 00");
      const auto held = ut381a->decode(live, 0);
      if (!held || !held->hold || held->main().unit != "lx" || held->main().val != "523.4")
        bad("the live frame after HOLD: not 523.4 lx held");
      ut381a->decode(QByteArray::fromHex("aabb0702e00300000251"), 0);
      const auto fc = ut381a->decode(live, 0);
      if (!fc || fc->main().unit != "fc" || fc->main().val != "48.68")
        bad(qPrintable("the settings frame's fc: got " + (fc ? fc->main().val + " " + fc->main().unit : QString("none"))));
      const auto max = DmmDecoder::getInstance(FrameFormat::UniTUT381A)
                         ->decode(QByteArray::fromHex("aabb0c0101054236ae1400000002b2"), 0);
      if (!max || !(max->main().states & SampleFlag::Max))
        bad("mode 1 is not MAX");
      if (DmmDecoder::getInstance(FrameFormat::UniTUT381A)->keyRequest("minmax").size())
        bad("a key other than HOLD gives a frame");
    }
    // UT372D (synthetic frames, ut372d.md): the four displays are values
    // 1-4; HOLD and "unit" send set frames with the probe and unit last seen
    {
      auto ut372d = DmmDecoder::getInstance(FrameFormat::UniTUT372D);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT372D:" << what;
        ++problems;
      };
      const auto hz = ut372d->decode(QByteArray::fromHex("aabb200101010000020000097100020000098800020000095600020000096f01000373"), 0);
      if (!hz || hz->channels.size() != 4 || hz->main().val != "24.17" || hz->channels[1].val != "24.40"
          || !(hz->channels[1].states & SampleFlag::Max) || !(hz->channels[3].states & SampleFlag::Avg)
          || hz->channels[2].unit != "Hz" || hz->hold)
        bad("24.17 Hz: not four values NOW, MAX, MIN, AVG measuring");
      if (ut372d->keyRequest("hold") != QByteArray::fromHex("aabb0632010100019f"))
        bad("HOLD while measuring is not 32 <probe> <unit> 00");
      if (ut372d->keyRequest("unit") != QByteArray::fromHex("aabb0631010200019f"))
        bad("unit after Hz on the contact probe is not REV (31 01 02)");
      ut372d->decode(QByteArray::fromHex("aabb20050305000001000001720001000001720001000000000001000000be0001033b"), 0);
      if (ut372d->keyRequest("hold") != QByteArray::fromHex("aabb063203050101a6"))
        bad("HOLD while held is not 32 03 05 01");
      if (ut372d->keyRequest("unit") != QByteArray::fromHex("aabb0631030000019f"))
        bad("unit after ft on a wheel is not m/min (31 03 00)");
    }
    // UT382A (synthetic frames, ut382a.md): HOLD and fc from the status
    // frame, lx·h as value 2 in the integral, cd once a start frame told
    // the distance, the zero calibration skipped
    {
      auto ut382a = DmmDecoder::getInstance(FrameFormat::UniTUT382A);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT382A:" << what;
        ++problems;
      };
      const QByteArray live = QByteArray::fromHex("aabb100100044402d99a000000000000000333");
      if (ut382a->pollRequest() != QByteArray::fromHex("aabb04390001a2"))
        bad("the poll is not 39 00");
      if (ut382a->keyRequest("hold") != QByteArray::fromHex("aabb043101019b"))
        bad("HOLD while not held is not 31 01");
      if (ut382a->decode(QByteArray::fromHex("aabb080c01800103e80365"), 0))
        bad("the status frame gives a reading");
      const auto held = ut382a->decode(live, 0);
      if (!held || !held->hold || held->main().unit != "fc" || held->main().val != "48.68")
        bad("after the status (held, fc): not 48.68 fc held");
      if (ut382a->keyRequest("hold") != QByteArray::fromHex("aabb043100019a"))
        bad("HOLD while held is not 31 00");
      ut382a->decode(QByteArray::fromHex("aabb080c00000103e80265"), 0);
      const auto integral = ut382a->decode(QByteArray::fromHex("aabb10010704449a533342631eb8000c1e048a"), 0);
      if (!integral || integral->channels.size() != 2 || integral->main().val != "1235" || integral->main().unit != "lx"
          || integral->channels[1].val != "56.78" || integral->channels[1].unit != "lx·h" || integral->hold)
        bad("integral: not 1235 lx and 56.78 lx·h");
      const QByteArray intensity = QByteArray::fromHex("aabb10010804437a000000000000000000023f");
      const auto plain = ut382a->decode(intensity, 0);
      if (!plain || plain->channels.size() != 1 || plain->main().unit != "lx")
        bad("intensity without a distance is not lux alone");
      ut382a->decode(QByteArray::fromHex("aabb0c040100000000c8000000023e"), 0);
      const auto cd = ut382a->decode(intensity, 0);
      if (!cd || cd->main().unit != "cd" || cd->main().val != "1000" || cd->channels.size() != 2
          || cd->channels[1].val != "250.0")
        bad(qPrintable("250 lx at 2 m: got " + (cd ? cd->main().val + " " + cd->main().unit : QString("none"))));
      const auto diff = ut382a->decode(QByteArray::fromHex("aabb1001062441480000000000000000000229"), 0);
      if (!diff || diff->main().val != "-12.50")
        bad("difference with the sign bit is not -12.50");
      const auto err = ut382a->decode(QByteArray::fromHex("aabb10010044000000000000000000000001ba"), 0);
      if (!err || !err->main().noValue)
        bad("the error flag is not no value");
      if (ut382a->decode(QByteArray::fromHex("aabb100104043f80000000000000000000023d"), 0))
        bad("the zero calibration gives a reading");
      if (ut382a->keyRequest("minmax").size())
        bad("a key other than HOLD gives a frame");
    }
    // UT320i (synthetic frames, ut320i.md): T1 and T2 as two values, a
    // missing probe without a value, the unit of the settings frame, the
    // sum checked
    {
      auto ut320i = DmmDecoder::getInstance(FrameFormat::UniTUT320i);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT320i:" << what;
        ++problems;
      };
      if (DecoderUT320i::settingsRequest() != QByteArray::fromHex("aabb04310601a0"))
        bad("the settings request is not 31 06");
      const QByteArray both = QByteArray::fromHex("aabb140100000000000000003333bb413333b3c00004b5");
      const auto c = ut320i->decode(both, 0);
      if (!c || c->channels.size() != 2 || c->main().val != "23.4" || c->main().unit != "C"
          || c->channels[1].val != "-5.6" || c->channels[1].name != "T2")
        bad("not T1 23.4 C and T2 -5.6 C");
      const auto missing = ut320i->decode(QByteArray::fromHex("aabb14010000000000000000cdcc744200000000030" "3cc"), 0);
      if (!missing || missing->main().val != "61.2" || !missing->channels[1].noValue)
        bad("T2 without a probe is not no value");
      const auto ol = ut320i->decode(QByteArray::fromHex("aabb14010000000000000000000000000000000006" "0180"), 0);
      if (!ol || ol->main().val != "OL" || ol->channels[1].val != "-OL")
        bad("flags 1/2 are not OL / -OL");
      if (ut320i->decode(QByteArray::fromHex("aabb0a06ff0100000001000276"), 0))
        bad("the settings frame gives a reading");
      const auto f = ut320i->decode(both, 0);
      if (!f || f->main().unit != "dF" || f->main().val != "74.1" || f->channels[1].val != "21.9")
        bad(qPrintable("after the settings (F): got " + (f ? f->main().val + " " + f->main().unit : QString("none"))));
      ut320i->decode(QByteArray::fromHex("aabb0a06ff0200000001000277"), 0);
      const auto k = ut320i->decode(both, 0);
      if (!k || k->main().unit != "K" || k->main().val != "296.5")
        bad("after the settings (K): not 296.5 K (23.4 as float32 + 273.15)");
      const auto one = DmmDecoder::getInstance(FrameFormat::UniTUT320i)
                         ->decode(QByteArray::fromHex("aabb12110102030405060708090a6666124200" "02df"), 0);
      if (!one || one->main().val != "36.6" || !one->channels[1].val.isEmpty())
        bad("command 0x11: not 36.6 with the second value cleared");
      if (ut320i->decode(QByteArray::fromHex("aabb140100000000000000003333bb413333b3c00004b4"), 0))
        bad("a wrong sum gives a reading");
    }
    // UT325F (synthetic frames, ut325f.md): the panel with the live output
    // off is written back once with it on (takeCommand()); the keys change
    // one field of the panel; four values named with their thermocouple
    {
      auto ut325f = DmmDecoder::getInstance(FrameFormat::UniTUT325F);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT325F:" << what;
        ++problems;
      };
      if (DecoderUT325F::getPanel() != QByteArray::fromHex("aa550003350137"))
        bad("get panel is not AA 55 00 03 35 01 37");
      if (!ut325f->hasKey("hold", "") || !ut325f->hasKey("unit", "") || ut325f->keyRequest("hold").size())
        bad("the keys before the panel: shown, but no frame");
      const QByteArray live = QByteArray::fromHex("aa550020013333bb410000c942cdcc44c100805444000000000000ac4100000000000830");
      const QByteArray split = live.left(20);
      if (ut325f->checkFormat(split.constData(), size_t(split.size() - 1)) || !ut325f->checkFormat(live.constData(), size_t(live.size() - 1)))
        bad("the live frame is not found by its length alone");
      if (ut325f->decode(QByteArray::fromHex("aa5500130600000100000000000100000000030001011e"), 0))
        bad("the panel gives a reading");
      if (ut325f->takeCommand() != QByteArray::fromHex("aa55001036010001000000000001000000000148"))
        bad("the panel with the live output off is not written back with it on");
      if (ut325f->takeCommand().size())
        bad("the command is given twice");
      if (ut325f->keyRequest("hold") != QByteArray::fromHex("aa55001036010101000000000001000000000149"))
        bad("HOLD is not the panel with hold 1");
      if (ut325f->keyRequest("minmax") != QByteArray::fromHex("aa55001036010001000000000001010000000149"))
        bad("MIN/MAX is not the panel with mode 1");
      if (ut325f->keyRequest("unit") != QByteArray::fromHex("aa55001036010001000000000001000100000149"))
        bad("UNIT is not the panel with unit 1");
      const auto c = ut325f->decode(live, 0);
      if (!c || c->channels.size() != 5 || c->channels[4].val != "21.5" || c->channels[4].name != "Ambient" || c->main().val != "23.4" || c->channels[3].val != "850.0"
          || c->channels[2].val != "-12.3" || c->channels[1].name != "T2 (K)" || c->hold)
        bad("not four values T1-T4 (K) 23.4 ... 850.0 C");
      if (!c || c->battery != Battery::Mid)
        bad("the panel's battery 3 of 5 is not mid");
      ut325f->decode(QByteArray::fromHex("aa55001306010101000000000001000000000300010120"), 0);
      if (ut325f->takeCommand().size())
        bad("a panel with the live output on is written back");
      const auto words = ut325f->decode(QByteArray::fromHex("aa550020013333bb41000000000000000000000000003122150000ac41000000000003d7"), 0);
      if (!words || !words->hold || !words->channels[1].noValue || words->channels[2].val != "OL"
          || words->channels[3].val != "-OL" || words->channels[2].name != "T3 (T)" || words->channels[3].name != "T4 (S)")
        bad("held: T2 no probe, T3 OL (T), T4 -OL (S) not shown so");
      ut325f->decode(QByteArray::fromHex("aa55001306010001000000000001000100000300010120"), 0);
      const auto max = ut325f->decode(QByteArray::fromHex("aa5500200166661242666614420000000000000000000030300000ac41000000000104b0"), 0);
      if (!max || max->main().unit != "dF" || max->main().val != "97.9" || !(max->channels[1].states & SampleFlag::Max))
        bad(qPrintable("MAX in F: got " + (max ? max->main().val + " " + max->main().unit : QString("none"))));
    }
    // OpenOSC (issue #603): polled faster than it measures, a line with the
    // seq of the one before is dropped, but not while HOLD freezes seq
    {
      auto osc = DmmDecoder::getInstance(FrameFormat::OpenOSC);
      auto bad = [&](const char *what)
      {
        qWarning() << "OpenOSC:" << what;
        ++problems;
      };
      if (osc->pollInterval() >= 1000)
        bad("not polled faster than once a second");
      if (!osc->decode("0,5.001,0,NAN,0,2,1,0,0,700,1000\n", 0) || osc->repeated())
        bad("a new seq counts as repeated");
      if (osc->decode("0,5.001,0,NAN,0,2,1,0,0,700,1000\n", 0) || !osc->repeated())
        bad("the same seq again is not dropped as repeated (else the status says Error)");
      if (osc->decode("garbage\n", 0) || osc->repeated())
        bad("a line that is no reading counts as repeated");
      const auto next = osc->decode("0,5.002,0,NAN,0,2,1,0,0,701,1300\n", 0);
      if (!next || next->main().val != "5.002")
        bad("the next seq is not read");
      if (!osc->decode("0,5.002,0,NAN,0,2,1,1,0,701,1300\n", 0) || !osc->decode("0,5.002,0,NAN,0,2,1,1,0,701,1300\n", 0))
        bad("a held reading (seq frozen) is dropped");
    }
    // BTHome v2: the parser on its own - an unknown object ends it (its
    // length is unknown), a binary sensor, another version, a packet id
    // alone gives no reading, a cut-off advertisement
    {
      auto bad = [&](const char *what)
      {
        qWarning() << "BTHome:" << what;
        ++problems;
      };
      const auto unknown = DecoderBTHome::parse(QByteArray::fromHex("4002fa03ff0102"));
      if (!unknown || unknown->complete || unknown->objects.size() != 1 || unknown->objects[0].value != 10.18)
        bad("an unknown object: the ones before it, marked incomplete");
      const auto binary = DecoderBTHome::parse(QByteArray::fromHex("401101"));
      if (!binary || binary->objects.size() != 1 || binary->objects[0].value != 1 || binary->objects[0].name != "Opening")
        bad("opening sensor 0x11: 1");
      const auto v1 = DecoderBTHome::parse(QByteArray::fromHex("2002fa03"));
      if (!v1 || v1->version != 1 || !v1->objects.isEmpty())
        bad("version 1: not read");
      auto bt = DmmDecoder::getInstance(FrameFormat::BTHome);
      if (bt->decode("BTHOME 400007\n", 0))
        bad("only a packet id: no reading");
      const auto cut = DecoderBTHome::parse(QByteArray::fromHex("4002fa"));
      if (!cut || cut->complete || !cut->objects.isEmpty())
        bad("cut off: nothing, incomplete");
      const auto old = bt->decode("BTHOME 2002fa03\n", 0);
      if (!old || !old->error.contains("version 1"))
        bad("version 1: the error says so");
      if (DecoderBTHome::frame(QByteArray::fromHex("4002fa03")) != "BTHOME 4002fa03\n")
        bad("the transport's line");
    }
    // Rigol DG (libsigrok rigol-dg): frequency and amplitude of each channel,
    // the shape, offset and output every 8th round; one channel on a DG811
    {
      auto base = DmmDecoder::getInstance(FrameFormat::RigolDG);
      auto *dg = qobject_cast<DecoderRigolDG *>(base.get());
      auto bad = [&](const char *what)
      {
        qWarning() << "RigolDG:" << what;
        ++problems;
      };
      dg->setModel("DG1022Z *");
      QByteArrayList asked;
      for (int i = 0; i < 12; ++i)
        asked << dg->pollRequest().trimmed();
      if (asked != QByteArrayList{ "SOUR1:VOLT:UNIT?", "SOUR2:VOLT:UNIT?", "SOUR1:FREQ?", "SOUR2:FREQ?", "SOUR1:VOLT?",
                                   "SOUR2:VOLT?", "SOUR1:FUNC?", "SOUR2:FUNC?", "SOUR1:VOLT:OFFS?",
                                   "SOUR2:VOLT:OFFS?", "OUTP1?", "OUTP2?" })
        bad("the plan for two channels");
      dg->pollRequest();   // SOUR1:FREQ?
      const auto f = dg->decode("1.000000E+03\n", 0);
      if (!f || f->main().id != DecoderRigolDG::Ch1Frequency || f->main().dval != 1000.0 || f->main().unit != "kHz")
        bad("SOUR1:FREQ? gives CH1's frequency in kHz");
      dg->pollRequest();   // SOUR2:FREQ?
      dg->decode("2.000000E+06\n", 0);
      dg->pollRequest();   // SOUR1:VOLT?
      const auto a = dg->decode("5.000000E+00\n", 0);
      if (!a || a->main().id != DecoderRigolDG::Ch1Amplitude || a->main().dval != 5.0 || a->main().unit != "V"
          || a->main().special != "Vpp")
        bad("SOUR1:VOLT? gives CH1's amplitude, peak to peak");
      // the unit set on the generator: VRMS, DBM (R22-05)
      // what it answered before it answers again on the way there
      QHash<QByteArray, QByteArray> told { { "SOUR1:FREQ?", "1E+03" }, { "SOUR2:FREQ?", "2E+06" }, { "SOUR1:VOLT?", "5" } };
      auto answer = [&](const QByteArray &query, const QByteArray &line)
      {
        QByteArray q = dg->pollRequest().trimmed();
        for (int i = 0; i < 40 && q != query; ++i, q = dg->pollRequest().trimmed())
          if (told.contains(q))
            dg->decode(told.value(q) + '\n', 0);
        told.insert(query, line);
        return dg->decode(line + '\n', 0);
      };
      answer("SOUR1:VOLT:UNIT?", "VRMS");
      answer("SOUR2:VOLT:UNIT?", "DBM");
      const auto rms = answer("SOUR1:VOLT?", "2.5");
      const auto dbm = answer("SOUR2:VOLT?", "-3.5");
      if (!rms || rms->main().special != "AC" || !dbm || dbm->main().unit != "dBm" || dbm->main().dval != -3.5)
        bad("VOLT:UNIT? VRMS: an RMS value; DBM: dBm");
      if (DecoderRigolDG::channelsOf("DG811 *") != 1 || DecoderRigolDG::channelsOf("DG992 *") != 2)
        bad("channels by model");
    }
    // OWON VDS through OWON's software: the question names value and channel, answers end LF CR
    {
      auto base = DmmDecoder::getInstance(FrameFormat::OwonVDS);
      auto bad = [&](const char *what)
      {
        qWarning() << "OwonVDS:" << what;
        ++problems;
      };
      QByteArrayList asked;
      for (int i = 0; i < 4; ++i)
        asked << base->pollRequest().trimmed();
      if (asked != QByteArrayList{ ":MEASure1:PKPK?", ":MEASure2:PKPK?", ":CHANnel1:HARDfreq?", ":CHANnel2:HARDfreq?" })
        bad("the plan, both channels");
      for (int i = 0; i < 8; ++i)   // the rest of the round
        base->pollRequest();
      auto answer = [&](const QByteArray &query, const QByteArray &line)
      {
        for (int i = 0; i < 20 && base->pollRequest().trimmed() != query; ++i)
          ;
        return base->decode(line, 0);
      };
      const auto f = answer(":CHANnel2:HARDfreq?", "\r1000.00 Hz\n");
      if (!f || f->main().id != DecoderOwonVDS::kValuesPerChannel + DecoderOwonVDS::Frequency
          || f->main().unit != "kHz" || f->main().val != "1" || f->main().dval != 1000.0)
        bad("CH2's counter in kHz");
      const auto r = answer(":MEASure1:CYCRms?", "\r0.7178161324461857\n");
      if (!r || r->main().id != DecoderOwonVDS::Rms || r->main().unit != "mV" || r->main().val != "717.8")
        bad("CH1's RMS in mV, 4 digits");
      const auto none = answer(":MEASure2:PKPK?", "\r?\n");
      if (!none || none->main().id != DecoderOwonVDS::kValuesPerChannel || !none->main().noValue)
        bad("\"?\" is no value");
      if (answer(":MEASure1:MAX?", "\rCAN NOT ANALYSE THE ORDER\n"))
        bad("an unknown command gives no value");
    }
    // another QtDMM: the catalog gives count, units and modes, READ? all values at once
    {
      auto base = DmmDecoder::getInstance(FrameFormat::QtDMMRemote);
      auto bad = [&](const char *what)
      {
        qWarning() << "QtDMMRemote:" << what;
        ++problems;
      };
      // what it answered before it answers again on the way there
      QHash<QByteArray, QByteArray> told;
      auto answer = [&](const QByteArray &query, const QByteArray &line)
      {
        QByteArray q = base->pollRequest().trimmed();
        for (int i = 0; i < 100 && q != query; ++i, q = base->pollRequest().trimmed())
          if (told.contains(q))
            base->decode(told.value(q), 0);
        told.insert(query, line);
        return base->decode(line, 0);
      };
      if (base->pollRequest().trimmed() != "READ? (@1)")
        bad("one value before the catalog");
      if (answer("QTDMM:CHANnel:CATalog?", "1,\"voltage.ac\",\"V\",2,\"frequency\",\"Hz\",3,\"temperature\",\"F\"\n"))
        bad("the catalog is no reading");
      const auto r = answer("READ? (@1:3)", "+1.234560E-01,+5.000000E+01,9.91E+37\n");
      if (!r || r->channels.size() != 3)
        bad("three values in one answer");
      else
      {
        const auto &v = r->channels[0];
        const auto &f = r->channels[1];
        const auto &t = r->channels[2];
        if (v.unit != "mV" || v.val != "123.456" || v.special != "AC" || std::abs(v.dval - 0.123456) > 1e-12)
          bad("voltage.ac in mV");
        if (f.id != 1 || f.unit != "Hz" || f.dval != 50.0)
          bad("the frequency as value 2");
        if (t.id != 2 || !t.noValue || t.unit != "dF" || t.special != "TE")
          bad("9.91E+37: no value; temperature in F is dF");
      }
      const auto ol = answer("READ? (@1:3)", "+9.900000E+37,-9.900000E+37,+2.000000E+01\n");
      if (!ol || ol->channels.size() != 3 || ol->channels[0].val != "OL" || ol->channels[1].val != "-OL")
        bad("±9.9E+37 is an overload");
      if (answer("READ? (@1:3)", "-113,\"Undefined header\"\n"))
        bad("an error message is no reading");
      if (answer("*IDN?", "ACME,X1,0,1\n"))
        bad("*IDN? is no reading");
      const auto foreign = answer("READ? (@1:3)", "+1.000000E+00,+1.000000E+00,+1.000000E+00\n");
      if (!foreign || foreign->error.isEmpty())
        bad("not a QtDMM: an error");
      answer("*IDN?", "QtDMM,UT61E,0,27.1\n");
      const auto again = answer("READ? (@1:3)", "+1.000000E+00,+1.000000E+00,+1.000000E+00\n");
      if (!again || !again->error.isEmpty())
        bad("a QtDMM again: no error");
      if (DecoderQtDMMRemote::unitAndMode("voltage.diode", "V") != std::pair<QString, QString>("V", "DI")
          || DecoderQtDMMRemote::unitAndMode("resistance", "Ohm") != std::pair<QString, QString>("Ohm", "")
          || DecoderQtDMMRemote::unitAndMode("capacitance", "F") != std::pair<QString, QString>("F", ""))
        bad("unit and mode of a catalog entry");
    }
    // SCPI supplies (libsigrok scpi-pps): each family its way to choose the
    // channel; U, I, P per channel
    {
      auto bad = [&](const QString &what)
      {
        qWarning() << "ScpiPsu:" << what;
        ++problems;
      };
      auto base = DmmDecoder::getInstance(FrameFormat::ScpiPsu);
      auto plan = [&](const char *model, int n)
      {
        base->setModel(model);
        QByteArrayList asked;
        for (int i = 0; i < n; ++i)
          asked << base->pollRequest();
        return asked;
      };
      if (plan("DP711 *", 7) != QByteArrayList{ ":MEAS:VOLT?\n", ":MEAS:CURR?\n", ":OUTP?\n", ":OUTP:MODE?\n",
                                                ":SOUR:VOLT?\n", ":SOUR:CURR?\n", ":MEAS:VOLT?\n" })
        bad("DP711: one channel, no INST:NSEL; output, mode, setpoints read back, got "
            + QString::fromLatin1(plan("DP711 *", 7).join('|')));
      {
        // the read-backs of a channel in one line, every 4th / 8th round
        const QByteArrayList hmp = plan("HMP2020 *", 8);
        if (hmp.mid(4) != QByteArrayList{ ":INST:NSEL 1;:OUTP?\n", ":INST:NSEL 2;:OUTP?\n", ":INST:NSEL 1;:VOLT?\n", ":INST:NSEL 2;:VOLT?\n" })
          bad("R&S read-backs: \":INST:NSEL n;:OUTP?\", got " + QString::fromLatin1(hmp.join('|')));
      }
      if (plan("Rigol DP832 *", 4) != QByteArrayList{ ":INST:NSEL 1\n:MEAS:VOLT?\n", ":INST:NSEL 2\n:MEAS:VOLT?\n",
                                                      ":INST:NSEL 3\n:MEAS:VOLT?\n", ":INST:NSEL 1\n:MEAS:CURR?\n" })
        bad("DP832: three channels with :INST:NSEL");
      if (plan("E36313A *", 2) != QByteArrayList{ ":INST:NSEL 1\n:MEAS:VOLT?\n", ":INST:NSEL 2\n:MEAS:VOLT?\n" })
        bad("Keysight: :INST:NSEL");
      if (plan("HP 6632B *", 4) != QByteArrayList{ ":MEAS:VOLT?\n", ":MEAS:CURR?\n", "OUTP:STAT?\n", ":SOUR:VOLT?\n" })
        bad("HP 6632B: one channel, Keysight's commands, got " + QString::fromLatin1(plan("HP 6632B *", 4).join('|')));
      if (plan("HMP4040 *", 5) != QByteArrayList{ "INST:NSEL 1\nMEAS:VOLT?\n", "INST:NSEL 2\nMEAS:VOLT?\n", "INST:NSEL 3\nMEAS:VOLT?\n",
                                                  "INST:NSEL 4\nMEAS:VOLT?\n", "INST:NSEL 1\nMEAS:CURR?\n" })
        bad("R&S: INST:NSEL before, four channels, got " + QString::fromLatin1(plan("HMP4040 *", 5).join('|')));

      // DP832: 12 V on CH1, 5 V on CH2; 0.5 A on CH1 gives P 6 W
      base->setModel("DP832 *");
      base->pollRequest();
      const auto u1 = base->decode("12.000\n", 0);
      if (!u1 || u1->main().id != 0 || u1->main().dval != 12.0 || u1->main().unit != "V" || u1->main().name != "Voltage 1")
        bad("CH1 voltage, id 0");
      base->pollRequest();
      const auto u2 = base->decode("+5.00000000E+00\n", 0);
      if (!u2 || u2->main().id != 3 || u2->main().dval != 5.0)
        bad("CH2 voltage, id 3, from an E-form answer");
      base->pollRequest();
      base->decode("0.000\n", 0);   // CH3
      base->pollRequest();
      const auto i1 = base->decode("0.500\n", 0);
      if (!i1 || i1->channels.size() != 2 || i1->main().id != 1 || i1->main().dval != 0.5 || i1->channels[1].id != 2
          || i1->channels[1].dval != 6.0 || i1->channels[1].unit != "W")
        bad("CH1 current id 1 and power 6 W id 2");
      if (base->decode("12.000\n", 0))   // no question pending: a bare number is nothing
        bad("an answer without its question");
      // SYST:ERR? after QtDMM's own commands: Keysight, not the Rigol
      for (const auto &[model, asks] : { std::pair{ "E36313A *", true }, { "DP832 *", false } })
      {
        base->setModel(model);
        auto *scpi = qobject_cast<DecoderScpi *>(base.get());
        scpi->connectionClosed();
        scpi->queueQuery("X?", "X 1");
        bool asked = false;
        for (int i = 0; i < 3; ++i)
        {
          const QByteArray q = base->pollRequest();
          asked = asked || q == "SYST:ERR?\n";
          base->decode(q == "SYST:ERR?\n" ? "0,\"No error\"\n" : "1\n", 0);
        }
        if (asked != asks)
          bad(QString("%1: SYST:ERR?").arg(model));
      }
      base->setModel("DP832 *");
      const DecoderScpiPsu::Profile *hmp = DecoderScpiPsu::profileOf("Rohde & Schwarz HMP4040 *");
      if (!hmp || hmp->channels != 4 || DecoderScpiPsu::profileOf("DP999") != nullptr)
        bad("profiles by model");
    }
    // RDTech DPS/RD (libsigrok rdtech-dps): Modbus RTU, one request for
    // all registers; JDS6600 (libsigrok juntek-jds6600): :r23=0. and so on
    {
      auto bad = [&](const char *what)
      {
        qWarning() << "RDTech/JDS6600:" << what;
        ++problems;
      };
      auto dps = DmmDecoder::getInstance(FrameFormat::RDTechDPS);
      if (dps->pollRequest() != QByteArray::fromHex("01030000000AC5CD"))
        bad("DPS: 01 03 00 00 00 0A C5 CD");
      dps->setModel("DPS5005 *");
      const QByteArray frame = QByteArray::fromHex("010314" "04B001F404B000FA012C0960000000000000" "0001" "59C5");
      char ring[FIFO_LENGTH] = {};
      for (int i = 0; i < frame.size(); ++i)
        ring[i] = frame[i];
      if (dps->getPacketLength() != size_t(frame.size()) || !dps->checkFormat(ring, frame.size() - 1))
        bad("DPS: 25 bytes with a right CRC");
      ring[frame.size() - 1] ^= 1;
      if (dps->checkFormat(ring, frame.size() - 1))
        bad("DPS: a wrong CRC is no frame");
      auto r = dps->decode(frame, 0);
      if (!r || r->channels.size() != 4 || r->channels[0].dval != 12.0 || r->channels[1].dval != 0.25
          || std::abs(r->channels[2].dval - 3.0) > 1e-9 || r->channels[3].dval != 24.0 || !r->error.isEmpty())
        bad("DPS: 12 V 0.25 A 3 W, 24 V in");
      int v = 0, c = 0;
      DecoderRDTech::decimals("RD6006P *", v, c);
      if (v != 3 || c != 4)
        bad("RD6006P: 3 and 4 decimals");
      auto rd = DmmDecoder::getInstance(FrameFormat::RDTechRD);
      if (rd->pollRequest().left(6) != QByteArray::fromHex("01030008000B") || rd->getPacketLength() != 27)
        bad("RD: registers 8-18, 27 bytes");

      // setting: FC 06 writes before the next poll, confirmed by the read
      // back (supplyState), an error answer names the write it refuses
      {
        auto *d = static_cast<DecoderRDTech *>(dps.get());
        if (d->writeFrame(DecoderRDTech::Setting::Voltage, 12.0) != QByteArray::fromHex("0106000004b08abe"))
          bad("DPS: USET 12.00 V is 01 06 00 00 04 B0");
        if (static_cast<DecoderRDTech *>(rd.get())->writeFrame(DecoderRDTech::Setting::Output, 1)
            != QByteArray::fromHex("010600120001e80f"))
          bad("RD: output on is register 18");
        d->queueWrite(DecoderRDTech::Setting::Voltage, 11.0);
        d->queueWrite(DecoderRDTech::Setting::Voltage, 12.0);   // replaces the 11 V not sent yet
        d->queueWrite(DecoderRDTech::Setting::Output, 1);
        if (d->pollRequest() != QByteArray::fromHex("0106000004b08abe")
            || d->pollRequest() != QByteArray::fromHex("0106000900019808")
            || d->pollRequest() != QByteArray::fromHex("01030000000AC5CD"))
          bad("DPS: queued writes (the newest of each) before the poll");
        if (d->decode(QByteArray::fromHex("0106000900019808"), 0))
          bad("DPS: a write's echo is no reading");
        QString refused;
        QObject::connect(d, &DecoderRDTech::writeRefused, d,
                         [&](DecoderRDTech::Setting s, const QString &why)
                         { refused = (s == DecoderRDTech::Setting::Current ? "I: " : "?: ") + why; });
        d->queueWrite(DecoderRDTech::Setting::Current, 99);
        d->pollRequest();
        d->decode(QByteArray::fromHex("018602c3a1"), 0);
        if (refused != "I: Illegal data address")
          bad("DPS: an error answer refuses the write: " + refused.toLatin1());
        double su = 0, si = 0;
        bool out = false;
        int mode = 0;
        QObject::connect(d, &DecoderRDTech::supplyState, d, [&](double u, double i, bool o, int m)
                         { su = u; si = i; out = o; mode = m; });
        d->decode(frame, 0);
        if (su != 12.0 || si != 0.5 || !out || mode != 1)
          bad("DPS: setpoints 12 V 0.5 A, output on, CV read back");
        d->queueWrite(DecoderRDTech::Setting::Voltage, 5);
        d->queueOff(true);
        if (d->urgentRequest() != QByteArray::fromHex("01060009000059c8")
            || d->pollRequest() != QByteArray::fromHex("01030000000AC5CD"))
          bad("DPS: off at once, the queued writes dropped");
        double vmax = 0, imax = 0;
        DecoderRDTech::ranges("RD6018 *", vmax, imax);
        if (vmax != 60 || imax != 18)
          bad("RD6018: 60 V 18 A");
        DecoderRDTech::ranges("DPS5015 *", vmax, imax);
        if (vmax != 50 || imax != 15)
          bad("DPS5015: 50 V 15 A");
      }

      auto jds = DmmDecoder::getInstance(FrameFormat::JDS6600);
      if (jds->pollRequest() != ":r23=0.\r\n")
        bad("JDS6600: :r23=0. with CR LF");
      r = jds->decode(":r23=100000,0.\r\n", 0);
      if (!r || r->main().id != 0 || r->main().dval != 1000.0)
        bad("JDS6600: CH1 1 kHz");
      r = jds->decode(":r26=2500.\r\n", 0);
      if (!r || r->main().id != 3 || r->main().dval != 2.5 || r->main().unit != "V")
        bad("JDS6600: CH2 2.5 V");
      r = jds->decode(":r24=123456,3.\r\n", 0);
      if (!r || r->main().id != 2 || std::abs(r->main().dval - 1.23456) > 1e-12)
        bad("JDS6600: CH2 in mHz");
    }
    // GW Instek GPD (libsigrok gwinstek-gpd): VOUT1? IOUT1? VOUT2? IOUT2?
    // with LF, the reading with IOUT2?; PSP: L, one line, U 0 with output off
    {
      auto gpd = DmmDecoder::getInstance(FrameFormat::GwInstekGPD);
      auto bad = [&](const char *what)
      {
        qWarning() << "GwInstek:" << what;
        ++problems;
      };
      const QByteArrayList answers = { "12.000V\n", "0.500A\n", "5.000V\n", "1.000A\n" };
      std::optional<DmmDecoder::DmmResponse> r;
      for (const QByteArray &a : answers)
      {
        if (!gpd->pollRequest().endsWith("?\n"))
          bad("questions end with LF");
        r = gpd->decode(a, 0);
        if (r && a != answers.last())
          bad("the reading only with IOUT2?");
      }
      if (!r || r->channels.size() != 6 || r->channels[0].dval != 12.0 || r->channels[1].dval != 0.5
          || r->channels[2].dval != 5.0 || r->channels[3].dval != 1.0 || r->channels[3].unit != "A"
          || r->channels[4].dval != 6.0 || r->channels[5].dval != 5.0 || r->channels[5].unit != "W")
        bad("U1 I1 U2 I2 P1 P2");
      if (gpd->pollRequest() != "VOUT1?\n")
        bad("the round starts again");

      auto psp = DmmDecoder::getInstance(FrameFormat::GwInstekPSP);
      if (psp->pollRequest() != "L\r\n")
        bad("PSP: L with CR LF");
      r = psp->decode("V12.34A1.234W015.2U40I5.0000000000000\r\n", 0);   // output off
      if (!r || r->channels[0].dval != 0.0 || r->channels[1].dval != 1.234)
        bad("PSP: U 0 with the output off");
    }
    // OWON XDM (libsigrok scpi-dmm): FUNC? every 4th round, MEAS1? the
    // value in base units; 1E+9 overload
    {
      auto xdm = DmmDecoder::getInstance(FrameFormat::OwonXDM);
      auto bad = [&](const char *what)
      {
        qWarning() << "OwonXDM:" << what;
        ++problems;
      };
      if (xdm->pollRequest() != "FUNC?\n" || xdm->pollRequest() != "MEAS1?\n" || xdm->pollRequest() != "MEAS1?\n")
        bad("the plan: FUNC?, then MEAS1?");
      xdm = DmmDecoder::getInstance(FrameFormat::OwonXDM);   // the plan from the start
      xdm->pollRequest();
      if (xdm->decode("\"VOLT AC\"\n", 0))
        bad("FUNC? gives no reading");
      xdm->pollRequest();
      auto r = xdm->decode("+1.23456E-01\n", 0);
      if (!r || r->main().special != "AC" || std::abs(r->main().dval - 0.123456) > 1e-12 || !r->main().unit.endsWith("V"))
        bad("MEAS1? after VOLT AC: 0.123456 V AC");
      xdm->pollRequest();
      r = xdm->decode("1E+9\n", 0);
      if (!r || r->main().val != "OL")
        bad("1E+9 is the overload");
      if (xdm->keyRequest("temp") != "CONF:TEMP:RTD PT100" || xdm->keyRequest("dcv") != "CONF:VOLT:DC" || xdm->hasKey("hold", "XDM1041 *"))
        bad("the function keys");
    }
    // SCPI bench multimeters (34401A family): CONF? every 10th round, READ?
    // the value; a CONF? answer without a frame of its own
    {
      auto dmm = DmmDecoder::getInstance(FrameFormat::ScpiDmm);
      auto bad = [&](const char *what)
      {
        qWarning() << "ScpiDmm:" << what;
        ++problems;
      };
      if (dmm->pollRequest() != "CONF?\n" || dmm->pollRequest() != "READ?\n" || dmm->pollRequest() != "SYST:ERR?\n"
          || dmm->decode("0,\"No error\"\n", 0) || dmm->pollRequest() != "READ?\n")
        bad("the plan: CONF?, READ?, the error queue emptied once, READ?");
      dmm = DmmDecoder::getInstance(FrameFormat::ScpiDmm);   // the plan from the start
      const QByteArray conf = "\"CURR:AC +1.000000E+00,+1.000000E-06\"\n";
      char ring[FIFO_LENGTH] = {};
      for (int i = 0; i < conf.size(); ++i)
      {
        ring[i] = conf[i];
        if (dmm->checkFormat(ring, i))
          bad("the CONF? answer ends no frame");
      }
      dmm->pollRequest();
      dmm->pollRequest();
      auto r = dmm->decode(conf + "+2.50000000E-02\n", 0);
      if (!r || r->main().special != "AC" || std::abs(r->main().dval - 0.025) > 1e-12 || r->main().unit != "mA")
        bad("READ? after CURR:AC: 25 mA AC");
      dmm->pollRequest();   // SYST:ERR?, once after the first round
      dmm->decode("0,\"No error\"\n", 0);
      dmm->pollRequest();
      r = dmm->decode("-9.90000000E+37\n", 0);
      if (!r || r->main().val != "-OL")
        bad("-9.9E37 is the negative overload");
      // a function key: its command and CONF? in one write, between the plan's
      // questions; the answer alone is a frame then and turns the function
      auto *scpi = qobject_cast<DecoderScpi *>(dmm.get());
      if (scpi)
        scpi->connectionClosed();   // a new connection: its queue not emptied yet
      if (!scpi || !scpi->pressKey("ohm") || scpi->pressKey("hold"))
        bad("keys: ohm, no hold");
      // before it what the error queue holds from others, "" when unanswered
      QByteArrayList refused;
      QObject::connect(scpi, &DecoderScpi::commandRefused,
                       [&refused](const QByteArray &query, const QString &message) { refused << query + ' ' + message.toUtf8(); });
      if (dmm->pollRequest() != "SYST:ERR?\n" || dmm->decode("-113,\"Undefined header\"\n", 0) || dmm->pollRequest() != "SYST:ERR?\n"
          || dmm->decode("+2.50000000E-02\n", 0)->main().unit != "mA" || dmm->decode("+0,\"No error\"\n", 0) || !refused.isEmpty())
        bad("the queue emptied first, a late reading between, nobody blamed");
      if (dmm->pollRequest() != "CONF:RES\nCONF?\n")
        bad("the key goes with its read-back");
      const QByteArray res = "\"RES +1.0E+03,+1.0E-03\"\n";
      for (int i = 0; i < res.size(); ++i)
        ring[i] = res[i];
      if (!dmm->checkFormat(ring, res.size() - 1) || dmm->decode(res, 0))
        bad("the read-back is a frame, no reading");
      // refused: the first entry is the reason, the rest only read
      if (dmm->pollRequest() != "SYST:ERR?\n" || dmm->decode("-221,\"Settings conflict\"\n", 0) || dmm->pollRequest() != "SYST:ERR?\n"
          || dmm->decode("-350,\"Queue overflow\"\n", 0) || dmm->pollRequest() != "SYST:ERR?\n" || dmm->decode("0,\"No error\"\n", 0)
          || refused != QByteArrayList { "CONF? Settings conflict" })
        bad("the refusal told once, the queue read to its end");
      dmm->pollRequest();
      if (dmm->checkFormat(ring, res.size() - 1))
        bad("READ? asked again: a CONF? answer ends no frame");
      r = dmm->decode("+4.70000000E+03\n", 0);
      if (!r || r->main().unit != "kOhm")
        bad("after the key: 4.7 kOhm");
      // a meter that does not know SYST:ERR?: asked for one command, then not again
      auto mute = DmmDecoder::getInstance(FrameFormat::ScpiDmm);
      auto *muteScpi = qobject_cast<DecoderScpi *>(mute.get());
      muteScpi->pressKey("ohm");
      int ticks = 0;
      while (mute->pollRequest() != "CONF:RES\nCONF?\n") {
        if (++ticks >= 20)
          break;
      }
      mute->decode(res, 0);
      if (ticks >= 20 || mute->pollRequest() == "SYST:ERR?\n")
        bad("no answer to SYST:ERR?: the command goes, no more questions");
      mute->decode("+1.0E+00\n", 0);
      muteScpi->pressKey("dcv");
      if (mute->pollRequest() != "CONF:VOLT:DC\nCONF?\n")
        bad("the next command at once");
      // the terminal's errors are not the next key's: emptied before it
      muteScpi->connectionClosed();
      muteScpi->queueTerminal("FOO", 9);
      muteScpi->pressKey("ohm");
      if (mute->pollRequest() != "FOO\n*OPC?\n" || mute->decode("1\n", 0) || mute->pollRequest() != "SYST:ERR?\n")
        bad("after a line of the terminal: emptied before the key");
    }
    // the DM40 with opendm40: one message per reading, which the meter takes
    // up to 256 bytes long; the error queue emptied before a key
    {
      auto dm40 = DmmDecoder::getInstance(FrameFormat::OpenDM40);
      auto bad = [&](const char *what)
      {
        qWarning() << "OpenDM40:" << what;
        ++problems;
      };
      const QByteArray poll = dm40->pollRequest();
      if (!poll.startsWith("CONF?;") || !poll.endsWith('\n') || poll.count('\n') != 1 || poll.size() > 256)
        bad("one question of 256 characters at most");
      if (dm40->portWaitMs() < 3900 || dm40->answerWaitMs() <= dm40->portWaitMs())
        bad("waits for the AUTO coupling, longer than its port");
      if (dm40->settleMs() < 8000)
        bad("8 s for high resistances are no silence");
      for (const QByteArray &command : poll.trimmed().split(';'))
        if (command.size() > 64)
          bad("a command of 64 characters at most");
      const QByteArray tail = ";C;1;1;1;1;1;0;%1;AUTO,+6.000000E+00;AUTO,+6.000000E-02;AUTO,DC;DC\n";
      auto answer = [&tail](const char *conf, const char *value) { return '"' + QByteArray(conf) + '"' + QByteArray(tail).replace("%1", value); };
      auto r = dm40->decode(answer("VOLT +6.000000E+00,+1.000000E-05", "+9.91E37"), 0);
      if (!r || !r->main().noValue)
        bad("9.91E37 is no value");
      QByteArray next = dm40->pollRequest();
      if (next == "SYST:ERR?\n")
      {
        dm40->decode("0,\"No error\"\n", 0);
        next = dm40->pollRequest();
      }
      if (next != "*CLS;" + poll || next.size() > 256)
        bad("the entry a reading without a value leaves goes with the next question");
      r = dm40->decode(answer("RES +6.000000E+02,+1.000000E-02", "+9.9E37"), 0);
      if (!r || r->main().noValue || r->main().val != "OL")
        bad("9.9E37 is the overload");
      if (dm40->pollRequest() != poll)
        bad("no *CLS after a reading: the terminal's errors stay");
      r = dm40->decode(answer("VOLT +6.000000E+00,+1.000000E-05", "+1.095896E+00"), 0);
      if (!r || r->main().val != "1.09590" || std::abs(r->main().full - 6) > 1e-9)
        bad("with a digit more: still the 6 V range");
      // an empty line: it cannot answer. The measurement goes on
      {
        auto *terminal = qobject_cast<DecoderScpi *>(dm40.get());
        QList<quint64> unanswered;
        QObject::connect(terminal, &DecoderScpi::terminalNoAnswer, [&unanswered](quint64 tag) { unanswered << tag; });
        char ring[FIFO_LENGTH] = { '\n' };
        if (dm40->checkFormat(ring, 0))
          bad("an empty line while nothing is asked is no frame");
        terminal->queueTerminal("FOO?", 7);
        if (dm40->pollRequest() != "FOO?\n" || !dm40->checkFormat(ring, 0) || dm40->decode("\n", 0) || unanswered != QList<quint64> { 7 }
            || dm40->pollRequest() != poll)
          bad("an empty line ends the terminal's question at once");
        dm40->decode(answer("VOLT +6.000000E+00,+1.000000E-05", "+1.0E+00"), 0);
      }
      if (dm40->decode("+1.095896E+00\n", 0) || dm40->decode(answer("NEW +6.0E+00,+1.0E-05", "+1.0E+00"), 0))
        bad("a part of an answer and a function not known are no reading");
      if (!dm40->hasKey("dcv", "DM40C *") || !dm40->hasKey("cap", "DM40C *") || dm40->hasKey("hold", "DM40C *"))
        bad("the keys it has");
      auto *scpi = qobject_cast<DecoderScpi *>(dm40.get());
      if (!scpi || !scpi->pressKey("ohm"))
        bad("the ohm key");
      QByteArray sent;
      for (int i = 0; i < 10 && !sent.startsWith("*CLS;CONF:"); ++i)
      {
        sent = dm40->pollRequest();
        if (sent == "SYST:ERR?\n")
          dm40->decode("0,\"No error\"\n", 0);
        else if (sent == poll)
          dm40->decode(answer("VOLT +6.000000E+00,+1.000000E-05", "+1.0E+00"), 0);
      }
      if (sent != "*CLS;CONF:RES\nCONF?\n")
        bad("the key with the queue emptied before it, CONF? behind");
    }
    // the SCPI function names the multimeters share (Scpi::function())
    {
      auto bad = [&](const char *what)
      {
        qWarning() << "Scpi::function:" << what;
        ++problems;
      };
      struct Case { const char *answer; const char *unit; const char *special; };
      static const Case cases[] = {
        { "VOLT +1.0E+01,+3.0E-06", "V", "DC" }, { "\"VOLT AC\"", "V", "AC" }, { "VOLT:ACDC", "V", "ACDC" },
        { "CURR", "A", "DC" }, { "FRES +1.0E+02,+1.0E-06", "Ohm", "OH" }, { "CONT", "Ohm", "BUZ" },
        { "DIOD", "V", "DI" }, { "CAP", "F", "CA" }, { "FREQ +1.0E+01,+3.0E-06", "Hz", "FR" }, { "PER", "s", "" },
        { "TEMP:K CEL", "C", "TE" }, { "TEMP:K FAR", "dF", "TE" }, { "PULS:PDUT", "%", "" },
      };
      for (const Case &c : cases)
      {
        const Scpi::Function f = Scpi::function(QString::fromLatin1(c.answer));
        if (f.unit != QLatin1String(c.unit) || f.special != QLatin1String(c.special))
          bad(c.answer);
      }
      if (Scpi::function(u"+1.23450000E+00").isValid() || Scpi::function(u"SQU").isValid() || Scpi::function(u"VOLT:RAT").isValid())
        bad("a number, a square wave out, a ratio are no function");
      if (!Scpi::isNr3("+1.2345E+00") || !Scpi::isNr3("-9.9E+37") || Scpi::isNr3("\"DIOD\"") || Scpi::isNr3("1.5") || Scpi::isNr3("*3"))
        bad("isNr3");
    }
    // Manson HCS (libsigrok manson-hcs-3xxx): GETD -> VVVVCCCCM, then OK
    {
      auto manson = DmmDecoder::getInstance(FrameFormat::Manson);
      auto bad = [&](const char *what)
      {
        qWarning() << "Manson:" << what;
        ++problems;
      };
      if (manson->pollRequest() != "GETD\r")
        bad("GETD with CR");
      const QByteArray frame = "120000500\rOK\r";
      char ring[FIFO_LENGTH] = {};
      bool cut = false;
      for (int i = 0; i < frame.size(); ++i)
      {
        ring[i] = frame[i];
        cut = manson->checkFormat(ring, i);
        if (cut && i != frame.size() - 1)
          bad("cut before the OK line");
      }
      if (!cut)
        bad("the OK line ends the frame");
      double u = 0, i = 0, p = 0;
      const auto r = manson->decode(frame, 0);
      if (!r || !DecoderOwonSPM::supplyValues(*r, u, i, p) || u != 12.0 || i != 0.5 || std::abs(p - 6.0) > 1e-9)
        bad("12.00 V 0.50 A 6 W");
    }
    // Motech LPS-30x (libsigrok motech-lps-30x): VOUT1, IOUT1, (VOUT2,
    // IOUT2,) STATUS, each answered with a line and OK; the reading with STATUS
    {
      auto base = DmmDecoder::getInstance(FrameFormat::Motech);
      auto *motech = qobject_cast<DecoderOkSupply *>(base.get());
      auto bad = [&](const char *what)
      {
        qWarning() << "Motech:" << what;
        ++problems;
      };
      motech->setModel("LPS-305 *");
      QByteArrayList asked;
      for (int k = 0; k < 6; ++k)
        asked << motech->pollRequest();
      if (asked != QByteArrayList{ "VOUT1\r\n", "IOUT1\r\n", "VOUT2\r\n", "IOUT2\r\n", "STATUS\r\n", "VOUT1\r\n" })
        bad("the round of two channels");
      {
        // two channels: U1 I1 U2 I2, then P1 P2 (ids 4 5)
        motech->setModel("LPS-305 *");
        const QByteArrayList two = { "12.00\r\nOK\r", "\n0.500\r\nOK\r", "\n5.00\r\nOK\r", "\n1.000\r\nOK\r", "\n64\r\nOK\r" };
        std::optional<DmmDecoder::DmmResponse> dual;
        for (const QByteArray &a : two)
        {
          motech->pollRequest();
          dual = motech->decode(a, 0);
        }
        if (!dual || dual->channels.size() != 6 || dual->channels[2].dval != 5.0 || dual->channels[3].dval != 1.0
            || dual->channels[4].id != 4 || dual->channels[4].dval != 6.0 || dual->channels[5].dval != 5.0
            || dual->channels[5].unit != "W")
          bad("two channels: U1 I1 U2 I2 P1 P2");
      }
      motech->setModel("LPS-301 *");
      const QByteArrayList answers = { "12.34\r\nOK\r", "\n0.500\r\nOK\r", "\n64\r\nOK\r" };
      std::optional<DmmDecoder::DmmResponse> r;
      for (const QByteArray &a : answers)
      {
        motech->pollRequest();
        r = motech->decode(a, 0);
        if (!r && !motech->lastWasQueuedAnswer())
          bad("a part of the round is no error");
      }
      double u = 0, i = 0, p = 0;
      if (!r || r->channels.size() != 3 || !DecoderOwonSPM::supplyValues(*r, u, i, p) || u != 12.34 || i != 0.5)
        bad("STATUS gives U, I, P of channel 1");
      if (DecoderOkSupply::motechChannels("LPS-304 *") != 2 || DecoderOkSupply::motechChannels("LPS-303 *") != 1)
        bad("channels by model");
    }
    // SCPI: missed some times because the device was away, with the next
    // question of the plan or with a queued one: the question keeps its time
    // to answer (R36-09); one the device does not know: test_dmm
    for (bool queued : { false, true })
    {
      auto psu = DmmDecoder::getInstance(FrameFormat::ScpiPsu);
      int missed = 0;
      bool known = false;
      bool away = false;
      for (int i = 0; i < 400 && missed < 6; ++i)
      {
        const QByteArray q = psu->pollRequest();
        const bool current = q.contains("MEAS:CURR");
        if (current && !std::exchange(known, true))
        {
          psu->decode("1.000\n", 0);   // it knows the question
          continue;
        }
        if (current && psu->answerWaitMs() == 0)
        {
          qWarning() << "SCPI: given up after" << missed << "misses while the device was away" << queued;
          ++problems;
          break;
        }
        // away for it each time, and for every other voltage before it or for
        // the queued question behind it
        missed += current;
        if (current && queued)
          qobject_cast<DecoderScpi *>(psu.get())->queueQuery("QUEUED?");
        if (q.contains("MEAS:VOLT") && !queued)
          away = !away;
        if (!q.isEmpty() && !current && !away && !q.contains("QUEUED"))
          psu->decode(q.contains("ERR") ? "0,\"No error\"\n" : "1.000\n", 0);
      }
    }
    // SCPI: the voltage measured comes late, when a setpoint it never told was
    // asked behind it: not taken for the setpoint; in time it is (R36-12)
    {
      auto psu = DmmDecoder::getInstance(FrameFormat::ScpiPsu);
      auto *scpi = qobject_cast<DecoderScpi *>(psu.get());
      QList<QPair<QByteArray, QString>> answers;
      QObject::connect(scpi, &DecoderScpi::answerReceived, [&](const QByteArray &q, const QString &a) { answers.append({ q, a }); });
      auto ask = [&](const QByteArray &what, bool answer)
      {
        for (int i = 0; i < 200; ++i)
        {
          const QByteArray q = psu->pollRequest();
          if (q.contains(what))
            return true;
          if (!q.isEmpty() && answer)
            psu->decode(q.contains("ERR") ? "0,\"No error\"\n" : "1.000\n", 0);
        }
        return false;
      };
      auto told = [&] { return std::count_if(answers.cbegin(), answers.cend(), [](const auto &a) { return a.first == "SET?"; }); };
      bool ok = ask("MEAS:CURR", true) && ask("MEAS:VOLT", true);   // this one is not answered in time
      scpi->queueQuery("SET?");
      ok = ok && ask("SET?", false);
      psu->decode("12.000\n", 0);
      ok = ok && told() == 0 && scpi->lastWasQueuedAnswer();
      scpi->queueQuery("SET?");
      ok = ok && ask("SET?", true);
      psu->decode("5.000\n", 0);
      if (!ok || told() != 1 || answers.last().second != "5.000")
      {
        qWarning() << "SCPI: a late answer taken for a question never answered" << answers;
        ++problems;
      }
    }
    // Korad KA3005P (libsigrok korad-kaxxxxp): VOUT1?, IOUT1?, STATUS? in
    // turn, the setpoints every 8th round; 5 characters without a
    // terminator, STATUS? one byte; the reading with STATUS?; a command goes
    // out alone, its read-back on the next tick
    {
      auto base = DmmDecoder::getInstance(FrameFormat::Korad);
      auto *korad = qobject_cast<DecoderKorad *>(base.get());
      auto bad = [&](const char *what)
      {
        qWarning() << "Korad:" << what;
        ++problems;
      };
      QList<QPair<QByteArray, QString>> answers;
      QList<QPair<bool, int>> status;
      QObject::connect(korad, &DecoderKorad::answerReceived,
                       [&](const QByteArray &q, const QString &a) { answers.append({ q, a }); });
      QObject::connect(korad, &DecoderKorad::powerStatus, [&](bool on, int mode) { status.append({ on, mode }); });
      QByteArrayList asked;
      // answers as the supply would; the status with nothing measured yet too
      for (int i = 0; i < 8; ++i)
      {
        asked << korad->pollRequest();
        korad->decode(asked.last() == "STATUS?" ? QByteArray(1, char(0x41)) : QByteArray("01.00"), 0);
      }
      if (asked != QByteArrayList{ "VOUT1?", "IOUT1?", "STATUS?", "VSET1?", "ISET1?", "VOUT1?", "IOUT1?", "STATUS?" })
        bad("the round, the setpoints in the first");

      korad->pollRequest();   // VOUT1?
      if (korad->decode("12.00", 0))
        bad("VOUT1? gives no reading yet");
      korad->pollRequest();   // IOUT1?
      korad->decode("0.500", 0);
      korad->pollRequest();   // STATUS?
      const auto r = korad->decode(QByteArray(1, char(0x41)), 0);   // output on, CV
      double u = 0, i = 0, p = 0;
      if (!r || !DecoderOwonSPM::supplyValues(*r, u, i, p) || u != 12.0 || i != 0.5 || std::abs(p - 6.0) > 1e-9
          || r->channels[0].unit != "V" || r->channels[2].unit != "W")
        bad("STATUS? gives U, I, P");
      if (status.isEmpty() || status.last() != qMakePair(true, 1))
        bad("0x41: output on, CV");
      korad->pollRequest();
      korad->decode("1.000", 0);
      korad->pollRequest();
      korad->decode("1.000", 0);
      korad->pollRequest();
      korad->decode(QByteArray(1, char(0x40)), 0);
      if (status.last() != qMakePair(true, 2))
        bad("0x40: CC");
      // an answer that came too late is the question's before: "0" is no
      // status with the output off, the status no voltage
      const qsizetype told = status.size();
      korad->queueQuery("STATUS?");
      if (korad->pollRequest() != "VOUT1?" || korad->decode("05.00", 0))
        bad("a value before the status");
      if (korad->pollRequest() != "STATUS?" || korad->decode("05.00", 0) || status.size() != told)
        bad("a voltage for the status: the output not taken for off");
      korad->queueQuery("VSET1?");
      answers.clear();
      if (korad->pollRequest() != "VSET1?" || korad->decode("1", 0) || !answers.isEmpty())
        bad("a status for the voltage: not taken");
      if (korad->answerWaitMs() != 0)
        bad("nothing asked: no wait");

      // one byte of noise confirms no off (R36-04): the status is asked only
      // behind a value, a supply that gives none is not asked for it
      korad->queueUrgent("STATUS?", "OUT0", true);
      for (int i = 0; i < 12; ++i)
      {
        if (korad->pollRequest() == "STATUS?" || korad->decode(QByteArray(1, '\0'), 0))
          bad("no value came: no status");
        if (i % 3 == 2)
          korad->queueUrgent("STATUS?", "OUT0", false);   // the repetitions
      }
      if (status.size() != told)
        bad("noise is no status");
      korad->queueUrgent("STATUS?", "OUT0", false);
      for (int i = 0; i < 2 && korad->pollRequest() != "VOUT1?"; ++i)
        ;
      korad->decode("05.00", 0);
      korad->queueUrgent("STATUS?", "OUT0", false);   // in between: not from the start again
      if (korad->pollRequest() != "STATUS?" || korad->decode(QByteArray(1, '\1'), 0) || status.size() != told + 1 || status.last().first)
        bad("it answers again: the off is confirmed");

      // silent after the current: the first reading behind it has a new one (R36-05)
      while (korad->pollRequest() != "IOUT1?")
        korad->decode("05.00", 0);
      korad->decode("4.000", 0);
      for (int i = 0; i < 6; ++i)
        korad->pollRequest();
      std::optional<DmmDecoder::DmmResponse> back;
      for (int i = 0; i < 12 && !back; ++i)
      {
        const QByteArray q = korad->pollRequest();
        back = korad->decode(q == "STATUS?" ? QByteArray(1, char(0x41)) : q == "IOUT1?" ? QByteArray("0.100") : QByteArray("05.00"), 0);
      }
      if (!back || !DecoderOwonSPM::supplyValues(*back, u, i, p) || i != 0.1)
        bad("no current from before a silence");

      korad->queueQuery("VSET1?", "VSET1:05.00");
      if (korad->pollRequest() != "VSET1:05.00" || korad->pollRequest() != "VSET1?")
        bad("a command alone, then its read-back");
      answers.clear();
      korad->decode("05.00", 0);
      if (answers.size() != 1 || answers[0].first != "VSET1?" || answers[0].second != "05.00" || !korad->lastWasQueuedAnswer())
        bad("the read-back's answer");
      korad->pollRequest();
      answers.clear();
      if (korad->decode("12.34", 0) || !answers.isEmpty())
        bad("after the queue the round goes on (VOUT1?), not an answer");

      double vMax = 0, iMax = 0;
      DecoderKorad::ranges("KD6005P *", vMax, iMax);
      if (vMax != 60 || iMax != 5)
        bad("KD6005P: 60 V 5 A");
      DecoderKorad::ranges("72-2535 *", vMax, iMax);
      if (vMax != 30 || iMax != 3)
        bad("72-2535: 30 V 3 A");
      DecoderKorad::ranges("KA3010P *", vMax, iMax);
      if (vMax != 30 || iMax != 10)
        bad("KA3010P: 30 V 10 A");
      DecoderKorad::ranges("KA6002P *", vMax, iMax);
      if (vMax != 60 || iMax != 2)
        bad("KA6002P: 60 V 2 A");
    }
    // OWON P4000 (TestController): MEAS:VOLT? then MEAS:CURR?, the reading
    // with the current, P = U·I
    {
      auto p4 = DmmDecoder::getInstance(FrameFormat::OwonP4000);
      auto bad = [&](const char *what)
      {
        qWarning() << "OwonP4000:" << what;
        ++problems;
      };
      if (p4->pollRequest() != "MEAS:VOLT?\n" || p4->pollRequest() != "MEAS:CURR?\n")
        bad("U, then I");
      double u = 0, i = 0, p = 0;
      auto p4b = DmmDecoder::getInstance(FrameFormat::OwonP4000);   // a fresh plan
      p4b->pollRequest();
      if (p4b->decode("12.000\r\n", 0))
        bad("MEAS:VOLT? alone gives no reading");
      p4b->pollRequest();
      const auto r = p4b->decode("0.500\r\n", 0);
      if (!r || !DecoderOwonSPM::supplyValues(*r, u, i, p) || u != 12.0 || i != 0.5 || p != 6.0 || !r->error.isEmpty())
        bad("MEAS:CURR? gives U, I, P");
    }
    // OWON SPM (programming manual): the supply's and the multimeter's
    // question in turn; the supply's line gives three values, P third; an
    // overload and a line with no number in the multimeter's; a kOhm unit
    {
      auto spm = DmmDecoder::getInstance(FrameFormat::OwonSPM);
      auto bad = [&](const char *what)
      {
        qWarning() << "OwonSPM:" << what;
        ++problems;
      };
      const QByteArray first = spm->pollRequest(), second = spm->pollRequest(), third = spm->pollRequest();
      if (first != "MEAS:ALL:INFO?\n" || second != "CONF:ALL?\n" || third != "OUTP?\n")
        bad("measurement, configuration and periodic OUTP polling are not in turn");
      auto *scpi = qobject_cast<DecoderScpi *>(spm.get());
      if (!scpi)
        bad("not an SCPI decoder");
      else
      {
        scpi->queueQuery("VOLT?", "VOLT 12.30");
        if (spm->pollRequest() != "VOLT 12.30\nVOLT?\n")
          bad("control write/query was not queued through the poll stream");
        if (spm->decode("12.300\n", 0) || !scpi->lastWasQueuedAnswer())
          bad("setpoint read-back was treated as a measurement frame");
        scpi->queueQuery("CURR?", "CURR 1.250");
        if (spm->pollRequest() != "CURR 1.250\nCURR?\n")
          bad("current-limit write/query was not queued through the poll stream");
        if (spm->decode("1.250\n", 0) || !scpi->lastWasQueuedAnswer())
          bad("current-limit read-back was treated as a measurement frame");
      }
      if (scpi)
      {
        // the plan goes on where it was: its read-back of the voltage set
        if (spm->pollRequest() != "VOLT?\n")
          bad("the measurement plan did not resume after a queued control query");
        scpi->queueQuery("OUTP?");
        if (spm->pollRequest() != "OUTP?\n")
          bad("queued output-state query was not serialized with meter polling");
        if (spm->decode("1\n", 0) || !scpi->lastWasQueuedAnswer())
          bad("OUTP status was treated as a measurement frame");
      }
      const auto supply = spm->decode("12.000 0.500 6.000 0 0 1 1\n", 0);
      double supplyU = 0, supplyI = 0, supplyP = 0;
      if (!supply || supply->channels.size() != 3 || supply->channels[0].id != DecoderOwonSPM::Voltage
          || supply->channels[1].id != DecoderOwonSPM::Current || supply->channels[2].id != DecoderOwonSPM::Power
          || supply->channels[2].unit != "W" || supply->channels[2].dval != 6.0 || supply->error != "OTP"
          || !DecoderOwonSPM::supplyValues(*supply, supplyU, supplyI, supplyP) || supplyU != 12.0 || supplyI != 0.5
          || supplyP != 6.0)
        bad("supply: U, I, P are a complete measured triplet with ids 0-2");
      // the real SPM6103 (29.11.): commas, OVP tripped at 6 V over OVP 5.5 V
      const auto tripped = spm->decode("5.670,0.000,0.000,ON,OFF,OFF,3\n", 0);
      if (!tripped || tripped->error != "OVP " + DecoderOwonSPM::tr("Failure"))
        bad("real device: OVP tripped is the reading's error");
      const auto dmm = spm->decode("RES,+1.0Ohm,AUTO,200Ohm\n", 0);
      if (!dmm || dmm->channels.size() != 1 || dmm->channels[0].id != DecoderOwonSPM::Multimeter
          || DecoderOwonSPM::supplyValues(*dmm, supplyU, supplyI, supplyP))
        bad("CONF:ALL? is a separate multimeter value and must not clear PSU measurements");
      const auto ol = spm->decode("RES,OL,AUTO,200Ohm\n", 0);
      if (!ol || ol->main().val != "OL" || ol->main().unit != "Ohm" || ol->main().noValue)
        bad("multimeter: OL is an overload");
      const auto none = spm->decode("CAP,----,AUTO,2nF\n", 0);
      if (!none || !none->main().noValue || none->main().unit != "F")
        bad("multimeter: no number shown");
      const auto kohm = spm->decode("RES,+1.2345KOhm,AUTO,2KOhm\n", 0);
      if (!kohm || kohm->main().unit != "kOhm" || kohm->main().val != "1.2345" || std::fabs(kohm->main().dval - 1234.5) > 1e-9)
        bad("multimeter: KOhm read as kOhm");
      if (spm->decode("SPM6103 garbage\n", 0))
        bad("a line that is no answer is read");
      if (auto *q = qobject_cast<DecoderScpi *>(spm.get()))
      {
        // no answer: a tick skipped, the query again (twice at most), then the plan
        q->queueQuery("VOLT?", "VOLT 1.00");
        QByteArrayList polls;
        for (int k = 0; k < 6; ++k)
          polls << spm->pollRequest();
        const QByteArray after = spm->pollRequest();
        if (polls != QByteArrayList { "VOLT 1.00\nVOLT?\n", "", "VOLT?\n", "", "VOLT?\n", "" } || after.isEmpty() || after == "VOLT?\n")
          bad("a queued query without answer must not stop the plan");
      }
      if (auto *q = qobject_cast<DecoderScpi *>(spm.get()))
      {
        // the SCPI terminal: a question as it is, a command with *OPC?, the
        // answers to it and not to parseAnswer(), silence and a close told
        QList<QPair<quint64, QByteArray>> answers;
        QList<quint64> silent;
        QObject::connect(q, &DecoderScpi::terminalAnswer, [&](quint64 tag, const QByteArray &a) { answers << qMakePair(tag, a); });
        QObject::connect(q, &DecoderScpi::terminalNoAnswer, [&](quint64 tag) { silent << tag; });
        spm->decode("0\n", 0);   // whatever was pending
        q->queueTerminal(" SYST:VERS? ", 7);
        if (spm->pollRequest() != "SYST:VERS?\n")
          bad("terminal: a question goes out as it is");
        if (spm->decode("1999.0\n", 0) || !q->lastWasQueuedAnswer() || answers != QList{ qMakePair(quint64(7), QByteArray("1999.0")) })
          bad("terminal: the answer is the terminal's, no reading");
        q->queueTerminal("VOLT 3", 8);
        if (spm->pollRequest() != "VOLT 3\n*OPC?\n")
          bad("terminal: a command is followed by *OPC?");
        spm->decode("1\n", 0);
        if (answers.size() != 2 || answers.last().first != 8)
          bad("terminal: the command's *OPC? answers it");
        q->queueTerminal("FOO?", 9);
        for (int k = 0; k < 7; ++k)
          spm->pollRequest();
        if (silent != QList<quint64>{ 9 })
          bad("terminal: a question without answer is told once");
        q->queueTerminal("BAR?", 10);
        q->queueQuery("OUTP?");
        q->queueUrgent("OUTP?", "OUTP OFF", true);   // an off does not drop the terminal's line
        q->connectionClosed();
        if (silent != QList<quint64>{ 9, 10 })
          bad("terminal: its lines dropped by a close are told");
        // three outputs off: a repetition is left out as often as read-backs
        // wait, and the one that goes then does not lose its place (R35-01)
        const QByteArrayList offs = { "A OFF", "B OFF", "C OFF" };
        const QByteArrayList asks = { "A?", "B?", "C?" };
        for (int k = 0; k < 3; ++k)
          q->queueUrgent(asks[k], offs[k], false);
        if (spm->urgentRequest() != "A OFF\nB OFF\nC OFF\n")
          bad("offs: the first ones go at once");
        auto nextAsked = [&]
        {
          for (int k = 0; k < 20; ++k)
          {
            const QByteArray asked = spm->pollRequest().trimmed();
            if (asks.contains(asked))
              return asked;
            if (!asked.isEmpty())
              spm->decode(asked.contains("ERR") ? "0,\"No error\"\n" : "1\n", 0);
          }
          return QByteArray();
        };
        if (nextAsked() != "C?")
          bad("offs: the last one is asked first");
        for (int round = 0; round < 3; ++round)
          for (int k = 0; k < 3; ++k)
            q->queueUrgent(asks[k], offs[k], false);
        if (!spm->urgentRequest().isEmpty())
          bad("offs: three read-backs wait, three repetitions left out");
        q->queueUrgent("B?", "B OFF", false);
        if (spm->urgentRequest() != "B OFF\n")
          bad("offs: the next repetition goes");
        spm->decode("0\n", 0);
        if (nextAsked() != "B?")
          bad("offs: its read-back keeps its place");
      }
    }
    // UT117C (synthetic frames, ut117c.md): the poll and the keys as the
    // app sends them, keys greyed out by function, NCV, µF and low
    // battery, both length conventions, a wrong sum
    {
      auto ut117c = DmmDecoder::getInstance(FrameFormat::UniTUT117C);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT117C:" << what;
        ++problems;
      };
      if (ut117c->pollRequest() != QByteArray::fromHex("abcd0004050001" "81"))
        bad("the poll is not AB CD 00 04 05 00 01 81");
      const QList<QPair<const char *, const char *>> keys = {
        { "hold", "abcd0004125a01e8" }, { "select1", "abcd0004015a01d7" }, { "range", "abcd00040201017f" },
        { "auto", "abcd00040200017e" }, { "rel", "abcd0004035a01d9" }, { "minmax", "abcd000404010181" },
        { "minmax_off", "abcd000404000180" }, { "lpf", "abcd0004145a01ea" }, { "lamp", "abcd0004155a01eb" },
      };
      for (const auto &k : keys)
        if (ut117c->keyRequest(k.first) != QByteArray::fromHex(k.second))
          bad(qPrintable(QString("key %1 is not %2").arg(k.first, k.second)));
      const Reading none;
      const auto ncv = ut117c->decode(QByteArray::fromHex("abcd0014020d31002020202020202020202030000000033c"), 0);
      if (!ncv || ncv->main().val != "HI" || !ncv->main().noValue || ncv->main().special != "NCV")
        bad("NCV range '1' is not HI without a value");
      if (ut117c->keyWorks("hold", "", none) || !ut117c->keyWorks("select1", "", none))
        bad("NCV: HOLD not grey or SELECT grey");
      const auto cap = ut117c->decode(QByteArray::fromHex("abcd001402093100202020342e3730754620300008000404"), 0);
      if (!cap || cap->main().unit != QString::fromUtf8("µF") || cap->main().val != "4.70" || !cap->lowBat
          || std::abs(cap->main().dval - 4.7e-6) > 1e-12)
        bad("capacitance: not 4.70 µF with low battery");
      if (!ut117c->keyWorks("range", "", none) || ut117c->keyWorks("lpf", "", none))
        bad("capacitance: RANGE grey or LPF not grey");
      const auto dcv = ut117c->decode(QByteArray::fromHex("abcd0012020430002020352e3132335620203000000003bf"), 0);
      if (!dcv || dcv->main().val != "5.123" || dcv->main().special != "DC")
        bad("the reading with length 0x12 (libreble) is not read");
      if (ut117c->keyWorks("select1", "", none))
        bad("DC V: SELECT not grey");
      if (ut117c->decode(QByteArray::fromHex("abcd0014020430002020352e3132335620203000000003c2"), 0))
        bad("a wrong sum gives a reading");
      if (ut117c->decode(QByteArray::fromHex("abcd0004010001" "7d"), 0))
        bad("a key's answer gives a reading");
    }
    // UT219PV (synthetic frames, ut219pv.md): two displays, none where the
    // function has none; HOLD and ZERO; the keys; a save key on the meter
    // answered once; LPF only with a low-pass twin
    {
      auto ut219pv = DmmDecoder::getInstance(FrameFormat::UniTUT219PV);
      auto bad = [&](const char *what)
      {
        qWarning() << "UT219PV:" << what;
        ++problems;
      };
      const QList<QPair<const char *, const char *>> keys = {
        { "select1", "abcd0004015a01d7" }, { "hold", "abcd0004125a01e8" }, { "autohold", "abcd0004115a01e7" },
        { "minmax", "abcd000404010181" }, { "minmax_off", "abcd000404000180" }, { "inrush", "abcd0004135a01e9" },
        { "lpf", "abcd0004145a01ea" }, { "zero", "abcd0004035a01d9" },
      };
      for (const auto &k : keys)
        if (ut219pv->keyRequest(k.first) != QByteArray::fromHex(k.second))
          bad(qPrintable(QString("key %1 is not %2").arg(k.first, k.second)));
      const Reading none;
      const auto acv = ut219pv->decode(QByteArray::fromHex("abcd0022020330203233302e34562020302035302e3030487a202020303030003400000006a5"), 0);
      if (!acv || acv->channels.size() != 2 || acv->channels[1].val != "50.00" || acv->channels[1].unit != "Hz"
          || acv->channels[1].special != "HZ")
        bad("AC V: the second display is not 50.00 Hz");
      if (!ut219pv->keyWorks("lpf", "", none))
        bad("AC V: LPF grey");
      const auto dca = ut219pv->decode(QByteArray::fromHex("abcd00220201302031322e3334412020302020202020202020202020303030003400000005ba"), 0);
      if (!dca || dca->main().val != "12.34" || !dca->channels[1].val.isEmpty())
        bad("DC A: not 12.34 A with the second value empty");
      if (ut219pv->keyWorks("lpf", "", none))
        bad("DC A: LPF not grey");
      const auto temp = ut219pv->decode(QByteArray::fromHex("abcd0022021130202032332e356f432030202037342e336f46202020303030003400000006cc"), 0);
      if (!temp || temp->main().unit != "C" || temp->channels[1].unit != "dF" || temp->channels[1].val != "74.3")
        bad("temperature: not 23.5 C and 74.3 dF");
      const auto held = ut219pv->decode(QByteArray::fromHex("abcd002202023020202d312e32562020302020202020202020202020303030003406000005bc"), 0);
      if (!held || !held->hold || held->main().val != "-1.2" || !(held->main().states & SampleFlag::Relative))
        bad("HOLD and ZERO: not -1.2 V held, relative");
      const auto flex = ut219pv->decode(QByteArray::fromHex("abcd002202133020202020202020202030202020202020202020202030303000340000000553"), 0);
      if (!flex || !flex->main().noValue)
        bad("flex clamp missing: not without a value");
      if (ut219pv->decode(QByteArray::fromHex("abcd00040c000188"), 0))
        bad("a save key gives a reading");
      if (ut219pv->takeCommand() != QByteArray::fromHex("abcd00040c000188") || ut219pv->takeCommand().size())
        bad("the single-save key is not answered once with 0C 00");
      ut219pv->decode(QByteArray::fromHex("abcd00040a5a01e0"), 0);
      if (ut219pv->takeCommand() != QByteArray::fromHex("abcd00040a000186"))
        bad("the multi-save key is not answered with 0A 00");
    }
    // text lines (Serial Plotter, Teleplot): a value per name up to four,
    // a Teleplot line gives its one value, xy two, skipped lines, the rest
    // of a line too long for the reader
    {
      auto lines = DmmDecoder::getInstance(FrameFormat::TextLines);
      auto bad = [&](const char *what)
      {
        qWarning() << "TextLines:" << what;
        ++problems;
      };
      auto line = [&](const char *text) { return lines->decode(QByteArray(text) + "\r\n", 0); };
      const auto first = line("a:1,b:2");
      if (!first || first->channels.size() != 2 || first->channels[0].id != 0 || first->channels[1].id != 1
          || first->channels[1].name != "b" || first->channels[1].val != "2")
        bad("a:1,b:2 is not values 1 and 2 named a and b");
      const auto b = line("b:7.5\xc2\xa7mV");
      if (!b || b->channels.size() != 1 || b->main().id != 1 || b->main().unit != "mV" || std::abs(b->main().dval - 0.0075) > 1e-12)
        bad("Teleplot b:7.5 mV is not value 2 alone, 0.0075");
      const auto xy = line("p:12.3:45.67|xy");
      if (!xy || xy->channels.size() != 2 || xy->channels[0].id != 2 || xy->channels[0].name != "p.x"
          || xy->channels[1].id != 3 || xy->channels[1].val != "45.67")
        bad("p:12.3:45.67|xy is not values 3 and 4, p.x and p.y");
      const auto fifth = line("e:5,a:9");
      if (!fifth || fifth->channels.size() != 1 || fifth->main().id != 0 || fifth->main().val != "9")
        bad("a fifth name is not left out");
      for (const char *skipped : { "hello world", "v:abc", "nan", "inf", "x:1:2:3", "p:1|xy", "a:1,b:x",
                                   "state:on|t", ">:Hello world", "3D|cube:S:cube", "", "\xff\xfe" })
        if (line(skipped))
          bad(qPrintable(QString("not skipped: ") + skipped));
      // a label that is a unit is the unit too; "C" alone and words are names
      auto units = DmmDecoder::getInstance(FrameFormat::TextLines);
      const auto va = units->decode("V:3.31,mA:12.5,temp:20,C:1\r\n", 0);
      if (!va || va->channels.size() != 4 || va->channels[0].unit != "V" || !va->channels[0].name.isEmpty()
          || va->channels[1].unit != "mA" || std::abs(va->channels[1].dval - 0.0125) > 1e-12
          || !va->channels[2].unit.isEmpty() || !va->channels[3].unit.isEmpty())
        bad("V, mA as units and not as names (named by what they measure); temp and C not");
      // units chosen in the settings: the number as sent, in that unit;
      // "none" takes the label's unit away, an empty entry keeps it
      auto chosen = DmmDecoder::getInstance(FrameFormat::TextLines);
      chosen->setUnits({"°C", "none", ""});
      const auto ch = chosen->decode("mV:3.31,mA:12.5,temp:20\r\n", 0);
      if (!ch || ch->channels.size() != 3 || ch->channels[0].unit != "°C" || std::abs(ch->channels[0].dval - 3.31) > 1e-12
          || !ch->channels[1].unit.isEmpty() || std::abs(ch->channels[1].dval - 12.5) > 1e-12
          || !ch->channels[2].unit.isEmpty() || ch->channels[2].name != "temp"
          || ch->channels[0].name != "mV" || ch->channels[1].name != "mA")
        bad("units chosen per value");
      const auto ch2 = chosen->decode("mV:1,mA:2,temp:3,V:4\r\n", 0);
      if (!ch2 || ch2->channels.size() != 4 || ch2->channels[3].unit != "V")
        bad("value 4 without a chosen unit keeps its label's");
      const QByteArray longLine(FIFO_LENGTH + 20, '1');
      for (int i = 0; i < longLine.size(); ++i)
        if (lines->checkFormat(longLine.constData(), size_t(qMin(i, FIFO_LENGTH - 1))))
          bad("a line without LF ends");
      if (line("a:23"))
        bad("the rest of a line too long for the reader is taken");
      if (!line("a:23"))
        bad("the line after it is not taken");
    }
    expect(ut61plus, "hold", "abcd034a01c5");
    expect(ut61plus, "minmax", "abcd034101bc");
    expect(ut61plus, "minmax_off", "abcd034201bd");
    expect(ut61plus, "select2", "abcd034901c4");
    expect(ut61plus, "peak", "abcd034d01c8");
    expect(ut61plus, "peak_off", "abcd034e01c9");
    // the UT202BT: RANGE, HOLD and its colour keys, as UNI-T's app sends them
    const FrameFormat::DataFormat ut202bt = FrameFormat::UniTUT202BT;
    expect(ut202bt, "range", "abcd034601c1");
    expect(ut202bt, "hold", "abcd034a01c5");
    expect(ut202bt, "fn_a", "abcd033101ac");
    expect(ut202bt, "fn_a_long", "abcd033201ad");
    expect(ut202bt, "fn_v", "abcd033301ae");
    expect(ut202bt, "fn_ohm", "abcd033501b0");
    expect(ut202bt, "fn_ncv", "abcd033601b1");
    expect(ut202bt, "fn_ncv_long", "abcd033701b2");
    expect(ut202bt, "auto", "");
    expect(ut202bt, "lamp", "");
    expect(ut202bt, "peak", "");
    expect(ut60bt, "fn_a", "");
    expect(ut61plus, "fn_v", "");
    // no PEAK on the UT61B+ and UT161B, whose manual has a plain MAX/MIN key
    // (dmm-tools f2dea93); the other UT61+ have it
    {
      auto d = DmmDecoder::getInstance(ut61plus);
      if (d->hasKey("peak", "UT61B+ *") || d->hasKey("peak_off", "UT161B (UT-D09 USB) *")
          || !d->hasKey("minmax", "UT61B+ *") || !d->hasKey("peak", "UT61E+ *") || !d->hasKey("peak", "UT161D *"))
      {
        qWarning() << "UT61+ keys per model: PEAK only where the manual has it";
        ++problems;
      }
    }
    // REL does nothing in °C, °F and LoZ V on a UT161D, HOLD and MIN/MAX do
    // (dmm-tools 94f2512, issue #7); DC V keeps REL. RANGE and AUTO are
    // asked of a UT61E+, which ignores both in LPF V (function 24)
    {
      auto d = DmmDecoder::getInstance(ut61plus);
      auto keysIn = [&](int fn)
      {
        QByteArray f = QByteArray::fromHex("abcd10");
        f.append(char(fn)).append("0").append("   19.9").append(2, char(0)).append(3, char(0));
        unsigned sum = 0;
        for (char ch : std::as_const(f))
          sum += static_cast<unsigned char>(ch);
        f.append(char(sum >> 8)).append(char(sum & 0xFF));
        const auto r = d->decode(f, 0);
        if (!r)
          return QString("no reading");
        ReadingAdapter adapter;
        const PortSample ps = adapter.adapt(*r, 0).first();
        Reading reading;   // what keyWorks() looks at
        reading.port = ps.port;
        reading.baseUnit = ps.decoderBaseUnit;
        reading.flags = ps.sample.flags;
        QString keys;
        for (const char *key : { "rel", "hold", "minmax" })
          keys += d->keyWorks(key, "UT161D (UT-D09 USB)", reading) ? key[0] : '-';
        // RANGE and AUTO do nothing in LPF V on a UT61E+ (dmm-tools 6b2a502)
        for (const char *key : { "range", "auto" })
          keys += d->keyWorks(key, "UT61E+ (CP2110 USB)", reading) ? key[0] : '-';
        return keys;
      };
      for (const auto &[fn, want] : { std::pair{ 2, "rhmra" }, { 10, "-hmra" }, { 11, "-hmra" }, { 21, "-hmra" }, { 24, "rhm--" } })
        if (keysIn(fn) != QLatin1String(want))
        {
          qWarning() << "UT161D keys in function" << fn << "give" << keysIn(fn) << "expected" << want;
          ++problems;
        }
    }
    expect(FrameFormat::Metex14, "hold", "");   // no remote control

    // the ZOTEK meters: AB CD 03 <key> 00 00 00 00 <sum>, scrambled with the
    // packets' key (dmm-tools ZOTEK spec §8: AUTO on air EA EC 70 ED ...)
    {
      const FrameFormat::DataFormat zotek = FrameFormat::ZotekBLE;
      auto z = DmmDecoder::getInstance(zotek);
      expect(zotek, "fn_auto", "eaec70eda2c132716499");
      expect(zotek, "hold", "eaec70e1a2c132716485");
      expect(zotek, "fn_cap", "eaec70e5a2c132716481");
      expect(zotek, "minmax", "eaec7084a2c1327164e6");
      expect(zotek, "range", "");
      auto zdecode = [&](const char *hex) { return z->decode(QByteArray::fromHex(hex), 0); };
      auto zcheck = [&](bool ok, const char *what)
      {
        if (!ok)
        {
          qWarning() << "ZOTEK:" << what;
          ++problems;
        }
      };
      // °C/°F sets the other unit than shown, ZERO only in capacitance
      zcheck(z->keyRequest("unit2") == QByteArray::fromHex("eaec70e3a2c13271649b"), "unit2 before a reading: °C");
      zcheck(z->keyRequest("zero").isEmpty(), "no ZERO before a reading");
      zdecode("1b847051a261ff2666aa3b");   // 25 C
      zcheck(z->keyRequest("unit2") == QByteArray::fromHex("eaec70e2a2c132716498"), "unit2 while °C: °F");
      zcheck(z->keyRequest("zero").isEmpty(), "no ZERO in °C");
      zdecode("1b8471153c2bd9fa77aa");   // 4.700 nF
      zcheck(z->keyRequest("zero") == QByteArray::fromHex("eaec70e0a2c13271649a"), "ZERO in capacitance");
      // the keys per model: all on the pocket meters, MAX/MIN on the dial ones
      zcheck(z->hasKey("fn_cap", "ZT-5B *") && z->hasKey("zero", "V05B *") && !z->hasKey("minmax", "ZT-5B *"),
             "ZT-5B keys");
      zcheck(!z->hasKey("fn_cap", "ZT-300AB *") && z->hasKey("minmax", "ZT-300AB *") && !z->hasKey("hold", "AN9002 *"),
             "ZT-300AB keys");
      zcheck(z->hasKey("hold", "ZT-5566SE *") && !z->hasKey("fn_auto", "ZT-5566SE *"), "ZT-5566SE keys");
      // NCV dashes, no number; a blank display at a function change is no reading
      const auto dashes = zdecode("1b847051a6c5367566aa3b");
      zcheck(dashes && dashes->main().val == "----" && dashes->main().special == "NCV", "dashes are NCV");
      zcheck(!zdecode("1b847055a2c1227166fa3a"), "blank display: no reading");
      // the layout names the model
      zcheck(z->modelsFromFrame(QByteArray::fromHex("1b847041085c7d7f66fa3a"))
               == QStringList({ "ZOTEK ZT-300AB *", "ANENG AN9002 *", "BSIDE ZT-300AB *", "BABATools AD900 *" }),
             "type 3 is the ZT-300AB (and the AD900 of unknown layout)");
      zcheck(z->hasKey("fn_auto", "BSIDE ZT-5B *") && !z->hasKey("hold", "BABATools AD900 *"), "BSIDE keys, none for the AD900");
      zcheck(z->modelsFromFrame(QByteArray::fromHex("1b8471153c2bd9fa66a9")).value(0) == "ZOTEK ZT-5B *", "type 2 is the ZT-5B");
      zcheck(z->modelsFromFrame(QByteArray::fromHex("0102030405")).isEmpty(), "no packet, no model");
      // a notification longer than its packet (zeros after it, the key on
      // air): two packets in a row are still two frames, each decoded
      const QByteArray rest = QByteArray::fromHex("3bd0e2a83314201aaabb");
      const QByteArray packet = QByteArray::fromHex("1b8471153c2bd9fa66a9");
      const QByteArray stream = packet + rest + packet + rest;
      char fifo[FIFO_LENGTH] = {};
      size_t length = 0;
      int frames = 0, values = 0;
      for (char c : stream)
      {
        fifo[length] = c;
        if (z->checkFormat(fifo, length))
        {
          const auto r = z->decode(QByteArray(fifo, int(length) + 1), 0);
          ++frames;
          values += r && r->main().val == "4.700" ? 1 : 0;
          length = 0;
        }
        else
          ++length;
      }
      zcheck(frames == 2 && values == 2, "longer notifications: two frames, two values");
    }

    // the OWON meters: <code> <01 short, 00 long> on 0xFFF3 (dmm-tools OWON
    // spec §7.1, §12.3: SELECT 01 01); HOLD held is the light
    {
      const FrameFormat::DataFormat owon = FrameFormat::OwonBLE;
      auto o = DmmDecoder::getInstance(owon);
      expect(owon, "select1", "0101");
      expect(owon, "hold", "0301");
      expect(owon, "lamp", "0300");
      expect(owon, "zero", "0401");
      expect(owon, "minmax", "0601");
      expect(owon, "fn_ncv", "");
      auto ocheck = [&](bool ok, const char *what)
      {
        if (!ok)
        {
          qWarning() << "OWON:" << what;
          ++problems;
        }
      };
      ocheck(o->hasKey("zero", "CM2100B") && !o->hasKey("range", "CM2100B") && !o->hasKey("rel", "CM2100B"),
             "CM2100B keys: SELECT, HOLD, ZERO, no RANGE");
      ocheck(o->hasKey("minmax", "B41T+ *") && !o->hasKey("minmax", "OW18E *") && !o->hasKey("lamp", "B33T+ *"),
             "MAX/MIN on the B35T+ and B41T+ only, no light key on the B33T+");
      // the model code in byte 0 of 0xFFF2 (spec §12.2: 18; pjpa365's B41T+: 41)
      ocheck(o->modelsFromInfo(QByteArray::fromHex("296300010200")) == QStringList({ "OWON B41T+ *" }), "code 41");
      ocheck(o->modelsFromInfo(QByteArray::fromHex("1263040009000000")) == QStringList({ "OWON OW16B *", "OWON OW18B *" }),
             "code 18: OW18B or OW16B");
      ocheck(o->modelsFromInfo(QByteArray::fromHex("15")) == QStringList({ "OWON CM2100B" }), "code 21");
      ocheck(o->modelsFromInfo(QByteArray::fromHex("63")).isEmpty() && o->modelsFromInfo({}).isEmpty(), "no model");
      // NCV dashes, no number; 0x6FFF is no reading; frames back in step
      // after a lost byte
      const auto dashes = o->decode(QByteArray::fromHex("60f300000300"), 0);
      ocheck(dashes && dashes->main().val == "---" && dashes->main().noValue, "NCV level 3 is three dashes");
      ocheck(!o->decode(QByteArray::fromHex("19f00400ff6f"), 0), "0x6FFF: no reading");
      const QByteArray frame = QByteArray::fromHex("19f00400bd09");
      const QByteArray stream = frame + frame.mid(1) + frame + frame;
      char fifo[FIFO_LENGTH] = {};
      size_t length = 0;
      int values = 0;
      for (char c : stream)
      {
        fifo[length] = c;
        if (o->checkFormat(fifo, length))
        {
          const auto r = o->decode(QByteArray(fifo + length - 5, 6), 0);
          values += r && r->main().val == "249.3" ? 1 : 0;
          length = 0;
        }
        else
          ++length;
      }
      ocheck(values == 3, "a lost byte: the two frames after it still read");
    }

    // the OWON 15-byte meters (dmm-tools OWON spec §10): the model codes of
    // both frames from either decoder, the keys, HOLD held as 09 01, the
    // VC871's sub-display under REL, a frame ending in FF and the scope
    // skipped, frames found again after six lost bytes
    {
      const FrameFormat::DataFormat owon15 = FrameFormat::OwonBLE15;
      auto o = DmmDecoder::getInstance(owon15);
      auto o6 = DmmDecoder::getInstance(FrameFormat::OwonBLE);
      auto ocheck = [&](bool ok, const char *what)
      {
        if (!ok)
        {
          qWarning() << "OWON 15:" << what;
          ++problems;
        }
      };
      expect(owon15, "lamp", "0901");
      expect(owon15, "peak", "0801");
      expect(owon15, "select2", "0501");
      ocheck(o->modelsFromInfo(QByteArray::fromHex("57")) == QStringList({ "Voltcraft VC871 *" })
               && o6->modelsFromInfo(QByteArray::fromHex("57")) == QStringList({ "Voltcraft VC871 *" }),
             "code 87: the VC871, from either decoder");
      const QStringList cms = o->modelsFromInfo(QByteArray::fromHex("65"));
      ocheck(cms.size() == 2 && cms.contains("OWON CMS101 *") && cms.contains("Uni-Trend UT217B *"), "code 101: CMS101 or UT217B");
      ocheck(o->modelsFromInfo(QByteArray::fromHex("21")) == QStringList({ "OWON B33 *", "OWON B33T+ *" }), "code 33: B33 or B33T+");
      ocheck(o->hasKey("peak", "VC871 *") && o->hasKey("select2", "OW69B *") && !o->hasKey("lamp", "VC915 *")
               && !o->hasKey("peak", "OW65B *") && o->hasKey("select2", "CMS101 *"),
             "keys per model: PEAK on the OW67/69 family, no light on the VC915, Hz/duty on the CMS");
      // DC V 1.0054, sub Hz 2.91 (dp 2), REL and AUTO
      const QByteArray rel = QByteArray::fromHex("2410f0462700a201f0230100060000");
      o->setModel("OW67B *");
      const auto own = o->decode(rel, 0);
      ocheck(own && own->main().val == "1.0054" && (own->main().states & SampleFlag::Relative)
               && own->channels.value(1).unit == "Hz" && own->channels.value(1).val == "2.91",
             "OW67B under REL: the sub-display its own function");
      o->setModel("VC871 *");
      const auto follows = o->decode(rel, 0);
      ocheck(follows && follows->channels.value(1).special == "DC" && follows->channels.value(1).unit == "V"
               && follows->channels.value(1).val == "2.91" && !follows->channels.value(1).name.isEmpty(),
             "VC871 under REL: the sub-display takes the main function, named");
      // the CMS clamps: the live reading stays the main one, the sub-display
      // is named by the key; MIN's bit on the MAX frame, none was captured
      for (const char *model : { "CMS101 *", "CMS061", "UT217B *", "UT217A" })
      {
        o->setModel(model);
        const auto subOf = [&](const char *hex) { return o->decode(QByteArray::fromHex(hex), 0).value_or(DmmDecoder::DmmResponse()).channels.value(1); };
        const auto ref = subOf("1b10f00000001b10f0d20400020000");
        const auto max = subOf("1b10f0a600001b10f0c60000200000");
        const auto min = subOf("1b10f0a600001b10f0c60000100000");
        ocheck(ref.name == "Reference" && ref.val == "1.234" && max.name == "Max" && max.val == "0.198" && min.name == "Min",
               "CMS under REL, MAX and MIN: the sub-display named");
        ocheck(subOf("a211f08413006410f0150400040000").name.isEmpty() && subOf("2410f0462700a201f0230100060000").name.isEmpty(),
               "CMS: a sub-display of another function keeps no name");
      }
      o->setModel("OW67B *");
      const auto other = o->decode(QByteArray::fromHex("1b10f0a600001b10f0c60000200000"), 0);
      ocheck(other && other->channels.value(1).name.isEmpty(), "OW67B under MAX: not named, unknown what it shows");
      o->setModel(QString());
      const QByteArray frame = QByteArray::fromHex("2400f0462780a109f0462780050000");   // DC -1.0054 V, HOLD
      QByteArray filler = frame;
      filler[14] = char(0xFF);
      QByteArray scope = frame;
      scope[14] = 0x04;
      ocheck(!o->decode(filler, 0) && !o->decode(scope, 0), "a frame ending in FF and the scope's: no reading");
      const QByteArray stream = frame + frame.mid(6) + frame + frame;
      char fifo[FIFO_LENGTH] = {};
      size_t length = 0;
      int values = 0;
      for (char c : stream)
      {
        fifo[length] = c;
        if (o->checkFormat(fifo, length))
        {
          const auto r = o->decode(QByteArray(fifo + length - 14, 15), 0);
          values += r && r->main().val == "-1.0054" && r->hold ? 1 : 0;
          length = 0;
        }
        else
          ++length;
      }
      ocheck(values == 3, "six lost bytes: the frames after them still read");
    }

    // the UT181A (dmm-tools UT181 spec §3, §4): commands framed and summed,
    // SET_MONITOR while no measurement came, the replies skipped, frames of
    // any length found after garbage, the keys by the last mode
    {
      const FrameFormat::DataFormat ut = FrameFormat::UniTUT181A;
      auto u = DmmDecoder::getInstance(ut);
      auto ucheck = [&](bool ok, const char *what)
      {
        if (!ok)
        {
          qWarning() << "UT181A:" << what;
          ++problems;
        }
      };
      ucheck(u->pollRequest() == QByteArray::fromHex("abcd040005010a00"), "SET_MONITOR 1 before the first measurement");
      expect(ut, "hold", "abcd0400125a7000");
      expect(ut, "auto", "abcd04000200 0600");
      expect(ut, "minmax_off", "abcd040004000800");
      ucheck(!u->decode(QByteArray::fromHex("abcd0500014f4ba000"), 0), "the OK reply: no reading");
      // V DC 0.0001 V (PR #8), behind three bytes of garbage, byte by byte
      const QByteArray vdc = QByteArray::fromHex("abcd2100020801113101af73d1384056444300000000"
                                                 "0060a223bc56444300000000007506");
      const QByteArray stream = QByteArray::fromHex("123456") + vdc + vdc;
      char fifo[FIFO_LENGTH] = {};
      size_t length = 0;
      int values = 0;
      for (char c : stream)
      {
        fifo[length] = c;
        if (u->checkFormat(fifo, length))
        {
          const auto r = u->decode(QByteArray(fifo, int(length) + 1), 0);
          values += r && r->main().val == "0.0001" && r->main().special == "DC" ? 1 : 0;
          length = 0;
        }
        else
          ++length;
      }
      ucheck(values == 2, "frames of any length found, garbage before them dropped");
      ucheck(u->pollRequest().isEmpty(), "no SET_MONITOR while measurements come");
      // REL: the mode word's last nibble, 0x3111 -> 0x3112; MAX/MIN on
      ucheck(u->keyRequest("rel") == DecoderUT181A::command(0x01, QByteArray::fromHex("1231")), "REL: SET_MODE 0x3112");
      ucheck(u->keyRequest("minmax") == DecoderUT181A::command(0x04, QByteArray::fromHex("01")), "MAX/MIN on");
    }

    // the UT171 (dmm-tools UT171 spec §4): the UT181A's framing, connect while
    // no measurement came; the keys as UNI-T's software sends them, RANGE and
    // REL from the reading shown
    {
      auto u = DmmDecoder::getInstance(FrameFormat::UniTUT171);
      int bad = 0;
      auto ucheck = [&](bool ok, const char *what)
      {
        if (!ok)
        {
          qWarning() << "UT171:" << what;
          ++bad;
        }
      };
      // a measurement: 02, status A, status B, mode, range, float, decimals/state, unit
      auto measurement = [](quint8 a, quint8 b, quint8 mode, quint8 range, float v)
      {
        QByteArray p = QByteArray::fromHex("02") + char(a) + char(b) + char(mode) + char(range);
        p.append(reinterpret_cast<const char *>(&v), 4).append(char(0x40)).append(char(0x00));
        QByteArray f = QByteArray::fromHex("abcd") + char((p.size() + 2) & 0xFF) + char(0);
        f += p;
        quint16 sum = 0;
        for (int i = 2; i < f.size(); ++i)
          sum = quint16(sum + quint8(f[i]));
        return f + char(sum & 0xFF) + char(sum >> 8);
      };
      auto cmd = [](const char *hex) { return DecoderUT181A::command(quint8(QByteArray::fromHex(hex)[0]),
                                                                     QByteArray::fromHex(hex).mid(1)); };
      ucheck(u->pollRequest() == QByteArray::fromHex("abcd04000a010f00"), "connect before the first measurement");
      ucheck(u->keyRequest("range").isEmpty() && u->keyRequest("rel").isEmpty(), "RANGE and REL need a reading");
      ucheck(u->keyRequest("hold") == QByteArray::fromHex("abcd0400075a6500"), "HOLD 07 5A as the software's frame");
      ucheck(u->keyRequest("auto") == cmd("0200") && u->keyRequest("select2") == cmd("035a")
               && u->keyRequest("minmax") == cmd("0501") && u->keyRequest("minmax_off") == cmd("0500")
               && u->keyRequest("peak") == cmd("0601") && u->keyRequest("peak_off") == cmd("0600"),
             "AUTO, Hz%, MAX/MIN and Peak");
      // V DC, manual range 2 of 4: RANGE to row 3, REL with the float shown
      const float v = 1.2345f;
      ucheck(u->decode(measurement(0x00, 0x00, 0x02, 2, v), 0).has_value(), "V DC reads");
      ucheck(u->pollRequest().isEmpty(), "no connect while measurements come");
      ucheck(u->keyRequest("range") == cmd("0203"), "RANGE in manual: the next row");
      const QByteArray shown(reinterpret_cast<const char *>(&v), 4);
      ucheck(u->keyRequest("rel") == DecoderUT181A::command(0x04, QByteArray(1, '\x01') + shown),
             "REL: 04 01 with the float shown");
      u->decode(measurement(0x00, 0x00, 0x02, 4, v), 0);
      ucheck(u->keyRequest("range") == cmd("0201"), "RANGE after the last row: the first");
      u->decode(measurement(0x00, 0x01, 0x02, 2, v), 0);
      ucheck(u->keyRequest("range") == cmd("0202"), "RANGE in auto: manual on the row shown");
      u->decode(measurement(0x10, 0x01, 0x02, 2, 0.0f), 0);
      ucheck(u->keyRequest("rel") == cmd("0400"), "REL while REL is on: leave it");
      u->decode(measurement(0x00, 0x01, 0x0D, 0, 0.5f), 0);
      ucheck(u->keyRequest("range").isEmpty(), "no RANGE on the diode, which has no rows");
      ucheck(u->hasKey("hold", "UT171A *") && !u->hasKey("lamp", "UT171C *"), "the software's keys only");
      problems += bad;
    }

    // the EEVblog 121GW (dmm-tools 121GW spec §11.1): F4 and the code twice
    // as ASCII hex; never the long 1ms PEAK, which switches Bluetooth off
    {
      const FrameFormat::DataFormat gw = FrameFormat::Eevblog121GW;
      expect(gw, "range", "f430313031");
      expect(gw, "minmax_off", "f438363836");
      expect(gw, "lamp", "f438353835");
      expect(gw, "peak_off", "f430343034");
    }

    // the Brymen BM78xBT login (dmm-tools BM78xBT spec §10 example 3): the
    // address least significant octet first, password 0000, CRC low first
    if (DecoderBM78xBT::login("11:22:33:44:55:66")
          != QByteArray::fromHex("ff0120010166554433221151010100000000000000000000000000004543ff03")
        || DecoderBM78xBT::login("{0000-uuid}").mid(5, 6) != QByteArray(6, '\0'))
    {
      qWarning() << "BM78xBT: login 0x0151 as the spec's example, zeros without an address";
      ++problems;
    }

    // the Voltcraft VC-880/890 (dmm-tools vc880 spec §5, vc890 spec): keys
    // AB CD 03 <cmd> <BE sum>; the VC-880 streams, the VC-890 is polled with
    // 5E after a result frame FF 00, which also goes before its keys
    {
      const FrameFormat::DataFormat vc880 = FrameFormat::VoltcraftVC880, vc890 = FrameFormat::VoltcraftVC890;
      const char *ack = "abcd04ff00027b";
      expect(vc880, "hold", "abcd034a01c5");
      expect(vc880, "minmax_off", "abcd034301be");
      expect(vc890, "hold", "abcd04ff00027babcd034a01c5");
      if (!DmmDecoder::getInstance(vc880)->pollRequest().isEmpty()
          || DmmDecoder::getInstance(vc890)->pollRequest() != QByteArray::fromHex(ack) + QByteArray::fromHex("abcd035e01d9"))
      {
        qWarning() << "VC-880 streams, the VC-890 is polled after FF 00";
        ++problems;
      }
    }

    // no checksum: a function or range byte the decoder does not know is a
    // damaged frame, its digits are no reading and no 0
    {
      struct Frames { FrameFormat::DataFormat format; const char *good; QList<const char *> damaged; };
      const QList<Frames> list = {
        { FrameFormat::VC940Continuous, "313233343a313130310d0a",
          { "313233343a313e30310d0a", "313233343a303430310d0a" } },
        { FrameFormat::CyrustekES51922, "3030303030303b3030303a300d0a",
          { "3030303030303e3030303a300d0a", "3730303030303b3030303a300d0a" } },
        { FrameFormat::CyrustekES51962, "30303035383b30303a0d0a",
          { "30303035383730303a0d0a", "37303035383b30303a0d0a", "37303035383330303a0d0a" } },
        { FrameFormat::CyrustekES51986, "30303030303b38303a0d0a",
          { "30303030303738303a0d0a", "37303030303b38303a0d0a" } },
      };
      for (const Frames &f : list)
      {
        auto d = DmmDecoder::getInstance(f.format);
        const auto good = d->decode(QByteArray::fromHex(f.good), 0);
        bool ok = good && !good->main().noValue;
        for (const char *frame : f.damaged)
        {
          const auto r = d->decode(QByteArray::fromHex(frame), 0);
          ok = ok && r && r->main().noValue;
        }
        if (!ok)
        {
          qWarning() << "unknown function or range byte is no value:" << f.good;
          ++problems;
        }
      }
    }

    // the HoldPeak HP-570C-APP: the FS9721 frame in two notifications of 7
    // bytes. A lost first half must not glue the second half of the frame
    // before to the next one; the ring wraps as the reader's does.
    {
      auto hp = DmmDecoder::getInstance(FrameFormat::VC820BLE);
      const QByteArray volts = QByteArray::fromHex("1a253b415f677d8b9ea0b0c0d4e0");   // AC 230.5 V
      const QByteArray amps = QByteArray::fromHex("1a2035455b6b7e879da0b0c0d8e0");    // AC 12.50 A
      QByteArray stream;
      for (int i = 0; i < 10; ++i)
        stream += volts;
      stream += amps.mid(7) + volts;   // the first half of the amps lost
      char fifo[FIFO_LENGTH] = {};
      size_t length = 0;
      QStringList got;
      for (char c : stream)
      {
        fifo[length] = c;
        if (hp->checkFormat(fifo, length))
        {
          QByteArray frame(14, 0);
          for (int k = 0; k < 14; ++k)
            frame[k] = fifo[(length + FIFO_LENGTH - 13 + k) % FIFO_LENGTH];
          const auto r = hp->decode(frame, 0);
          got += r ? r->main().val.trimmed() + r->main().unit : QString("-");
        }
        length = (length + 1) % FIFO_LENGTH;
      }
      if (got != QStringList(11, "230.5V"))
      {
        qWarning() << "HP-570C-APP halves:" << got;
        ++problems;
      }
    }

    // the SCPI terminal through a Keysight U12xx: *IDN? is no number, its
    // answer ends a frame all the same; a turn of the switch does not
    {
      auto keysight = DmmDecoder::getInstance(FrameFormat::KeysightU12xx);
      auto *scpi = qobject_cast<DecoderScpi *>(keysight.get());
      QByteArray told;
      QObject::connect(scpi, &DecoderScpi::terminalAnswer, [&told](quint64 tag, const QByteArray &answer) { if (tag == 7) told = answer; });
      scpi->queueTerminal("*IDN?", 7);
      const QByteArray idn = "Keysight Technologies,U1242C,MY1,1.00\r\n";
      const bool asked = keysight->pollRequest().startsWith("*IDN?");
      const bool turned = keysight->checkFormat("*3\r\n", 3);
      const bool frame = keysight->checkFormat(idn.constData(), idn.size() - 1);
      const bool reading = keysight->decode(idn, 0).has_value();
      keysight->pollRequest();
      if (!asked || turned || !frame || reading || told != idn.trimmed() || keysight->checkFormat(idn.constData(), idn.size() - 1))
      {
        qWarning() << "KeysightU12xx: the terminal's *IDN? got" << told;
        ++problems;
      }
    }
    // the Keysight U12xx polling loop as it runs: a request each tick, the
    // meter's answer through the ring buffer the way FrameReader reads a
    // variable-length frame, the frame into decode(). The CONF? answer is no
    // frame of its own, so CONF? must be followed by FETC?; a turn of the
    // rotary switch ("*3") hides values until CONF? says the new function.
    {
      auto keysight = DmmDecoder::getInstance(FrameFormat::KeysightU12xx);
      const QByteArray confV("\"VOLT:DC +6.000000E+00,+1.000000E-04\"\r\n");
      const QByteArray confR("\"RES +6.000000E+02,+1.000000E-01\"\r\n");
      QByteArray conf = confV;
      QByteArray value("+1.20000000E+00\r\n");
      char fifo[FIFO_LENGTH];
      size_t length = 0;
      int volts = 0, ohms = 0, wrong = 0;
      for (int tick = 0; tick < 24; ++tick)
      {
        QByteArray answer;
        if (tick == 12)
        {
          answer = "*3\r\n";   // unasked, before the answer to this tick's request
          conf = confR;
          value = "+1.00000000E+02\r\n";
        }
        const QByteArray request = keysight->pollRequest();
        if (request == "CONF?\n\r\n")
          answer += conf;
        else if (request == "FETC?\n\r\n")
          answer += value;
        else
          ++wrong;
        for (char c : answer)
        {
          fifo[length] = c;
          if (keysight->checkFormat(fifo, length))
          {
            const auto r = keysight->decode(QByteArray(fifo, int(length) + 1), 0);
            if (r && r->main().unit == "V" && tick < 12)
              ++volts;
            else if (r && r->main().unit == "Ohm" && tick > 12)
              ++ohms;
            else if (r)
              ++wrong;
            length = 0;
          }
          else
            length = (length + 1) % FIFO_LENGTH;
        }
      }
      // 12 ticks each: one CONF? (the first poll, the next only on the
      // 50th), the rest values; the tick of the switch shows nothing
      if (volts != 11 || ohms < 9 || wrong != 0)
      {
        qWarning() << "KeysightU12xx: polling loop gave" << volts << "V," << ohms << "Ohm," << wrong << "wrong";
        ++problems;
      }
    }

    // the states the keys switch come back in the frame: flags A MAX, MIN,
    // HOLD, REL; flags C peak - into the reading's flags
    auto frame = [](unsigned char a, unsigned char c)
    {
      QByteArray f = QByteArray::fromHex("abcd10003020203237342e370000");
      f.append(char(a)).append(char(0)).append(char(0x08 | c));
      unsigned sum = 0;
      for (char ch : std::as_const(f))
        sum += static_cast<unsigned char>(ch);
      return f.append(char(sum >> 8)).append(char(sum & 0xFF));
    };
    auto flagsOf = [&](const QByteArray &f) -> quint32
    {
      auto decoder = DmmDecoder::getInstance(ut60bt);
      const auto r = decoder->decode(f, 0);
      if (!r)
        return 0xFFFFFFFF;
      ReadingAdapter adapter;
      return adapter.adapt(*r, 0).first().sample.flags;
    };
    const quint32 states = SampleFlag::Max | SampleFlag::Min | SampleFlag::Relative | SampleFlag::Peak;
    const quint32 none = flagsOf(frame(0, 0));
    const quint32 all = flagsOf(frame(0x0F, 0x06));
    if (none == 0xFFFFFFFF || (none & states) || (none & SampleFlag::Hold))
    {
      qWarning() << "a frame without flags gives states" << Qt::hex << none;
      ++problems;
    }
    if ((all & states) != states || !(all & SampleFlag::Hold))
    {
      qWarning() << "MAX, MIN, HOLD, REL and peak give" << Qt::hex << all;
      ++problems;
    }
    if ((flagsOf(frame(0x08, 0)) & states) != SampleFlag::Max || (flagsOf(frame(0x01, 0)) & states) != SampleFlag::Relative
        || (flagsOf(frame(0, 0x02)) & states) != (SampleFlag::Peak | SampleFlag::Min)
        || (flagsOf(frame(0, 0x04)) & states) != (SampleFlag::Peak | SampleFlag::Max))
    {
      qWarning() << "MAX, REL, peak min or peak max alone not told apart (peak min/max light MIN/MAX too)";
      ++problems;
    }
    // they are states of the value: V AC stays the same port
    if ((none & SampleFlag::Defining) != (all & SampleFlag::Defining))
    {
      qWarning() << "the states change the port";
      ++problems;
    }
    // iENV: a display without a number is no reading (R11-06), "OL" an
    // overload; not in any capture yet, so synthetic frames
    auto ienv = [](const char *display, char status = 0, char unit = 0x3b, char func = 0x3a)
    {
      QByteArray f = QByteArray::fromHex("aabb1001");
      f.append(func).append(display, 9).append(unit).append(char(0x30)).append(status);
      unsigned sum = 0;
      for (char ch : std::as_const(f))
        sum += static_cast<unsigned char>(ch);
      return f.append(char(sum >> 8)).append(char(sum & 0xFF));
    };
    {
      auto decoder = DmmDecoder::getInstance(FrameFormat::UniTiENV);
      const auto lux = decoder->decode(ienv("   158LUX"), 0);
      if (!lux || lux->main().dval != 158 || lux->main().unit != "lx")
      {
        qWarning() << "iENV: the synthetic frame of 158 lx does not decode";
        ++problems;
      }
      if (decoder->decode(ienv("  ----LUX"), 0) || decoder->decode(ienv("      LUX"), 0))
      {
        qWarning() << "iENV: dashes or a blank display give a reading";
        ++problems;
      }
      const auto ol = decoder->decode(ienv("   OL LUX"), 0);
      ReadingAdapter adapter;
      if (!ol || adapter.adapt(*ol, 0).first().sample.quality != Quality::Overload)
      {
        qWarning() << "iENV: OL is no overload";
        ++problems;
      }
      // the status byte's MAX, MIN and AVG reach the reading's flags (the
      // display and the keys light them)
      auto ienvFlags = [&](char status) -> quint32
      {
        const auto r = decoder->decode(ienv("   158LUX", status), 0);
        ReadingAdapter adapter;
        return r ? adapter.adapt(*r, 0).first().sample.flags : 0xFFFFFFFF;
      };
      const quint32 modes = SampleFlag::Max | SampleFlag::Min | SampleFlag::Avg;
      if ((ienvFlags(0x08) & modes) != SampleFlag::Max || (ienvFlags(0x04) & modes) != SampleFlag::Min
          || (ienvFlags(0x02) & modes) != SampleFlag::Avg || (ienvFlags(0) & modes))
      {
        qWarning() << "iENV: MAX, MIN or AVG of the status byte not in the reading";
        ++problems;
      }
      // the display is in the base unit, converted to the unit shown: lx to fc,
      // °C to °F (tried on a UT333BT: its °F key changes only the unit id)
      const auto fc = decoder->decode(ienv("  1234LUX", 0, 0x3c), 0);
      if (!fc || fc->main().unit != "fc" || fc->main().val != "114.6" || std::fabs(fc->main().dval - 1234 / 10.7639104) > 1e-9)
      {
        qWarning() << "iENV: 1234 lx shown in fc gives" << (fc ? fc->main().val + " " + fc->main().unit : QString("nothing"));
        ++problems;
      }
      // captured from a UT363BT set to km/h: the frame has m/s
      const auto wind = decoder->decode(QByteArray::fromHex("aabb1001372020322e31304d2f533530800462"), 0);
      if (!wind || wind->main().unit != "km/h" || std::fabs(wind->main().dval - 7.56) > 1e-9)
      {
        qWarning() << "iENV: 2.10 m/s shown in km/h gives" << (wind ? wind->main().val + " " + wind->main().unit : QString("nothing"));
        ++problems;
      }
      {
        auto hum = DmmDecoder::getInstance(FrameFormat::UniTiENV);
        hum->decode(ienv("  45.2 RH", 0, 0x32, 0x34), 0);
        // the frame reader counts the frames of a two-value meter (id 1 for
        // every other one): each is the main value all the same
        const auto t = hum->decode(ienv("  23.4  C", 0, 0x31, 0x30), 1);
        const auto h = hum->decode(ienv("  45.3 RH", 0, 0x32, 0x34), 1);
        if (!t || t->main().id != 0 || !h || h->main().id != 0 || second(*h).id != 1)
        {
          qWarning() << "iENV: a frame counted as the second one is not the main value";
          ++problems;
        }
        if (!t || t->main().val != "45.2" || second(*t).unit != "°F" || second(*t).val != "74.1" || std::fabs(second(*t).dval - 74.12) > 1e-9)
        {
          qWarning() << "iENV: 23.4 °C shown in °F gives" << (t ? second(*t).val + " " + second(*t).unit : QString("nothing"));
          ++problems;
        }
        // the decimals follow the meter's, not its number of digits
        const struct { const char *shown; const char *f; } temps[] = {
          { "   9.9  C", "49.8" }, { "  10.0  C", "50.0" }, { "   0.0  C", "32.0" }, { "  37.8  C", "100.0" },
        };
        for (const auto &c : temps)
        {
          const auto r = hum->decode(ienv(c.shown, 0, 0x31, 0x30), 1);
          if (!r || second(*r).val != c.f)
          {
            qWarning() << "iENV:" << c.shown << "in °F gives" << (r ? second(*r).val : QString("nothing")) << "not" << c.f;
            ++problems;
          }
        }
      }
      decoder->decode(ienv("   158LUX"), 0);   // back to lx
      // the unit key steps from the unit the last frame told: lx -> fc
      if (decoder->keyRequest("unit") != DecoderUniTiENV::commandFrame(0x3C))
      {
        qWarning() << "iENV: UNIT after a lux frame does not select fc";
        ++problems;
      }
      // the keypads of UNI-T's app per meter
      struct Pad { const char *model; const char *has; const char *lacks; };
      const Pad pads[] = {
        { "UT333BT", "hold max min unit2", "avg unit weighting" },
        { "UT353BT", "hold max min weighting", "avg unit unit2" },
        { "UT363BT", "hold max avg unit", "min unit2 weighting" },
        { "UT383BT", "hold max min unit", "avg unit2 weighting" },
      };
      for (const Pad &pad : pads)
      {
        for (const QString &k : QString(pad.has).split(' '))
          if (!decoder->hasKey(k, pad.model))
          {
            qWarning() << "iENV:" << pad.model << "lacks the key" << k;
            ++problems;
          }
        for (const QString &k : QString(pad.lacks).split(' '))
          if (decoder->hasKey(k, pad.model))
          {
            qWarning() << "iENV:" << pad.model << "has the key" << k;
            ++problems;
          }
      }
    }
    if (problems == 0)
      qInfo() << "Meter keys and their states consistent.";
    return problems == 0 ? 0 : 1;
  }

  if (argc == 2 && QString::fromLocal8Bit(argv[1]) == "--types")
  {
    // every model has a kind (a protocol without one is a compiler warning
    // in DeviceType::ofProtocol()), every model listed by name exists, ids
    // and names are there
    int problems = 0;
    QSet<QString> registered;
    QMap<QString, int> count;
    for (const DmmDecoder::DMMInfo &m : DmmDecoder::getDeviceConfigurations())
    {
      QString model = m.model;
      if (model.endsWith(" *"))
        model.chop(2);
      // a model registered twice shows twice in the model list (a test that
      // registered QtDMM's own meters again, when all of src/ is linked)
      if (registered.contains(m.vendor + '\n' + model.trimmed()))
      {
        qWarning() << "model registered twice:" << m.vendor << m.model;
        ++problems;
      }
      registered.insert(m.vendor + '\n' + model.trimmed());
      ++count[DeviceType::id(DeviceType::of(m))];
    }
    for (const auto &[vendor, model] : DeviceType::exceptions())
      if (!registered.contains(vendor + '\n' + model))
      {
        qWarning() << "device type listed for a model that does not exist:" << vendor << model;
        ++problems;
      }
    QSet<QString> ids;
    for (int t = DeviceType::HandheldDmm; t <= DeviceType::Generic; ++t)
    {
      const auto type = static_cast<DeviceType::Type>(t);
      if (DeviceType::displayName(type).isEmpty() || ids.contains(DeviceType::id(type)))
      {
        qWarning() << "device type without name or with an id twice:" << DeviceType::id(type);
        ++problems;
      }
      ids.insert(DeviceType::id(type));
    }
    qInfo() << "models per type:" << count;
    return problems == 0 ? 0 : 1;
  }

  if (argc == 2 && QString::fromLocal8Bit(argv[1]) == "--table")
  {
    // the protocol table: one row per enum value, names round-trip, every
    // factory delivers a decoder of its own type
    int problems = 0;
    for (int i = 0; i < FrameFormat::EndOfList; ++i)
    {
      const auto df = static_cast<FrameFormat::DataFormat>(i);
      const ProtocolInfo *p = protocolInfo(df);
      if (!p)
      {
        qWarning() << "no protocol table row for enum value" << i;
        ++problems;
        continue;
      }
      if (FrameFormat::fromString(FrameFormat::toString(df)) != df || FrameFormat::toString(df) != QLatin1String(p->name))
      {
        qWarning() << "name does not round-trip for" << p->name;
        ++problems;
      }
      auto decoder = DmmDecoder::getInstance(df);
      if (!decoder || decoder->getType() != df)
      {
        qWarning() << "factory gives no decoder of type" << p->name;
        ++problems;
      }
    }
    if (protocols().size() != size_t(FrameFormat::EndOfList))
    {
      qWarning() << "table has" << protocols().size() << "rows for" << int(FrameFormat::EndOfList) << "enum values";
      ++problems;
    }
    if (FrameFormat::fromString("NoSuchProtocol") != FrameFormat::Invalid || DmmDecoder::getInstance(FrameFormat::Invalid))
    {
      qWarning() << "unknown names must give Invalid / no decoder";
      ++problems;
    }
    // frames per reading (the frame counter) and values apart: only Metex14
    // meters send a line per value; the others have all values in one frame
    // and say how many with channels
    auto info = [](const QString &name) -> std::optional<DmmDecoder::DMMInfo>
    {
      for (const auto &c : DmmDecoder::getDeviceConfigurations())
        if (DmmDecoder::sameModel(c.name, name))
          return c;
      return std::nullopt;
    };
    const struct { const char *model; int frames; int values; } split[] = {
      { "Metex M-3850D", 4, 4 }, { "APPA 506B *", 1, 2 }, { "Voltcraft VC 870", 1, 2 },
      { "TFA Dostmann AIRCO2NTROL Coach", 1, 3 }, { "Victron SmartShunt", 1, 7 }, { "Uni-Trend UT61E", 1, 1 },
      { "Benetech GM1020 *", 1, 2 }, { "Tenma 72-1016", 1, 1 },
    };
    for (const auto &c : split)
    {
      const auto i = info(c.model);
      if (!i || i->framesPerReading != c.frames || i->valueCount() != c.values)
      {
        qWarning() << c.model << "has" << (i ? i->framesPerReading : -1) << "frames per reading and"
                   << (i ? i->valueCount() : -1) << "values, expected" << c.frames << c.values;
        ++problems;
      }
    }
    for (const auto &c : DmmDecoder::getDeviceConfigurations())
      if (c.framesPerReading < 1 || c.framesPerReading > kMaxValues || c.valueCount() < 1 || c.valueCount() > kMaxValues)
      {
        qWarning() << c.name << "has" << c.framesPerReading << "frames per reading and" << c.valueCount() << "values";
        ++problems;
      }
    // a saved model keeps its meter when the "not confirmed" mark goes
    if (!DmmDecoder::sameModel("Brymen BM869s *", "Brymen BM869s")
        || !DmmDecoder::sameModel("Brymen BM869s", "Brymen BM869s *")
        || DmmDecoder::sameModel("Brymen BM869s", "Brymen BM867s"))
    {
      qWarning() << "sameModel() does not ignore the trailing \" *\"";
      ++problems;
    }
    if (problems == 0)
      qInfo() << "Protocol table consistent:" << protocols().size() << "protocols.";
    return problems == 0 ? 0 : 1;
  }

  if (argc != 2)
  {
    qCritical() << "Usage: test_decoder <jsonfile> | --table";
    return 1;
  }

  QString jsonFile = QString::fromLocal8Bit(argv[1]);
  QFile file(jsonFile);
  if (!file.open(QIODevice::ReadOnly))
  {
    qCritical() << "Failed to open file:" << jsonFile;
    return 2;
  }

  QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  QJsonObject root = doc.object();
  QString decoderName = root["decoder"].toString();
  QJsonArray tests = root["tests"].toArray();

  auto decoder = DmmDecoder::getInstance(decoderName);
  if (!decoder)
  {
    qCritical() << "Unknown decoder:" << decoderName;
    return 3;
  }

  int failed = 0;

  for (int i = 0; i < tests.size(); ++i)
  {
    QJsonObject test = tests[i].toObject();
    QString hexString = test["hex"].toString();
    QJsonObject expected = test["expected"].toObject();
    QByteArray frame = parseHexStringToByteArray(hexString);

    auto fail = [&](const QString & what)
    {
      qWarning() << "Test case" << i << "failed:" << what;
      failed++;
    };

    // simulate reading from port. The ring holds stale bytes of earlier
    // frames, as the reader's does: a checkFormat() that looks back before
    // the start of the current frame must not see a frame start there
    char fifo[FIFO_LENGTH];
    for (int k = 0; k < FIFO_LENGTH; ++k)
      fifo[k] = frame.isEmpty() ? 0 : frame[k % frame.size()];
    char buffer[FIFO_LENGTH];
    const size_t packetLength = decoder->getPacketLength();
    size_t bytesToRead = packetLength;
    size_t length = 0;
    bool frameValid = false;

    for (size_t n = 0; n < 5 && !frameValid; n++)
    {
      for (qsizetype idx = 0; idx < frame.size(); idx++)
      {
        fifo[length] = frame[idx];
        if (decoder->checkFormat(fifo, length))
        {
          // variable-length protocols (packet length 0) take the whole line
          if (packetLength == 0)
            bytesToRead = length + 1;
          length = (length - bytesToRead + 1 + FIFO_LENGTH) % FIFO_LENGTH;

          for (size_t i = 0; i < bytesToRead; ++i)
          {
            buffer[i] = fifo[length];
            length = (length + 1) % FIFO_LENGTH;
          }

          length = 0;

          frameValid = true;

          break;
          //Q_EMIT readEvent( QByteArray(m_buffer,bytesToRead), m_id, m_format );
          //m_id = (m_id + 1) % m_numValues;
        }
        else
          length = (length + 1) % FIFO_LENGTH;
      }
    }

    if (!frameValid)
    {
      fail(QString("[checkFormat] '%1' is not a valid input").arg(hexString));
      continue;
    }

    auto result = decoder->decode(QByteArray(buffer, int(bytesToRead)), 0);

    if (!result)
    {
      fail(QString("[decode] '%1' produced no result").arg(hexString));
      continue;
    }


    auto check = [&](const QString & key, const auto & actual, const QJsonValue & expectedVal)
    {
      using T = std::decay_t<decltype(actual)>;

      if constexpr(std::is_same_v<T, double>)
      {
        if (!qFuzzyCompare(actual + 1, expectedVal.toDouble() + 1))
          fail(QString("%1 mismatch: got %2, expected %3").arg(key).arg(actual).arg(expectedVal.toDouble()));
      }
      else if constexpr(std::is_same_v<T, QString>)
      {
        if (actual != expectedVal.toString())
          fail(QString("%1 mismatch: got '%2', expected '%3'").arg(key).arg(actual).arg(expectedVal.toString()));
      }
      else if constexpr(std::is_same_v<T, bool>)
      {
        if (actual != expectedVal.toBool())
          fail(QString("%1 mismatch: got %2, expected %3").arg(key).arg(actual).arg(expectedVal.toBool()));
      }
      else if constexpr(std::is_same_v<T, int>)
      {
        if (actual != expectedVal.toInt())
          fail(QString("%1 mismatch: got %2, expected %3").arg(key).arg(actual).arg(expectedVal.toInt()));
      }
      else
        qWarning() << "unknown type";
    };

    const DmmDecoder::DmmChannel &main = result->main();
    const DmmDecoder::DmmChannel sub = second(*result);
    qInfo() << hexString << ": " << main.dval << main.val << main.unit << result->range << main.special << result->hold
            << result->showBar << main.id << result->error << sub.dval << sub.val << sub.unit << sub.id;

    if (expected.contains("dval"))    check("dval",    main.dval,         expected["dval"]);
    if (expected.contains("val"))     check("val",     main.val,          expected["val"]);
    if (expected.contains("unit"))    check("unit",    main.unit,         expected["unit"]);
    if (expected.contains("range"))   check("range",   result->range,     expected["range"]);
    if (expected.contains("special")) check("special", main.special,      expected["special"]);
    if (expected.contains("hold"))    check("hold",    result->hold,      expected["hold"]);
    if (expected.contains("showBar")) check("showBar", result->showBar,   expected["showBar"]);
    if (expected.contains("id"))      check("id",      main.id,           expected["id"]);
    if (expected.contains("error"))   check("error",   result->error,     expected["error"]);
    if (expected.contains("noValue")) check("noValue", main.noValue,      expected["noValue"]);
    if (expected.contains("fault"))   check("fault",   main.fault,        expected["fault"]);
    if (expected.contains("lowBat"))  check("lowBat",  result->lowBat,    expected["lowBat"]);
    if (expected.contains("battery"))
    {
      static const char *const names[] = { "unknown", "low", "mid", "full" };
      check("battery", QString::fromLatin1(names[int(result->battery)]), expected["battery"]);
    }
    if (expected.contains("relative")) check("relative", bool(main.states & SampleFlag::Relative), expected["relative"]);
    if (expected.contains("max"))     check("max",     bool(main.states & SampleFlag::Max), expected["max"]);
    if (expected.contains("min"))     check("min",     bool(main.states & SampleFlag::Min), expected["min"]);
    if (expected.contains("avg"))     check("avg",     bool(main.states & SampleFlag::Avg), expected["avg"]);
    if (expected.contains("dval2"))   check("dval2",   sub.dval,          expected["dval2"]);
    if (expected.contains("val2"))    check("val2",    sub.val,           expected["val2"]);
    if (expected.contains("unit2"))   check("unit2",   sub.unit,          expected["unit2"]);
    if (expected.contains("id2"))     check("id2",     sub.id,            expected["id2"]);
    if (expected.contains("val3"))    check("val3",    result->channels.value(2).val,  expected["val3"]);
    if (expected.contains("unit3"))   check("unit3",   result->channels.value(2).unit, expected["unit3"]);

    // the golden part (kern_spezifikation §11.2): the port each value lands
    // on behind ReadingAdapter
    if (expected.contains("port") || expected.contains("port2"))
    {
      ReadingAdapter adapter(decoder->getType());
      const QList<PortSample> samples = adapter.adapt(*result, 0);
      if (expected.contains("port"))
        check("port", samples.value(0).port.toString(), expected["port"]);
      if (expected.contains("port2"))
        check("port2", samples.size() > 1 ? samples[1].port.toString() : QString(), expected["port2"]);
    }
  }

  // Frame alignment invariant: feeding N readings' worth of frames through the
  // same ring buffer FrameReader uses must yield exactly N detections. The
  // per-case loop above retries the same frame up to 5 times, so it cannot tell
  // a correct guard from one that silently drops readings.
  //
  // Some meters transmit every telegram more than once (the UT803 and UT70B send
  // each one twice - see docs/protocols/sources/UT803.log and UT70B.log), and their
  // decoders deliberately match only the last copy so one measurement yields one
  // reading. Such fixtures declare "framesPerReading" so this check expects the
  // deduplication instead of flagging it.
  if (!tests.isEmpty())
  {
    const QByteArray frame = parseHexStringToByteArray(tests[0].toObject()["hex"].toString());
    const size_t bytesToRead = decoder->getPacketLength();
    const int framesPerReading = root.contains("framesPerReading") ? root["framesPerReading"].toInt() : 1;
    const int readings = 3;

    char fifo[FIFO_LENGTH];
    memset(fifo, 0, sizeof(fifo));
    size_t length = 0;
    int detected = 0;

    for (int c = 0; c < readings * framesPerReading; ++c)
    {
      for (int idx = 0; idx < frame.size(); ++idx)
      {
        fifo[length] = frame[idx];

        if (decoder->checkFormat(fifo, length))
        {
          ++detected;
          length = 0;
        }
        else
          length = (length + 1) % FIFO_LENGTH;
      }
    }

    if (detected != readings)
    {
      qWarning() << "[frame alignment] fed" << readings * framesPerReading
                 << "frames of the declared packet length" << bytesToRead
                 << "at" << framesPerReading << "frame(s) per reading, expected"
                 << readings << "detections but got" << detected;
      failed++;
    }
  }

  return failed == 0 ? 0 : 1;
}

