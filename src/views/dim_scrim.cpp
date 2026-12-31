// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "views/dim_scrim.h"

#include <algorithm>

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

    const int left = (std::max)({0, absX, clipRect.x});
    const int right = (std::min)({buffer.width(), absX + w, clipRect.x + clipRect.width});
    const int top = (std::max)({0, absY, clipRect.y});
    const int bottom = (std::min)({buffer.height(), absY + h, clipRect.y + clipRect.height});
    if (left >= right || top >= bottom) {
        return;
    }

    buffer.dimRect(left, top, right - left, bottom - top);
}
