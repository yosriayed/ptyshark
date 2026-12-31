// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QVector>
#include <cstdint>
#include <optional>

#include "services/follow_protocol.h"

class StreamDiscovery
{
public:
    StreamDiscovery() = default;
    ~StreamDiscovery() = default;

    StreamDiscovery(const StreamDiscovery &) = delete;
    StreamDiscovery &operator=(const StreamDiscovery &) = delete;
    StreamDiscovery(StreamDiscovery &&) = delete;
    StreamDiscovery &operator=(StreamDiscovery &&) = delete;

    QVector<StreamInfo> availableStreams(const capture_file *capture, int selectedRow, int rowCount) const;
    std::optional<StreamInfo> streamInfo(const capture_file *capture, int selectedRow, int rowCount,
                                         const QString &preferredProtocol = QString()) const;
    QString selectedStream(const capture_file *capture, int selectedRow, int rowCount) const;
    int selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const;
    QString selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const;

    void invalidateCache();

    static int followerPriority(const QString &protoName);

private:
    struct StreamCacheKey {
        const capture_file *capture = nullptr;
        const void *edt = nullptr;
        uint32_t frameNum = 0;

        bool operator==(const StreamCacheKey &other) const
        {
            return capture == other.capture && edt == other.edt && frameNum == other.frameNum;
        }
    };

    mutable bool streamInfoCached_ = false;
    mutable StreamCacheKey streamCacheKey_;
    mutable QVector<StreamInfo> cachedStreams_;
};
