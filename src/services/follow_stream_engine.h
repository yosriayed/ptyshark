// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <optional>

#include <config.h>
#include <epan/follow.h>

#include "services/follow_protocol.h"
#include "services/stream_discovery.h"

class FollowStreamEngine
{
public:
    explicit FollowStreamEngine(const StreamDiscovery *discovery = nullptr);
    ~FollowStreamEngine();

    FollowStreamEngine(const FollowStreamEngine &) = delete;
    FollowStreamEngine &operator=(const FollowStreamEngine &) = delete;
    FollowStreamEngine(FollowStreamEngine &&) = delete;
    FollowStreamEngine &operator=(FollowStreamEngine &&) = delete;

    void setIncrementalTailTap(bool enabled) { incrementalTailTap_ = enabled; }
    bool prepareInitialTailTap(const QString &protocol, unsigned streamIndex, qint64 subStreamIndex = -1);
    void invalidateFormattedCache();
    void clearCache();

    FollowStreamPayload followStreamData(const FollowStreamRequest &req);
    FollowExportResult exportFollowStream(const FollowStreamRequest &req, const QString &savePath, bool allowOverwrite);

private:
    struct ResolvedStreamInfo {
        QString proto;
        QString filter;
        unsigned streamNum = 0;
        unsigned streamCount = 0;
        bool hasSubStream = false;
        unsigned subStreamNum = 0;
        bool canPrevSubStream = false;
        unsigned prevSubStreamId = 0;
        bool canNextSubStream = false;
        unsigned nextSubStreamId = 0;
    };

    const StreamDiscovery &discovery() const { return discovery_ ? *discovery_ : fallbackDiscovery_; }
    bool ensureStreamTapped(const FollowStreamRequest &req, ResolvedStreamInfo &out, QString &outError);

    const StreamDiscovery *discovery_ = nullptr;
    StreamDiscovery fallbackDiscovery_;
    QString activeFollowProto_;

    follow_info_t follow_info_ = {};
    bool followInfoValid_ = false;
    bool incrementalTailTap_ = false;
    bool tapListenerRegistered_ = false;
    QString followCachedProto_;
    unsigned followCachedStreamNum_ = 0;
    bool followCachedHasSubStream_ = false;
    unsigned followCachedSubStreamNum_ = 0;
    Ptyshark::FollowDirection followCachedDirection_ = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat followCachedFormat_ = Ptyshark::FollowFormat::Ascii;
    int followCachedMaxLines_ = FollowProtocol::kDefaultPreviewLines;
    bool followCacheHasFormat_ = false;
    std::optional<FollowStreamPayload> followCachedResult_ = std::nullopt;
};
