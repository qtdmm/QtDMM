// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QByteArrayView>

#include <cstdint>

/// The USB-TMC protocol's framing (USBTMC 1.0, chapter 3), without I/O: what
/// goes into a bulk-OUT transfer and what a bulk-IN transfer carries. The
/// libusb transport (macOS, FreeBSD; Linux only on request) sends and reads
/// the bytes; on Linux the kernel driver usbtmc does this itself.
///
/// - **Bulk-OUT:** a 12-byte header (MsgID, bTag, ~bTag, 0, TransferSize
///   little-endian, bmTransferAttributes, TermChar, 0, 0), then the data,
///   padded with zeros to a multiple of 4. message() is a command or a
///   question (DEV_DEP_MSG_OUT, EOM set); request() asks for the answer
///   (REQUEST_DEV_DEP_MSG_IN, at most n bytes).
/// - **bTag:** 1 to 255 and round again, never 0; each header gets the next.
///   The answer carries the bTag of its request(): one with another bTag is
///   the late answer of an earlier question and is dropped (In::WrongTag)
///   - what the kernel driver cannot tell, and why QtDMM clears it there.
/// - **Bulk-IN:** the same header (MsgID DEV_DEP_MSG_IN), TransferSize bytes
///   of data, padding. A transfer may come in several reads; take() is fed
///   each read and says when the transfer is whole (In::Done when it had
///   EOM, In::More when the instrument has more: request() again).
class UsbTmcFraming
{
public:
  static constexpr int kHeader = 12;

  /// The class-specific control requests (bRequest), USBTMC table 15.
  enum Request : uint8_t
  {
    InitiateAbortBulkOut = 1,
    CheckAbortBulkOutStatus = 2,
    InitiateAbortBulkIn = 3,
    CheckAbortBulkInStatus = 4,
    InitiateClear = 5,
    CheckClearStatus = 6,
    GetCapabilities = 7,
  };
  /// USBTMC_status of a control request's answer, table 16.
  enum Status : uint8_t
  {
    Success = 0x01,
    Pending = 0x02,
    Failed = 0x80,
    TransferNotInProgress = 0x81,
    SplitNotInProgress = 0x82,
    SplitInProgress = 0x83,
  };

  /// What take() made of a read.
  enum class In
  {
    Incomplete,   ///< the transfer goes on: read again
    Done,         ///< whole, EOM: answer() is the answer
    More,         ///< whole, no EOM: request() again for the rest
    WrongTag,     ///< an answer to an earlier request: dropped
    Bad           ///< not a DEV_DEP_MSG_IN header: dropped
  };

  /// A command or question, its terminator included ("*IDN?\n").
  QByteArray message(QByteArrayView data);
  /// Asks for the answer, at most @p maxBytes of data; starts a new answer
  /// unless one is going on (In::More before).
  QByteArray request(uint32_t maxBytes);
  /// One read of the bulk-IN endpoint.
  In take(QByteArrayView bytes);
  /// The answer so far (whole after In::Done).
  QByteArray answer() const { return m_answer; }
  /// Forgets a transfer going on (after a clear or an abort).
  void reset();
  /// The bTag of the last header made.
  uint8_t tag() const { return m_tag; }

private:
  QByteArray header(uint8_t msgId, uint32_t size, uint8_t attributes);

  uint8_t    m_tag = 0;
  uint8_t    m_requested = 0;   ///< bTag of the last request(), 0: none
  bool       m_more = false;    ///< In::More: the next request() continues the answer
  int64_t    m_left = -1;       ///< data bytes still to come in this transfer, -1: none started
  bool       m_eom = false;
  QByteArray m_answer;
};
