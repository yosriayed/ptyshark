// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace PacketBytesLayout
{
inline constexpr int kBytesPerRow = 16;
inline constexpr int kOffsetDigits = 6;
inline constexpr int kHexColStart = 8;
inline constexpr int kHexColEnd = kHexColStart + kBytesPerRow * 3; // 56
inline constexpr int kAsciiColStart = kHexColEnd + 1;              // 57
inline constexpr int kAsciiColEnd = kAsciiColStart + kBytesPerRow; // 73
inline constexpr int kRowWidth = kAsciiColEnd;                     // 73
inline constexpr int kWideHeaderMinWidth = 70;

inline int rowCountForBytes(int byteCount)
{
    return (byteCount > 0) ? ((byteCount + kBytesPerRow - 1) / kBytesPerRow) : 0;
}

inline int byteOffsetAt(int col, int row, int byteCount)
{
    if (row < 0 || byteCount <= 0) {
        return -1;
    }
    int byteInRow = -1;
    if (col >= kHexColStart && col < kHexColEnd) {
        byteInRow = (col - kHexColStart) / 3;
    } else if (col >= kAsciiColStart && col < kAsciiColEnd) {
        byteInRow = col - kAsciiColStart;
    }
    if (byteInRow < 0 || byteInRow >= kBytesPerRow) {
        return -1;
    }
    const int offset = row * kBytesPerRow + byteInRow;
    return (offset >= 0 && offset < byteCount) ? offset : -1;
}

inline QString headerText(int availableWidth)
{
    if (availableWidth >= kWideHeaderMinWidth) {
        return QStringLiteral("Offset  00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f  ASCII");
    }
    return QStringLiteral("Hex / ASCII");
}
} // namespace PacketBytesLayout

class PacketBytesController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("PacketBytesController is owned by CaptureController")
    Q_DISABLE_COPY_MOVE(PacketBytesController)

    Q_PROPERTY(int byteCount READ byteCount NOTIFY bytesChanged FINAL)
    Q_PROPERTY(int rowCount READ rowCount NOTIFY bytesChanged FINAL)
    Q_PROPERTY(int fieldStart READ fieldStart NOTIFY highlightChanged FINAL)
    Q_PROPERTY(int fieldLength READ fieldLength NOTIFY highlightChanged FINAL)
    Q_PROPERTY(int selectedByte READ selectedByte NOTIFY selectedByteChanged FINAL)

public:
    explicit PacketBytesController(QObject *parent = nullptr);
    ~PacketBytesController() override = default;

    const QByteArray &rawBytes() const { return bytes_; }
    int byteCount() const { return static_cast<int>(bytes_.size()); }
    int rowCount() const { return PacketBytesLayout::rowCountForBytes(byteCount()); }
    int fieldStart() const { return fieldStart_; }
    int fieldLength() const { return fieldLength_; }
    int selectedByte() const { return selectedByte_; }

    void setBytes(QByteArray bytes);
    void clear();

    Q_INVOKABLE void selectField(int start, int length);
    Q_INVOKABLE void clearFieldSelection();
    Q_INVOKABLE void selectByte(int offset);
    void selectByteAndField(int offset, int fieldStart, int fieldLength);
    Q_INVOKABLE QString selectedBytesHex() const;

signals:
    void bytesChanged();
    void highlightChanged();
    void selectedByteChanged();
    void displayChanged();

private:
    QByteArray bytes_;
    int fieldStart_ = -1;
    int fieldLength_ = 0;
    int selectedByte_ = -1;
};
