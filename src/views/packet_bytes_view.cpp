// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "views/packet_bytes_view.h"

#include <QByteArrayView>
#include <algorithm>
#include <cstdint>

namespace
{

constexpr char kHexChars[] = "0123456789abcdef";

} // namespace

PacketBytesView::PacketBytesView(QObject *parent) : qmltui::Item(parent)
{
    setItemFlag(ItemFlag::BoundedSelfPaint, true);
    setImplicitWidth(PacketBytesLayout::kRowWidth);
    setImplicitHeight(0);
}

void PacketBytesView::setSource(PacketBytesController *source)
{
    if (source_.data() == source) {
        return;
    }
    if (source_) {
        disconnect(source_, nullptr, this, nullptr);
    }
    source_ = source;
    if (source_) {
        connect(source_, &PacketBytesController::bytesChanged, this, &PacketBytesView::syncImplicitSize);
        connect(source_, &PacketBytesController::displayChanged, this, [this]() { markDirty(); });
        connect(source_, &QObject::destroyed, this, [this]() {
            setImplicitHeight(0);
            markDirty();
            emit sourceChanged();
        });
    }
    syncImplicitSize();
    markDirty();
    emit sourceChanged();
}

void PacketBytesView::syncImplicitSize()
{
    const int rows = source_ ? source_->rowCount() : 0;
    setImplicitHeight(rows);
}

void PacketBytesView::setOffsetColor(const qmltui::Color &color)
{
    if (offsetColor_ != color) {
        offsetColor_ = color;
        markDirty();
        emit colorsChanged();
    }
}

void PacketBytesView::setTextColor(const qmltui::Color &color)
{
    if (textColor_ != color) {
        textColor_ = color;
        markDirty();
        emit colorsChanged();
    }
}

void PacketBytesView::setFieldFg(const qmltui::Color &color)
{
    if (fieldFg_ != color) {
        fieldFg_ = color;
        markDirty();
        emit colorsChanged();
    }
}

void PacketBytesView::setFieldBg(const qmltui::Color &color)
{
    if (fieldBg_ != color) {
        fieldBg_ = color;
        markDirty();
        emit colorsChanged();
    }
}

void PacketBytesView::setByteFg(const qmltui::Color &color)
{
    if (byteFg_ != color) {
        byteFg_ = color;
        markDirty();
        emit colorsChanged();
    }
}

void PacketBytesView::setByteBg(const qmltui::Color &color)
{
    if (byteBg_ != color) {
        byteBg_ = color;
        markDirty();
        emit colorsChanged();
    }
}

int PacketBytesView::byteOffsetAt(int col, int row) const
{
    return PacketBytesLayout::byteOffsetAt(col, row, source_ ? source_->byteCount() : 0);
}

QString PacketBytesView::headerTextForWidth(int availableWidth) const
{
    return PacketBytesLayout::headerText(availableWidth);
}

