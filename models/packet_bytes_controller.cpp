// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/packet_bytes_controller.h"

#include <algorithm>
#include <utility>

PacketBytesController::PacketBytesController(QObject *parent) : QObject(parent) {}

void PacketBytesController::setBytes(QByteArray bytes)
{
    bytes_ = std::move(bytes);
    const bool hadHighlight = (fieldStart_ != -1 || fieldLength_ != 0);
    const bool hadByte = (selectedByte_ != -1);
    fieldStart_ = -1;
    fieldLength_ = 0;
    selectedByte_ = -1;

    emit bytesChanged();
    if (hadHighlight) {
        emit highlightChanged();
    }
    if (hadByte) {
        emit selectedByteChanged();
    }
    emit displayChanged();
}

void PacketBytesController::clear()
{
    const bool hadBytes = !bytes_.isEmpty();
    const bool hadHighlight = (fieldStart_ != -1 || fieldLength_ != 0);
    const bool hadByte = (selectedByte_ != -1);
    bytes_.clear();
    fieldStart_ = -1;
    fieldLength_ = 0;
    selectedByte_ = -1;

    if (hadBytes) {
        emit bytesChanged();
    }
    if (hadHighlight) {
        emit highlightChanged();
    }
    if (hadByte) {
        emit selectedByteChanged();
    }
    if (hadBytes || hadHighlight || hadByte) {
        emit displayChanged();
    }
}

void PacketBytesController::selectField(int start, int length)
{
    const bool highlightUpdated = (fieldStart_ != start || fieldLength_ != length);
    bool byteCleared = false;
    if (!highlightUpdated) {
        return;
    }
    fieldStart_ = start;
    fieldLength_ = length;
    if (selectedByte_ >= 0 && (start < 0 || length <= 0 || selectedByte_ < start || selectedByte_ >= start + length)) {
        selectedByte_ = -1;
        byteCleared = true;
    }
    if (byteCleared) {
        emit selectedByteChanged();
    }
    emit highlightChanged();
    emit displayChanged();
}

void PacketBytesController::clearFieldSelection()
{
    selectField(-1, 0);
}

void PacketBytesController::selectByte(int offset)
{
    if (selectedByte_ == offset) {
        return;
    }
    selectedByte_ = offset;
    emit selectedByteChanged();
    emit displayChanged();
}

void PacketBytesController::selectByteAndField(int offset, int fieldStart, int fieldLength)
{
    const bool byteUpdated = (selectedByte_ != offset);
    const bool highlightUpdated = (fieldStart_ != fieldStart || fieldLength_ != fieldLength);
    if (!byteUpdated && !highlightUpdated) {
        return;
    }
    selectedByte_ = offset;
    fieldStart_ = fieldStart;
    fieldLength_ = fieldLength;
    if (byteUpdated) {
        emit selectedByteChanged();
    }
    if (highlightUpdated) {
        emit highlightChanged();
    }
    emit displayChanged();
}

QString PacketBytesController::selectedBytesHex() const
{
    if (bytes_.isEmpty()) {
        return QString();
    }
    if (fieldStart_ >= 0 && fieldLength_ > 0 && fieldStart_ < bytes_.size()) {
        const qsizetype len = (std::min)(static_cast<qsizetype>(fieldLength_), bytes_.size() - fieldStart_);
        return QString::fromLatin1(bytes_.mid(fieldStart_, len).toHex(' '));
    }
    return QString::fromLatin1(bytes_.toHex(' '));
}
