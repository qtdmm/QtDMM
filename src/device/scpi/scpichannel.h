// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>

/// The lines of a supply or load with several channels (ScpiSupply,
/// ScpiLoad): the channel is chosen by a command before the line
/// (@p select, "INST:NSEL {ch}"), or its number is in the line ("{ch}").
namespace ScpiChannel
{
/// @p select and @p command in one line, the second header from the root
/// again (";:"), so an R&S "VOLT" is not taken as INST:VOLT.
QByteArray selected(const QByteArray &select, const QByteArray &command);
/// @p command for channel @p ch (from 1): ":INST:NSEL 2;:VOLT 5.000".
QByteArray line(const QByteArray &select, int ch, const QByteArray &command);
/// The channel (1 to @p channels) whose question @p question @p query is; 0: none.
int asked(const QByteArray &select, int channels, const QByteArray &query, const QByteArray &question);
}
