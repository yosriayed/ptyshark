// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/packet_bytes_controller.h"

#include <QVariantMap>
#include <algorithm>
#include <utility>

PacketBytesController::PacketBytesController(QObject *parent) : QObject(parent) {}

const QByteArray &PacketBytesController::rawBytes() const
{
    static const QByteArray kEmpty;
    if (activeSourceIndex_ < 0 || activeSourceIndex_ >= sources_.size()) {
        return kEmpty;
    }
    return sources_.at(activeSourceIndex_).data;
}

QVariantList PacketBytesController::dataSources() const
{
    QVariantList list;
    list.reserve(sources_.size());
    for (int i = 0; i < sources_.size(); ++i) {
        const auto &src = sources_.at(i);
        list.append(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("name"), src.name},
            {QStringLiteral("length"), static_cast<int>(src.data.size())},
        });
    }
    return list;
}

QString PacketBytesController::activeDataSourceName() const
{
    if (activeSourceIndex_ < 0 || activeSourceIndex_ >= sources_.size()) {
        return QString();
    }
    return sources_.at(activeSourceIndex_).name;
}

struct tvbuff *PacketBytesController::activeTvb() const
{
    if (activeSourceIndex_ < 0 || activeSourceIndex_ >= sources_.size()) {
        return nullptr;
    }
    return sources_.at(activeSourceIndex_).tvb;
}

void PacketBytesController::setBytes(QByteArray bytes)
{
    if (bytes.isEmpty()) {
        setDataSources({});
        return;
    }
    QVector<DataSourceBuffer> single;
    single.push_back(DataSourceBuffer{QStringLiteral("Frame"), std::move(bytes), nullptr});
    setDataSources(std::move(single));
}

void PacketBytesController::setDataSources(QVector<DataSourceBuffer> sources)
{
    const bool hadHighlight = (fieldStart_ != -1 || fieldLength_ != 0);
    const bool hadByte = (selectedByte_ != -1);

    sources_ = std::move(sources);
    activeSourceIndex_ = 0;
    fieldStart_ = -1;
    fieldLength_ = 0;
    selectedByte_ = -1;

    emit dataSourcesChanged();
    emit activeDataSourceChanged();
    emit bytesChanged();
    if (hadHighlight) {
        emit highlightChanged();
    }
    if (hadByte) {
        emit selectedByteChanged();
    }
    emit displayChanged();
}

void PacketBytesController::clearTvbPointers()
{
    for (auto &src : sources_) {
        src.tvb = nullptr;
    }
}

void PacketBytesController::clear()
{
    const bool hadSources = !sources_.isEmpty();
    const bool hadHighlight = (fieldStart_ != -1 || fieldLength_ != 0);
    const bool hadByte = (selectedByte_ != -1);
    sources_.clear();
    activeSourceIndex_ = 0;
    fieldStart_ = -1;
    fieldLength_ = 0;
    selectedByte_ = -1;

    if (hadSources) {
        emit dataSourcesChanged();
        emit activeDataSourceChanged();
        emit bytesChanged();
    }
    if (hadHighlight) {
        emit highlightChanged();
    }
    if (hadByte) {
        emit selectedByteChanged();
    }
    if (hadSources || hadHighlight || hadByte) {
        emit displayChanged();
    }
}

void PacketBytesController::setActiveDataSourceIndex(int index)
{
    if (sources_.isEmpty()) {
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(sources_.size()) - 1);
    if (clamped == activeSourceIndex_) {
        return;
    }
    activeSourceIndex_ = clamped;
    const bool hadHighlight = (fieldStart_ != -1 || fieldLength_ != 0);
    const bool hadByte = (selectedByte_ != -1);
    fieldStart_ = -1;
    fieldLength_ = 0;
    selectedByte_ = -1;

    emit activeDataSourceChanged();
    emit bytesChanged();
    if (hadHighlight) {
        emit highlightChanged();
    }
    if (hadByte) {
        emit selectedByteChanged();
    }
    emit displayChanged();
}

void PacketBytesController::nextDataSource()
{
    if (sources_.size() <= 1) {
        return;
    }
    setActiveDataSourceIndex((activeSourceIndex_ + 1) % static_cast<int>(sources_.size()));
}

void PacketBytesController::prevDataSource()
{
    if (sources_.size() <= 1) {
        return;
    }
    const int count = static_cast<int>(sources_.size());
    setActiveDataSourceIndex((activeSourceIndex_ + count - 1) % count);
}

void PacketBytesController::selectField(int start, int length, int dataSourceIndex)
{
    bool sourceChanged = false;
    if (dataSourceIndex >= 0 && dataSourceIndex < sources_.size() && dataSourceIndex != activeSourceIndex_) {
        activeSourceIndex_ = dataSourceIndex;
        sourceChanged = true;
    }

    const bool highlightUpdated = (fieldStart_ != start || fieldLength_ != length);
    if (!sourceChanged && !highlightUpdated) {
        return;
    }

    fieldStart_ = start;
    fieldLength_ = length;
    bool byteCleared = false;
    const qint64 fieldEnd = static_cast<qint64>(start) + static_cast<qint64>(length);
    if (selectedByte_ >= 0 &&
        (sourceChanged || start < 0 || length <= 0 || selectedByte_ < start || selectedByte_ >= fieldEnd)) {
        selectedByte_ = -1;
        byteCleared = true;
    }

    if (sourceChanged) {
        emit activeDataSourceChanged();
        emit bytesChanged();
    }
    if (byteCleared) {
        emit selectedByteChanged();
    }
    if (highlightUpdated || sourceChanged) {
        emit highlightChanged();
    }
    emit displayChanged();
}

void PacketBytesController::clearFieldSelection()
{
    selectField(-1, 0, -1);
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
    const QByteArray &bytes = rawBytes();
    if (bytes.isEmpty()) {
        return QString();
    }
    if (fieldStart_ >= 0 && fieldLength_ > 0 && fieldStart_ < bytes.size()) {
        const qsizetype len = (std::min)(static_cast<qsizetype>(fieldLength_), bytes.size() - fieldStart_);
        return QString::fromLatin1(bytes.mid(fieldStart_, len).toHex(' '));
    }
    return QString::fromLatin1(bytes.toHex(' '));
}
