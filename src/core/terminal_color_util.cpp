// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/terminal_color_util.h"

#include <algorithm>
#include <cmath>

namespace TerminalColorUtil
{

double linearizeSrgbChannel(double c)
{
    return c <= 0.03928 ? (c / 12.92) : std::pow((c + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const qmltui::Color &c)
{
    return 0.2126 * linearizeSrgbChannel(c.red()) + 0.7152 * linearizeSrgbChannel(c.green()) +
           0.0722 * linearizeSrgbChannel(c.blue());
}

double contrastRatio(const qmltui::Color &a, const qmltui::Color &b)
{
    const double l1 = relativeLuminance(a);
    const double l2 = relativeLuminance(b);
    const double hi = (std::max)(l1, l2);
    const double lo = (std::min)(l1, l2);
    return (hi + 0.05) / (lo + 0.05);
}

qmltui::Color resolveTerminalSelectedFg(const qmltui::TerminalCapabilities &caps)
{
    constexpr int kAnsiBlack = 0;
    constexpr int kAnsiBlue = 4;
    constexpr int kAnsiBrightWhite = 15;
    constexpr double kWcagAaContrast = 4.5;

    const qmltui::Color blue = caps.ansiColor(kAnsiBlue);
    if (!blue.isValid()) {
        return qmltui::Color::fromAnsiIndex(kAnsiBrightWhite);
    }

    const qmltui::Color black = caps.ansiColor(kAnsiBlack);
    const qmltui::Color brightWhite = caps.ansiColor(kAnsiBrightWhite);
    const qmltui::Color blackRef = black.isValid() ? black : qmltui::Color::fromArgb32(0xff000000U);
    const qmltui::Color whiteRef = brightWhite.isValid() ? brightWhite : qmltui::Color::fromArgb32(0xffffffffU);

    const double blackCr = contrastRatio(blackRef, blue);
    const double whiteCr = contrastRatio(whiteRef, blue);

    qmltui::Color bestColor =
        (blackCr > whiteCr) ? qmltui::Color::fromAnsiIndex(kAnsiBlack) : qmltui::Color::fromAnsiIndex(kAnsiBrightWhite);
    double bestCr = (std::max)(blackCr, whiteCr);

    // Prefer pure 16-color ANSI tokens when they already meet WCAG AA (4.5:1);
    // otherwise allow the host terminal's OSC 11 background RGB on 256/truecolor
    // terminals if it provides stronger contrast (e.g. Catppuccin, Nord, light themes).
    const bool allowRgb =
        caps.colorDepth == qmltui::ColorDepth::TrueColor || caps.colorDepth == qmltui::ColorDepth::Indexed256;
    const qmltui::Color termBg = caps.defaultBackgroundColor;
    if (allowRgb && bestCr < kWcagAaContrast && termBg.isValid() && !termBg.isDefault() && !termBg.isTransparent()) {
        const double bgCr = contrastRatio(termBg, blue);
        if (bgCr > bestCr) {
            bestColor = termBg;
        }
    }

    return bestColor;
}

} // namespace TerminalColorUtil
