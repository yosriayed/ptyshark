// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "activity_sparkline.h"
#include "capture_controller.h"
#include <QtGlobal>
#include <algorithm>

ActivitySparkline::ActivitySparkline(QObject *parent)
    : qmltui::Item(parent)
{
    setImplicitWidth(14);
    setImplicitHeight(1);
}

void ActivitySparkline::setInterfaceName(const QString &name)
{
    if (interfaceName_ != name) {
        interfaceName_ = name;
        markDirty();
        emit interfaceNameChanged();
    }
}

void ActivitySparkline::setPoints(const QList<int> &pts)
{
    if (points_ != pts || !pointsSet_) {
        points_ = pts;
        pointsSet_ = true;
        markDirty();
        emit pointsChanged();
    }
}

void ActivitySparkline::setRevision(int rev)
{
    if (revision_ != rev) {
        revision_ = rev;
        markDirty();
        emit revisionChanged();
    }
}

void ActivitySparkline::setIsSelected(bool sel)
{
    if (isSelected_ != sel) {
        isSelected_ = sel;
        markDirty();
        emit isSelectedChanged();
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

void ActivitySparkline::setController(CaptureController *ctrl)
{
    if (controller_ != ctrl) {
        controller_ = ctrl;
        markDirty();
        emit controllerChanged();
    }
}

void ActivitySparkline::paint(qmltui::TextGridBuffer &buffer, int absX, int absY,
                             const qmltui::ClipRect &clipRect) const
{
    if (!visible()) return;

    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) return;

    CaptureController *ctrl = controller_ ? controller_ : terminalController;

    QList<int> points;
    if (pointsSet_) {
        points = points_;
    } else if (ctrl) {
        if (!interfaceName_.isEmpty()) {
            points = ctrl->pointsFor(interfaceName_);
        } else {
            points = ctrl->rateHistory();
        }
    } else {
        return;
    }

    const int targetY = absY;
    const int needed = w;
    const int count = static_cast<int>(points.size());

    QList<int> pts;
    if (count >= needed) {
        pts = points.mid(count - needed, needed);
    } else {
        pts = points;
    }

    int maxVal = 0;
    for (int v : pts) {
        if (v > maxVal) maxVal = v;
    }

    if (pts.isEmpty() || maxVal <= 0) {
        for (int col = 0; col < w; ++col) {
            const int cx = absX + col;
            if (!clipRect.contains(cx, targetY)) continue;
            if (cx < 0 || cx >= buffer.width() || targetY < 0 || targetY >= buffer.height()) continue;
            buffer.setGrapheme(cx, targetY, QByteArrayView(" "), 1, 0, 0, qmltui::TextAttribute::None);
        }
        return;
    }

    // Block height characters in UTF-8
    static const QByteArray bars[] = {
        " ",
        "\xE2\x96\x81", // U+2581 ▁
        "\xE2\x96\x82", // U+2582 ▂
        "\xE2\x96\x83", // U+2583 ▃
        "\xE2\x96\x84", // U+2584 ▄
        "\xE2\x96\x85", // U+2585 ▅
        "\xE2\x96\x86", // U+2586 ▆
        "\xE2\x96\x87", // U+2587 ▇
        "\xE2\x96\x88"  // U+2588 █
    };

    const int ptsSize = static_cast<int>(pts.size());

    for (int col = 0; col < w; ++col) {
        const int cx = absX + col;
        if (!clipRect.contains(cx, targetY)) continue;
        if (cx < 0 || cx >= buffer.width() || targetY < 0 || targetY >= buffer.height()) continue;

        if (col >= ptsSize) {
            buffer.setGrapheme(cx, targetY, QByteArrayView(" "), 1, 0, 0, qmltui::TextAttribute::None);
            continue;
        }

        const int v = pts[col];
        if (v <= 0) {
            buffer.setGrapheme(cx, targetY, QByteArrayView(" "), 1, 0, 0, qmltui::TextAttribute::None);
            continue;
        }

        const int barIdx = qBound(1, (v * 8) / maxVal, 8);

        uint32_t fg = 0;
        if (isSelected_ && selectedColor_.isValid()) {
            fg = selectedColor_.argb32();
        } else {
            // Debit-encoded color:
            if (v < 25) {
                fg = qmltui::Color::fromAnsiIndex(2).argb32(); // Green
            } else if (v < 100) {
                fg = qmltui::Color::fromAnsiIndex(6).argb32(); // Cyan
            } else if (v < 500) {
                fg = qmltui::Color::fromAnsiIndex(3).argb32(); // Yellow
            } else if (v < 2000) {
                fg = qmltui::Color::fromAnsiIndex(11).argb32(); // Bright Yellow / Orange
            } else {
                fg = qmltui::Color::fromAnsiIndex(1).argb32(); // Red
            }
        }

        buffer.setGrapheme(cx, targetY, QByteArrayView(bars[barIdx]), 1, fg, 0,
                           qmltui::TextAttribute::Bold);
    }
}
