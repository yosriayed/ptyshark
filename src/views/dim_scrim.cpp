// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "views/dim_scrim.h"

#include <QmlTui/Core/Primitives/Color.h>

#include <algorithm>
#include <cstdint>

namespace
{

uint32_t dimRgbColor(uint32_t argb)
{
    if ((argb >> 24) == 0 || qmltui::Color::isTransparent(argb) || qmltui::Color::isAnsiIndex(argb)) {
        return argb;
    }
    const uint32_t r = (((argb >> 16) & 0xFFu) * 3u + 2u) / 5u;
    const uint32_t g = (((argb >> 8) & 0xFFu) * 3u + 2u) / 5u;
    const uint32_t b = ((argb & 0xFFu) * 3u + 2u) / 5u;
    return (argb & 0xFF000000u) | (r << 16) | (g << 8) | b;
}

} // namespace

DimScrim::DimScrim(QObject *parent) : qmltui::Item(parent)
{
    setItemFlag(ItemFlag::BoundedSelfPaint);
}

void DimScrim::paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const
{
    if (!visible()) {
        return;
    }

    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) {
        return;
    }

    const int left = std::max({0, absX, clipRect.x});
    const int right = std::min({buffer.width(), absX + w, clipRect.x + clipRect.width});
    const int top = std::max({0, absY, clipRect.y});
    const int bottom = std::min({buffer.height(), absY + h, clipRect.y + clipRect.height});
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            qmltui::Cell &cell = buffer.cellAt(x, y);
            const auto cleared =
                static_cast<uint8_t>(cell.attributes) & ~static_cast<uint8_t>(qmltui::TextAttribute::Bold);
            cell.attributes = static_cast<qmltui::TextAttribute>(cleared) | qmltui::TextAttribute::Dim;
            cell.bgColor = dimRgbColor(cell.bgColor);
        }
    }
}
