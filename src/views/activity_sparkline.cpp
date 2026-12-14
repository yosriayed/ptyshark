// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "views/activity_sparkline.h"

#include <QByteArrayView>
#include <algorithm>
#include <array>

namespace
{

constexpr int kDefaultSparklineWidth = 14;
constexpr int kRateLowThreshold = 25;
constexpr int kRateMediumThreshold = 100;
constexpr int kRateElevatedThreshold = 500;
constexpr int kRateHighThreshold = 2000;

constexpr int kAnsiGreen = 2;
constexpr int kAnsiCyan = 6;
constexpr int kAnsiYellow = 3;
constexpr int kAnsiBrightYellow = 11;
constexpr int kAnsiRed = 1;

constexpr std::array<QByteArrayView, 9> kBarGlyphs = {
    QByteArrayView(" "),
    QByteArrayView("\xE2\x96\x81"), // U+2581 ▁
    QByteArrayView("\xE2\x96\x82"), // U+2582 ▂
    QByteArrayView("\xE2\x96\x83"), // U+2583 ▃
    QByteArrayView("\xE2\x96\x84"), // U+2584 ▄
    QByteArrayView("\xE2\x96\x85"), // U+2585 ▅
    QByteArrayView("\xE2\x96\x86"), // U+2586 ▆
    QByteArrayView("\xE2\x96\x87"), // U+2587 ▇
    QByteArrayView("\xE2\x96\x88"), // U+2588 █
};

} // namespace

ActivitySparkline::ActivitySparkline(QObject *parent) : qmltui::Item(parent)
{
    setImplicitWidth(kDefaultSparklineWidth);
    setImplicitHeight(1);
}

void ActivitySparkline::setPoints(const QList<int> &pts)
{
    if (points_ != pts) {
        points_ = pts;
        markDirty();
        emit pointsChanged();
    }
}

void ActivitySparkline::setSelected(bool sel)
{
    if (selected_ != sel) {
        selected_ = sel;
        markDirty();
        emit selectedChanged();
    }
}

void ActivitySparkline::setSelectedColor(const qmltui::Color &col)
{
    if (selectedColor_ != col) {
        selectedColor_ = col;
        markDirty();
        emit selectedColorChanged();
    }
}

void ActivitySparkline::paint(qmltui::TextGridBuffer &buffer, int absX, int absY,
                              const qmltui::ClipRect &clipRect) const
{
    if (!visible()) {
        return;
    }

    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) {
        return;
    }

    const int targetY = absY;
    const int count = static_cast<int>(points_.size());
    const int startIdx = (count >= w) ? (count - w) : 0;
    const int visibleCount = count - startIdx;

    int maxVal = 0;
    for (int i = startIdx; i < count; ++i) {
        if (points_[i] > maxVal) {
            maxVal = points_[i];
        }
    }

    if (visibleCount <= 0 || maxVal <= 0) {
        for (int col = 0; col < w; ++col) {
            const int cx = absX + col;
            if (!clipRect.contains(cx, targetY)) {
                continue;
            }
            if (cx < 0 || cx >= buffer.width() || targetY < 0 || targetY >= buffer.height()) {
                continue;
            }
            buffer.setGrapheme(cx, targetY, QByteArrayView(" "), 1, 0, 0, qmltui::TextAttribute::None);
        }
        return;
    }

    for (int col = 0; col < w; ++col) {
        const int cx = absX + col;
        if (!clipRect.contains(cx, targetY)) {
            continue;
        }
        if (cx < 0 || cx >= buffer.width() || targetY < 0 || targetY >= buffer.height()) {
            continue;
        }

        if (col >= visibleCount) {
            buffer.setGrapheme(cx, targetY, QByteArrayView(" "), 1, 0, 0, qmltui::TextAttribute::None);
            continue;
        }

        const int v = points_[startIdx + col];
        if (v <= 0) {
            buffer.setGrapheme(cx, targetY, QByteArrayView(" "), 1, 0, 0, qmltui::TextAttribute::None);
            continue;
        }

        const int barIdx = static_cast<int>(std::clamp<qint64>((static_cast<qint64>(v) * 8) / maxVal, 1, 8));

        uint32_t fg = 0;
        if (selected_ && selectedColor_.isValid()) {
            fg = selectedColor_.paintedArgb32();
        } else if (v < kRateLowThreshold) {
            fg = qmltui::Color::fromAnsiIndex(kAnsiGreen).argb32();
        } else if (v < kRateMediumThreshold) {
            fg = qmltui::Color::fromAnsiIndex(kAnsiCyan).argb32();
        } else if (v < kRateElevatedThreshold) {
            fg = qmltui::Color::fromAnsiIndex(kAnsiYellow).argb32();
        } else if (v < kRateHighThreshold) {
            fg = qmltui::Color::fromAnsiIndex(kAnsiBrightYellow).argb32();
        } else {
            fg = qmltui::Color::fromAnsiIndex(kAnsiRed).argb32();
        }

        buffer.setGrapheme(cx, targetY, kBarGlyphs[static_cast<size_t>(barIdx)], 1, fg, 0, qmltui::TextAttribute::Bold);
    }
}
