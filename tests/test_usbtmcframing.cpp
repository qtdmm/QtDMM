// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later

// The USB-TMC framing without a device: headers, bTag, padding, an answer
// in one read and in several, one without EOM, the late answer of an
// earlier question.

#include <QCoreApplication>

#include "device/transports/usbtmcframing.h"
#include "testutil.h"

namespace
{
using In = UsbTmcFraming::In;

// A DEV_DEP_MSG_IN transfer as an instrument sends it
QByteArray answerTransfer(uint8_t tag, const QByteArray &data, bool eom = true)
{
  QByteArray t(UsbTmcFraming::kHeader, '\0');
  t[0] = 2;
  t[1] = char(tag);
  t[2] = char(uint8_t(~tag));
  const auto n = uint32_t(data.size());
  t[4] = char(n & 0xff);
  t[5] = char((n >> 8) & 0xff);
  t[6] = char((n >> 16) & 0xff);
  t[7] = char((n >> 24) & 0xff);
  t[8] = eom ? 1 : 0;
  t += data;
  while (t.size() % 4)
    t += '\0';
  return t;
}
}   // namespace

int main(int argc, char *argv[])
{
  QCoreApplication app(argc, argv);

  // a question: header, data, padding to 4
  {
    UsbTmcFraming f;
    const QByteArray m = f.message("*IDN?\n");
    check(m.size() == 12 + 8, "*IDN?\\n: 12 bytes header, 6 data padded to 8");
    check(uint8_t(m[0]) == 1 && uint8_t(m[1]) == 1 && uint8_t(m[2]) == 0xfe && m[3] == 0,
          "DEV_DEP_MSG_OUT, bTag 1 and its complement");
    check(uint8_t(m[4]) == 6 && m[5] == 0 && m[6] == 0 && m[7] == 0, "TransferSize 6, little-endian");
    check(uint8_t(m[8]) == 1, "EOM set");
    check(m.mid(12, 6) == "*IDN?\n" && m.mid(18) == QByteArray(2, '\0'), "the data, then zeros");
    check(f.message("ABCD").size() == 16, "4 data bytes need no padding");

    const QByteArray r = f.request(1024);
    check(r.size() == 12 && uint8_t(r[0]) == 2 && uint8_t(r[1]) == 3, "REQUEST_DEV_DEP_MSG_IN with the next bTag");
    check(uint8_t(r[4]) == 0x00 && uint8_t(r[5]) == 0x04 && uint8_t(r[8]) == 0, "at most 1024 bytes, no TermChar");
  }

  // bTag: 1..255, never 0
  {
    UsbTmcFraming f;
    for (int i = 0; i < 255; ++i)
      f.message("x");
    check(f.tag() == 255, "255 headers: bTag 255");
    f.message("x");
    check(f.tag() == 1, "after 255 comes 1, not 0");
  }

  // an answer in one read, the padding left out
  {
    UsbTmcFraming f;
    f.message("*IDN?\n");
    f.request(4096);
    const In in = f.take(answerTransfer(f.tag(), "OWON,SDS215S,24400169,V2.2.0->\n"));
    check(in == In::Done && f.answer() == "OWON,SDS215S,24400169,V2.2.0->\n", "the SDS215S's *IDN? in one read");
  }

  // in several reads (64-byte packets of the SDS215S)
  {
    UsbTmcFraming f;
    f.request(4096);
    const QByteArray data(150, 'a');
    const QByteArray t = answerTransfer(f.tag(), data);
    check(f.take(t.first(64)) == In::Incomplete, "64 of 164 bytes: read again");
    check(f.take(t.sliced(64, 64)) == In::Incomplete, "128 of 164 bytes: read again");
    check(f.take(t.sliced(128)) == In::Done && f.answer() == data, "the rest: whole, without the padding");
  }

  // without EOM: request again, the answer goes on
  {
    UsbTmcFraming f;
    f.request(4);
    check(f.take(answerTransfer(f.tag(), "1.12", false)) == In::More, "no EOM: there is more");
    f.request(4096);
    check(f.take(answerTransfer(f.tag(), "0V->\n")) == In::Done && f.answer() == "1.120V->\n",
          "the second transfer continues the answer");
    f.request(4096);
    check(f.answer().isEmpty(), "a new request after Done starts a new answer");
  }

  // the late answer of an earlier question has the earlier bTag
  {
    UsbTmcFraming f;
    f.request(4096);
    const uint8_t old = f.tag();
    f.request(4096);
    check(f.take(answerTransfer(old, "F : 2.148kHz->\n")) == In::WrongTag && f.answer().isEmpty(),
          "an answer with the bTag of an earlier request is dropped");
    check(f.take(answerTransfer(f.tag(), "Vpp : 1.120V->\n")) == In::Done && f.answer() == "Vpp : 1.120V->\n",
          "then its own answer is taken");
  }

  // not an answer
  {
    UsbTmcFraming f;
    f.request(4096);
    check(f.take(QByteArray("short")) == In::Bad, "less than a header");
    QByteArray t = answerTransfer(f.tag(), "x");
    t[2] = 0;
    check(f.take(t) == In::Bad, "a bTag without its complement");
    t = answerTransfer(f.tag(), "x");
    t[0] = 1;
    check(f.take(t) == In::Bad, "MsgID not DEV_DEP_MSG_IN");
    f.reset();
    check(f.take(answerTransfer(f.tag(), "x")) == In::WrongTag, "after reset() no request is open");
  }

  if (failed == 0)
    qInfo() << "All USB-TMC framing tests passed.";
  return failed == 0 ? 0 : 1;
}