void PacketBytesView::paint(qmltui::TextGridBuffer &buffer, int absX, int absY, const qmltui::ClipRect &clipRect) const
{
    if (!visible() || !source_ || width() <= 0 || height() <= 0) {
        return;
    }
    const QByteArray &bytes = source_->rawBytes();
    const int byteCount = static_cast<int>(bytes.size());
    if (byteCount <= 0) {
        return;
    }

    const int totalRows = PacketBytesLayout::rowCountForBytes(byteCount);
    const int itemRight = absX + (std::min)(width(), PacketBytesLayout::kRowWidth);
    const int itemBottom = absY + (std::min)(height(), totalRows);
    const int visLeft = (std::max)({clipRect.x, absX, 0});
    const int visRight = (std::min)({clipRect.x + clipRect.width, itemRight, buffer.width()});
    const int visTop = (std::max)({clipRect.y, absY, 0});
    const int visBottom = (std::min)({clipRect.y + clipRect.height, itemBottom, buffer.height()});
    if (visLeft >= visRight || visTop >= visBottom) {
        return;
    }

    const auto hasExplicitColor = [](const qmltui::Color &c) {
        return c.isValid() && !c.isTransparent() && !c.isDefault();
    };

    const auto *data = reinterpret_cast<const unsigned char *>(bytes.constData());
    const int fieldStart = source_->fieldStart();
    const qint64 fieldEnd = (fieldStart >= 0 && source_->fieldLength() > 0)
                                ? (static_cast<qint64>(fieldStart) + static_cast<qint64>(source_->fieldLength()))
                                : -1;
    const int selectedByte = source_->selectedByte();

    const bool hasOffsetFg = hasExplicitColor(offsetColor_);
    const uint32_t offsetFg = hasOffsetFg ? offsetColor_.paintedArgb32() : qmltui::Color::DefaultTag;
    const qmltui::TextAttribute offsetAttrs = hasOffsetFg ? qmltui::TextAttribute::None : qmltui::TextAttribute::Dim;

    const uint32_t plainFg = hasExplicitColor(textColor_) ? textColor_.paintedArgb32() : qmltui::Color::DefaultTag;
    constexpr uint32_t kTransparentBg = qmltui::Color::DefaultTag;

    const bool hasFieldBg = hasExplicitColor(fieldBg_);
    const uint32_t fFg = hasExplicitColor(fieldFg_) ? fieldFg_.paintedArgb32() : plainFg;
    const uint32_t fBg = hasFieldBg ? fieldBg_.paintedArgb32() : kTransparentBg;
    const qmltui::TextAttribute fAttrs =
        hasFieldBg ? qmltui::TextAttribute::Bold : (qmltui::TextAttribute::Bold | qmltui::TextAttribute::Underline);

    const bool hasByteBg = hasExplicitColor(byteBg_);
    const uint32_t bFg = hasExplicitColor(byteFg_) ? byteFg_.paintedArgb32() : plainFg;
    const uint32_t bBg = hasByteBg ? byteBg_.paintedArgb32() : kTransparentBg;
    const qmltui::TextAttribute bAttrs =
        hasByteBg ? qmltui::TextAttribute::Bold : (qmltui::TextAttribute::Bold | qmltui::TextAttribute::Reversed);

    auto putChar = [&](int x, int y, char ch, uint32_t fg, uint32_t bg, qmltui::TextAttribute attrs) {
        if (x >= visLeft && x < visRight) {
            buffer.setGrapheme(x, y, QByteArrayView(&ch, 1), 1, fg, bg, attrs);
        }
    };

    const int firstRow = visTop - absY;
    const int endRow = visBottom - absY;

    for (int row = firstRow; row < endRow; ++row) {
        const int y = absY + row;
        const uint64_t baseOffset = static_cast<uint64_t>(row) * static_cast<uint64_t>(PacketBytesLayout::kBytesPerRow);

        if (baseOffset <= 0xFFFFFFULL) {
            for (int i = 0; i < PacketBytesLayout::kOffsetDigits; ++i) {
                const unsigned shift = static_cast<unsigned>((PacketBytesLayout::kOffsetDigits - 1 - i) * 4);
                putChar(absX + i, y, kHexChars[(baseOffset >> shift) & 0x0Fu], offsetFg, kTransparentBg, offsetAttrs);
            }
            putChar(absX + 6, y, ' ', offsetFg, kTransparentBg, qmltui::TextAttribute::None);
            putChar(absX + 7, y, ' ', offsetFg, kTransparentBg, qmltui::TextAttribute::None);
        } else if (baseOffset <= 0xFFFFFFFULL) {
            for (int i = 0; i < 7; ++i) {
                const unsigned shift = static_cast<unsigned>((6 - i) * 4);
                putChar(absX + i, y, kHexChars[(baseOffset >> shift) & 0x0Fu], offsetFg, kTransparentBg, offsetAttrs);
            }
            putChar(absX + 7, y, ' ', offsetFg, kTransparentBg, qmltui::TextAttribute::None);
        } else {
            for (int i = 0; i < 8; ++i) {
                const unsigned shift = static_cast<unsigned>((7 - i) * 4);
                putChar(absX + i, y, kHexChars[(baseOffset >> shift) & 0x0Fu], offsetFg, kTransparentBg, offsetAttrs);
            }
        }

        for (int i = 0; i < PacketBytesLayout::kBytesPerRow; ++i) {
            const uint64_t idx64 = baseOffset + static_cast<uint64_t>(i);
            const int hexX = absX + PacketBytesLayout::kHexColStart + i * 3;
            const int asciiX = absX + PacketBytesLayout::kAsciiColStart + i;

            if (idx64 < static_cast<uint64_t>(byteCount)) {
                const int idx = static_cast<int>(idx64);
                const unsigned char b = data[idx];
                const bool isByte = (selectedByte >= 0 && idx == selectedByte);
                const bool inField = (fieldEnd > fieldStart && idx >= fieldStart && idx < fieldEnd);

                uint32_t fg = plainFg;
                uint32_t bg = kTransparentBg;
                qmltui::TextAttribute attrs = qmltui::TextAttribute::None;
                if (isByte) {
                    fg = bFg;
                    bg = bBg;
                    attrs = bAttrs;
                } else if (inField) {
                    fg = fFg;
                    bg = fBg;
                    attrs = fAttrs;
                }

                putChar(hexX, y, kHexChars[(b >> 4) & 0x0f], fg, bg, attrs);
                putChar(hexX + 1, y, kHexChars[b & 0x0f], fg, bg, attrs);
                putChar(hexX + 2, y, ' ', plainFg, kTransparentBg, qmltui::TextAttribute::None);

                const char asciiChar = (b >= 32 && b <= 126) ? static_cast<char>(b) : '.';
                putChar(asciiX, y, asciiChar, fg, bg, attrs);
            } else {
                putChar(hexX, y, ' ', plainFg, kTransparentBg, qmltui::TextAttribute::None);
                putChar(hexX + 1, y, ' ', plainFg, kTransparentBg, qmltui::TextAttribute::None);
                putChar(hexX + 2, y, ' ', plainFg, kTransparentBg, qmltui::TextAttribute::None);
                putChar(asciiX, y, ' ', plainFg, kTransparentBg, qmltui::TextAttribute::None);
            }
        }
        putChar(absX + PacketBytesLayout::kHexColEnd, y, ' ', plainFg, kTransparentBg, qmltui::TextAttribute::None);
    }
}
