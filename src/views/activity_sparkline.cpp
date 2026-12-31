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
constexpr QByteArrayView kGapGlyph("\xC2\xB7"); // U+00B7 · (unsampled gap marker)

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
    setItemFlag(ItemFlag::BoundedSelfPaint, true);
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

void ActivitySparkline::setLowColor(const qmltui::Color &col)
{
    if (lowColor_ != col) {
        lowColor_ = col;
        markDirty();
        emit paletteChanged();
    }
}

void ActivitySparkline::setMediumColor(const qmltui::Color &col)
{
    if (mediumColor_ != col) {
        mediumColor_ = col;
        markDirty();
        emit paletteChanged();
    }
}

void ActivitySparkline::setElevatedColor(const qmltui::Color &col)
{
    if (elevatedColor_ != col) {
        elevatedColor_ = col;
        markDirty();
        emit paletteChanged();
    }
}

void ActivitySparkline::setHighColor(const qmltui::Color &col)
{
    if (highColor_ != col) {
        highColor_ = col;
        markDirty();
        emit paletteChanged();
    }
}

void ActivitySparkline::setCriticalColor(const qmltui::Color &col)
{
    if (criticalColor_ != col) {
        criticalColor_ = col;
        markDirty();
        emit paletteChanged();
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

    constexpr uint32_t kDefaultColor = qmltui::Color::DefaultTag;

    auto resolveTier = [](const qmltui::Color &configured, int fallbackAnsi) -> uint32_t {
        if (configured.isValid() && !configured.isTransparent() && !configured.isDefault()) {
            return configured.paintedArgb32();
        }
        return qmltui::Color::fromAnsiIndex(fallbackAnsi).argb32();
    };

    const uint32_t lowFg = resolveTier(lowColor_, kAnsiGreen);
    const uint32_t medFg = resolveTier(mediumColor_, kAnsiCyan);
    const uint32_t elevFg = resolveTier(elevatedColor_, kAnsiYellow);
    const uint32_t highFg = resolveTier(highColor_, kAnsiBrightYellow);
    const uint32_t critFg = resolveTier(criticalColor_, kAnsiRed);

    const int visLeft = (std::max)({0, absX, clipRect.x});
    const int visRight = (std::min)({buffer.width(), absX + w, clipRect.x + clipRect.width});
    const int visTop = (std::max)({0, absY, clipRect.y});
    const int visBottom = (std::min)({buffer.height(), absY + h, clipRect.y + clipRect.height});
    if (visLeft >= visRight || visTop >= visBottom) {
        return;
    }

    const int count = static_cast<int>(points_.size());
    const int startIdx = (count >= w) ? (count - w) : 0;
    const int visibleCount = count - startIdx;

    int maxVal = 0;
    for (int i = startIdx; i < count; ++i) {
        if (points_[i] > maxVal) {
            maxVal = points_[i];
        }
    }

    const int bottomRowY = absY + h - 1;
    const int maxLevels = h * 8;
    const bool useSelectedFg = selected_ && selectedColor_.isValid() && !selectedColor_.isTransparent();
    const uint32_t selFg = useSelectedFg ? selectedColor_.paintedArgb32() : kDefaultColor;

    for (int cx = visLeft; cx < visRight; ++cx) {
        const int col = cx - absX;
        if (col >= visibleCount) {
            for (int y = visTop; y < visBottom; ++y) {
                buffer.setGrapheme(cx, y, QByteArrayView(" "), 1, kDefaultColor, kDefaultColor,
                                   qmltui::TextAttribute::None);
            }
            continue;
        }

        const int v = points_[startIdx + col];
        if (v < 0) {
            // Distinct gap marker (InterfaceStatistics::kGapMarker = -1) on the baseline row.
            for (int y = visTop; y < visBottom; ++y) {
                if (y == bottomRowY) {
                    buffer.setGrapheme(cx, y, kGapGlyph, 1, useSelectedFg ? selFg : kDefaultColor, kDefaultColor,
                                       qmltui::TextAttribute::Dim);
                } else {
                    buffer.setGrapheme(cx, y, QByteArrayView(" "), 1, kDefaultColor, kDefaultColor,
                                       qmltui::TextAttribute::None);
                }
            }
            continue;
        }

        if (v == 0 || maxVal <= 0) {
            for (int y = visTop; y < visBottom; ++y) {
                buffer.setGrapheme(cx, y, QByteArrayView(" "), 1, kDefaultColor, kDefaultColor,
                                   qmltui::TextAttribute::None);
            }
            continue;
        }

        const int barLevels =
            static_cast<int>(std::clamp<qint64>((static_cast<qint64>(v) * maxLevels) / maxVal, 1, maxLevels));

        uint32_t fg = kDefaultColor;
        if (useSelectedFg) {
            fg = selFg;
        } else if (v < kRateLowThreshold) {
            fg = lowFg;
        } else if (v < kRateMediumThreshold) {
            fg = medFg;
        } else if (v < kRateElevatedThreshold) {
            fg = elevFg;
        } else if (v < kRateHighThreshold) {
            fg = highFg;
        } else {
            fg = critFg;
        }

        for (int y = visTop; y < visBottom; ++y) {
            const int rowFromBottom = bottomRowY - y;
            const int cellFill = std::clamp(barLevels - rowFromBottom * 8, 0, 8);
            if (cellFill <= 0) {
                buffer.setGrapheme(cx, y, QByteArrayView(" "), 1, kDefaultColor, kDefaultColor,
                                   qmltui::TextAttribute::None);
            } else {
                buffer.setGrapheme(cx, y, kBarGlyphs[static_cast<size_t>(cellFill)], 1, fg, kDefaultColor,
                                   qmltui::TextAttribute::Bold);
            }
        }
    }
}
