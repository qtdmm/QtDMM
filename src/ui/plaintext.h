// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QTextDocument>

/// @p text for a tooltip or a message box, shown as it is. Qt guesses there
/// whether a text is HTML: a name from somebody else's project, bench or
/// script could hide the words around it (`<!--`) or load a picture.
/// Labels take Qt::PlainText instead.
inline QString plainText(const QString &text)
{
  return Qt::mightBeRichText(text) ? Qt::convertFromPlainText(text) : text;
}
