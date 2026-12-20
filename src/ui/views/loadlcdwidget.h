// Copyright (c) 2026 The QtDMM developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QSize>

#include <limits>

#include <optional>

#include "ui/views/channellcdpanel.h"

/// The display of an electronic load: one block per channel, in the grid of
/// the supply's display (1×1, 2×1, 2×2), the channels the settings show.
///
/// A block: a row of annunciators - the channel's name on its colour, ON
/// (the input), CC CV CR CP (the mode, one lit), EXT and SET (ERR while a
/// request failed) at the right end - then the voltage and the current
/// big, and a row below with the power at the left and the setpoint of
/// the mode at the right, in its unit (A, V, Ω, W). What tripped (OCP, OVP,
/// OPP, OTP) is shown instead of ERR; a mode set on the load that QtDMM
/// does not set (LIST, BATT) lit in the place of CC CV CR CP, not as an
/// error. The setpoint is always
/// there, as on a real load; while the knob turns (showSetpoint()) it shows
/// the value turned to with SET blinking.
///
/// An alarm's colour, the stale look and the limit test's verdict are per
/// block, as on the supply's display.
class LoadLcdWidget : public ChannelLcdPanel
{
  Q_OBJECT
public:
  static constexpr int kMaxChannels = 4;
  static constexpr double kBlockMinAspect = 1.25;
  static constexpr double kBlockMaxAspect = 1.6;
  static constexpr int kDefaultSetpointHold = 2000;   ///< ms
  static constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

  /// The mode, as ElectronicLoad::Mode.
  enum class Mode { CC, CV, CR, CP };

  /// A channel as the display shows it.
  struct Channel
  {
    QString label;            ///< "CH1"
    QColor  color;
    double  uMax = 150, iMax = 30, pMax = 300, rMax = 7500;   ///< set the digits
    int     uDecimals = 3, iDecimals = 3, pDecimals = 2, rDecimals = 2;
  };

  explicit LoadLcdWidget(QWidget *parent = nullptr);

  void setChannels(const QList<Channel> &channels);
  int  channelCount() const override { return int(m_ch.size()); }
  /// Columns × rows for @p channels: 1×1, 2×1, 2×2.
  static QSize grid(int channels);

  /// The measured values of channel @p ch; P from U·I when kNone.
  void setValues(int ch, double u, double i, double p = kNone);
  void setInput(int ch, bool on);
  /// Nothing: a mode not known, no flag lit and no setpoint.
  void setMode(int ch, std::optional<Mode> mode);
  /// A mode QtDMM does not set, as the load names it (LIST); shown while
  /// no mode is set, empty: none.
  void setOtherMode(int ch, const QString &mode);
  void setExternal(int ch, bool on);
  /// The setpoint of the mode as the device has it.
  void setSetpoint(int ch, double value);
  /// The knob turned to @p value: shown with SET for the hold.
  void showSetpoint(int ch, double value);
  bool showsSetpoint(int ch) const;
  void setChannelAlert(int ch, const QColor &color);
  void setChannelStale(int ch, bool stale);
  /// @p code (what tripped, OCP) is shown instead of ERR, @p error is why.
  void setChannelError(int ch, const QString &error, const QString &code = {});
  QString channelError(int ch) const { return valid(ch) ? m_ch[ch].error : QString(); }
  void setChannelVerdict(int ch, bool on, LimitTest::Verdict verdict = LimitTest::NoVerdict, double deviation = kNone);

  /// The unit of @p mode's setpoint: "A", "V", "Ω", "W"; empty without one.
  static QString unitOf(std::optional<Mode> mode);
  /// The annunciator shown at the right end: SET, ERR or what tripped; and
  /// the mode lit, CC ... or the load's own; for the tests.
  QString lastFlag(int ch) const;
  QString modeFlag(int ch) const;
  /// The text of row @p row (0 U, 1 I, 2 P, 3 the setpoint) of channel
  /// @p ch as shown now, empty when blank (for the tests).
  QString text(int ch, int row) const;

  /// Where a block's parts are.
  struct Block
  {
    QRectF cell, flags, u, i, bottom, verdict;
    QRectF uText, iText, pText, setText;
    double flagsPx = 0;
    double uH = 0, iH = 0, smallH = 0;   ///< digit heights
  };
  QList<Block> layout() const;

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

protected:
  double minAspect() const override;
  double maxAspect() const override;
  void paintContent(QPainter &p) override;

private:
  struct State
  {
    Channel spec;
    double u = kNone, i = kNone, p = kNone;
    bool   input = false;
    std::optional<Mode> mode = Mode::CC;
    bool   ext = false;
    double setpoint = kNone;     ///< the device's
    double turned = kNone;       ///< showSetpoint()
    qint64 setUntil = 0;
    QColor alert;
    bool   stale = false;
    QString error, code;
    QString other;               ///< setOtherMode()
    bool   limitOn = false;
    LimitTest::Verdict verdict = LimitTest::NoVerdict;
    double deviation = kNone;
  };
  bool valid(int ch) const { return ch >= 0 && ch < int(m_ch.size()); }
  bool setLit(int ch) const override { return showsSetpoint(ch); }
  /// The digits of the setpoint's field: the widest of the four modes.
  static int setDigits(const Channel &c);
  static int setDecimals(const State &s);
  double flagsWidth(double fontPx) const;
  void drawBlock(QPainter &p, const Block &b, const State &s) const;
  void drawFlags(QPainter &p, const Block &b, const State &s) const;

  QList<State> m_ch;
};
