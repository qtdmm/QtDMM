// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "service/owonsdsgenerator.h"

#include <algorithm>
#include <cmath>

#include "device/scpi/scpi.h"
#include "device/meterconnection.h"
#include "service/devicelink.h"

namespace
{
// The scope's names of the basic shapes, as it takes them
const char *const kShapeNames[] = { "SINE", "SQUare", "RAMP", "PULSe" };

// What sets value v and asks it back
const char *const kValueCommands[] = { ":FUNC:FREQ", ":FUNC:AMPL", ":FUNC:OFFS", ":FUNC:DTYC", ":FUNC:SYMM" };

// The answer without the scope's "->"
QString answerText(QString answer)
{
  answer = answer.trimmed();
  if (answer.endsWith(QLatin1String("->")))
    answer.chop(2);
  answer = answer.trimmed();
  if (answer.endsWith('%'))   // duty and symmetry: "30.000%"
    answer.chop(1);
  return answer;
}
}   // namespace

OwonSdsGenerator::OwonSdsGenerator(MeterConnection *connection, QObject *parent)
  : FunctionGenerator(parent), m_connection(connection)
{
  channelsChanged();
  connect(connection, &MeterConnection::scpiAnswer, this, &OwonSdsGenerator::gotAnswer);
  new DeviceLink(connection, [this](bool on, bool up) { setConnected(on, up); }, 0, this);
}

FunctionGenerator::ChannelInfo OwonSdsGenerator::channel(int ch) const
{
  Q_UNUSED(ch);
  ChannelInfo info;   // the defaults are the SDS215S's: 25 MHz sine, 5 mVpp to 3 Vpp
  info.name = QStringLiteral("GEN");
  // no pulse key: its duty is clamped without a word (25 % at 2 kHz stays
  // 92 %, at 1 kHz it becomes 0.1 %); a pulse set on the scope shows by name
  info.shapes = { Shape::Sine, Shape::Square, Shape::Ramp };
  return info;
}

void OwonSdsGenerator::send(const QByteArray &command, const QByteArray &query)
{
  if (!m_connection->queueScpiQuery(query, command))
    failRequest(0, tr("Not connected"));
}

void OwonSdsGenerator::sendShape(int ch, Shape shape, const QString &arbitrary)
{
  Q_UNUSED(ch);
  const QByteArray name = shape == Shape::Arbitrary ? arbitrary.toLatin1() : QByteArray(kShapeNames[int(shape)]);
  // ":FUNC <shape>" switches the output on: an output that is off stays
  // off, in the same write (and read back after the shape)
  const bool off = !state(0).output;
  send(":FUNC " + name + (off ? QByteArrayLiteral("\n:CHAN OFF") : QByteArray()), ":FUNC?");
  if (off)
    m_connection->queueScpiQuery(":CHAN?");
}

void OwonSdsGenerator::sendValue(int ch, Value v, double value)
{
  Q_UNUSED(ch);
  // plain numbers: the scope ignores a unit after one
  const int decimals = v == Value::Frequency ? 3 : v == Value::Duty || v == Value::Symmetry ? 1 : 3;
  const QByteArray command = kValueCommands[int(v)];
  send(command + ' ' + QByteArray::number(value, 'f', decimals), command + '?');
}

void OwonSdsGenerator::sendOutput(int ch, bool on)
{
  Q_UNUSED(ch);
  m_offRetries = on ? 0 : kOffRetries;
  send(on ? ":CHAN ON" : ":CHAN OFF", ":CHAN?");
}

void OwonSdsGenerator::sendOff(int ch, bool dropOthers)
{
  Q_UNUSED(ch);
  m_offRetries = kOffRetries;
  // a shape that waits switches the output on: it goes in any case
  Q_UNUSED(dropOthers);
  m_connection->queueScpiOff(":CHAN?", ":CHAN OFF", true);
}

void OwonSdsGenerator::askFor(int ch, quint32 what)
{
  Q_UNUSED(ch);
  if (what & kReadOutput)
    m_connection->queueScpiQuery(":CHAN?");
  if (what & kReadShape)
    m_connection->queueScpiQuery(":FUNC?");
  for (const Value v : { Value::Frequency, Value::Amplitude, Value::Offset })
    if (what & readBit(int(v)))
      m_connection->queueScpiQuery(QByteArray(kValueCommands[int(v)]) + '?');
}

bool OwonSdsGenerator::possible(Value v, double value) const
{
  // a number out of the device's range is the answer to another question
  // that came late (2000000 as the amplitude): not taken
  const ChannelInfo info = channel(0);
  constexpr double kSlack = 1.001;   // the device's rounding
  switch (v)
  {
    case Value::Frequency:
      return value >= info.fMin / kSlack && value <= *std::max_element(info.fMax.cbegin(), info.fMax.cend()) * kSlack;
    case Value::Amplitude:
      return value >= info.ampMin / kSlack && value <= info.ampMax * kSlack;
    case Value::Offset:
      return std::abs(value) <= info.offsetMax * kSlack;
    case Value::Duty:
    case Value::Symmetry:
      return value >= 0 && value <= 100;
  }
  return false;
}

void OwonSdsGenerator::gotAnswer(const QByteArray &query, const QString &answer)
{
  const QString text = answerText(answer);
  if (Scpi::sameCommand(query, ":CHAN?"))
  {
    if (text.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0)
    {
      confirmOutput(0, true);
      // off was asked (ALL OFF too) and the scope says on: a command it
      // dropped, or a shape that switched it on - off again
      if (m_offRetries > 0)
      {
        --m_offRetries;
        send(":CHAN OFF", ":CHAN?");
      }
    }
    else if (text.compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0)
    {
      m_offRetries = 0;
      confirmOutput(0, false);
    }
    return;
  }
  if (Scpi::sameCommand(query, ":FUNC?"))
  {
    // a shape is a name: a number or a measurement is an answer that came late
    if (text.isEmpty() || !text[0].isLetter() || text.contains(':'))
      return;
    // the whole name or its short form ("SQUare", "SQU"); "Sinc" is another shape
    const QList<Shape> shapes = channel(0).shapes;
    for (int s = 0; s < kBasicShapes; ++s)
      if (const QString name = QLatin1String(kShapeNames[s]);
          shapes.contains(Shape(s)) && (text.compare(name, Qt::CaseInsensitive) == 0
          || text.compare(name.left(int(std::count_if(name.cbegin(), name.cend(), [](QChar c) { return c.isUpper(); }))),
                          Qt::CaseInsensitive) == 0))
      {
        confirmShape(0, Shape(s));
        // a ramp's symmetry is not in the decoder's plan: asked with each
        // read back shape (after a shape key, every 8th round, on connect)
        if (Shape(s) == Shape::Ramp)
          m_connection->queueScpiQuery(":FUNC:SYMM?");
        return;
      }
    confirmShape(0, Shape::Arbitrary, text);
    return;
  }
  for (int v = 0; v < kValues; ++v)
    if (Scpi::sameCommand(query, QByteArray(kValueCommands[v]) + '?'))
    {
      bool ok = false;
      const double value = text.toDouble(&ok);
      if (ok && std::isfinite(value) && possible(Value(v), value))
        confirmValue(0, Value(v), value);
      return;
    }
}
