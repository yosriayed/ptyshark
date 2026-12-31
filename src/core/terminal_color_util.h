// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QmlTui/Core/Primitives/Color.h>
#include <QmlTui/Core/Primitives/TerminalCapabilities.h>

namespace TerminalColorUtil
{

double linearizeSrgbChannel(double c);
double relativeLuminance(const qmltui::Color &c);
double contrastRatio(const qmltui::Color &a, const qmltui::Color &b);
qmltui::Color resolveTerminalSelectedFg(const qmltui::TerminalCapabilities &caps);

} // namespace TerminalColorUtil
