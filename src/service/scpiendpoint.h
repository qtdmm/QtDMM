// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// What the network transports (VXI-11, HiSLIP) need from an SCPI interpreter.
// The transports know nothing about measurements; they only move bytes and call these functions.

#include <QByteArray>
#include <QList>

#include <functional>

struct ScpiEndpoint
{
  /// Answers collected for one client before no further question is taken up
  /// (one answer alone, a large screen dump, may be more).
  static constexpr qsizetype kMaxAnswers = qsizetype(16) << 20;

  // Executes ONE program message line (no line terminator). Returns the response including its
  // terminating '\n', or an empty array if the line produced none (ScpiServer::process() does this).
  std::function<QByteArray(const QByteArray &)> process;

  // Status byte of a client for VXI-11 device_readstb and HiSLIP AsyncStatusQuery. Optional.
  std::function<quint8(quintptr client)> statusByte;

  // IEEE 488.2 device clear. Optional.
  std::function<void()> deviceClear;

  // Which connection the next lines come from (a transport's own id, never 0), so that what a
  // client switched on can be switched off when it goes; clientGone() when it has. Optional.
  std::function<void(quintptr client)> setClient;
  std::function<void(quintptr client)> clientGone;

  // The client has disconnected and some of its messages are still to run: nobody reads the
  // answers, questions need not be worked out. clientGone() follows. Optional.
  std::function<void(quintptr client)> clientLeaving;

  // A message of the client runs (true), is done (false). It may wait meanwhile, and the client go:
  // what comes behind the wait then switches nothing on. Optional.
  std::function<void(quintptr client, bool runs)> messageRuns;

  // A single write may carry several lines; every query answers with a message of its own.
  QList<QByteArray> run(const QByteArray &message, quintptr client = 0) const
  {
    QList<QByteArray> responses;
    qsizetype total = 0;
    if (!process)
      return responses;
    if (messageRuns)
      messageRuns(client, true);
    for (const QByteArray &raw : message.split('\n'))
    {
      if (total > kMaxAnswers)
        break;
      if (setClient)
        setClient(client);   // per line: a line before may have waited while another client's ran
      QByteArray line = raw;
      while (line.endsWith('\r'))
        line.chop(1);
      if (line.trimmed().isEmpty())
        continue;
      const QByteArray response = process(line);
      if (!response.isEmpty())
      {
        responses << response;
        total += response.size();
      }
    }
    if (setClient)
      setClient(0);
    if (messageRuns)
      messageRuns(client, false);
    return responses;
  }

  void gone(quintptr client) const
  {
    if (clientGone)
      clientGone(client);
  }

  quint8 stb(quintptr client = 0) const { return statusByte ? statusByte(client) : quint8(0); }
};
