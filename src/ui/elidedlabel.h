// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLabel>

/// A line of plain text that never needs more room than there is: a longer
/// one is cut with "...", the tooltip has all of it. A QLabel wants its
/// whole text shown, and in the status bar a long path pushed what stands
/// right of it out of the window, the emergency off too.
class ElidedLabel : public QLabel
{
  Q_OBJECT
public:
  explicit ElidedLabel(QWidget *parent = nullptr);

  /// text() is what is shown of it.
  void    setFullText(const QString &text);
  QString fullText() const { return m_full; }
  bool    elided() const { return text() != m_full; }
  /// What is left of it at the least, in pixels.
  void    setLeast(int width) { m_least = width; }

  QSize   sizeHint() const override;
  QSize   minimumSizeHint() const override;

public Q_SLOTS:
  void    clear() { setFullText(QString()); }

protected:
  bool    event(QEvent *event) override;
  void    resizeEvent(QResizeEvent *event) override;

private:
  void    fit();
  int     frame() const;   ///< the width around the text

  QString m_full;
  int     m_least = 20;
};
