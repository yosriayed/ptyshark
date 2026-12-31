// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/stream_discovery.h"

#include <algorithm>
#include <cstring>

#include <epan/epan_dissect.h>
#include <epan/follow.h>
#include <epan/proto.h>

int StreamDiscovery::followerPriority(const QString &protoName)
{
    const QString upper = protoName.toUpper();
    if (upper == QLatin1String("HTTP2") || upper == QLatin1String("HTTP/2")) {
        return 10;
    }
    if (upper == QLatin1String("HTTP")) {
        return 20;
    }
    if (upper == QLatin1String("WEBSOCKET")) {
        return 25;
    }
    if (upper == QLatin1String("TLS") || upper == QLatin1String("SSL")) {
        return 30;
    }
    if (upper == QLatin1String("QUIC")) {
        return 40;
    }
    if (upper == QLatin1String("SIP")) {
        return 45;
    }
    if (upper == QLatin1String("TCP")) {
        return 80;
    }
    if (upper == QLatin1String("UDP")) {
        return 85;
    }
    if (upper == QLatin1String("DCCP")) {
        return 90;
    }
    return 50;
}

void StreamDiscovery::invalidateCache()
{
    streamInfoCached_ = false;
    streamCacheKey_ = {};
    cachedStreams_.clear();
}

QVector<StreamInfo> StreamDiscovery::availableStreams(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (!capture || selectedRow < 0 || selectedRow >= rowCount || !capture->edt) {
        return {};
    }

    const StreamCacheKey key = {
        capture,
        capture->edt,
        capture->current_frame ? capture->current_frame->num : 0u,
    };
    if (streamInfoCached_ && streamCacheKey_ == key) {
        return cachedStreams_;
    }

    auto cacheAndReturn = [&](QVector<StreamInfo> list) -> QVector<StreamInfo> {
        streamInfoCached_ = true;
        streamCacheKey_ = key;
        cachedStreams_ = std::move(list);
        return cachedStreams_;
    };

    packet_info *pi = &capture->edt->pi;
    if (!pi || !pi->layers) {
        return cacheAndReturn({});
    }

    struct CollectCtx {
        const capture_file *capture = nullptr;
        packet_info *pi = nullptr;
        QVector<StreamInfo> results;
    };

    CollectCtx ctx = {capture, pi, {}};
    follow_iterate_followers(
        [](const void *key, void *value, void *userData) -> bool {
            auto *c = static_cast<CollectCtx *>(userData);
            const char *shortName = static_cast<const char *>(key);
            auto *follower = static_cast<register_follow_t *>(value);
            if (!shortName || !follower) {
                return false;
            }
            const int protoId = get_follow_proto_id(follower);
            const char *filterName = proto_get_protocol_filter_name(protoId);
            if (!filterName || !proto_is_frame_protocol(c->pi->layers, filterName)) {
                return false;
            }
            follow_conv_filter_func convFunc = get_follow_conv_func(follower);
            if (!convFunc) {
                return false;
            }
            unsigned sId = 0;
            unsigned subId = 0;
            char *flt = convFunc(c->capture->edt, c->pi, &sId, &subId);
            if (!flt) {
                return false;
            }
            const bool hasSub = get_follow_sub_stream_id_func(follower) != nullptr;
            c->results.push_back(StreamInfo{
                QString::fromUtf8(shortName),
                sId,
                QString::fromUtf8(flt),
                hasSub,
                hasSub ? subId : 0u,
            });
            g_free(flt);
            return false;
        },
        &ctx);

    if (ctx.results.isEmpty() && capture->edt->tree &&
        (proto_is_frame_protocol(pi->layers, "tcp") || proto_is_frame_protocol(pi->layers, "udp"))) {
        QVector<proto_node *> stack;
        if (capture->edt->tree->first_child) {
            stack.push_back(capture->edt->tree->first_child);
        }
        while (!stack.isEmpty()) {
            proto_node *curr = stack.takeLast();
            if (curr->next) {
                stack.push_back(curr->next);
            }
            if (curr->finfo && curr->finfo->hfinfo && curr->finfo->hfinfo->abbrev) {
                const char *abbrev = curr->finfo->hfinfo->abbrev;
                if (std::strcmp(abbrev, "tcp.stream") == 0) {
                    const unsigned id = static_cast<unsigned>(fvalue_get_uinteger(curr->finfo->value));
                    ctx.results.push_back(
                        StreamInfo{QStringLiteral("TCP"), id, QStringLiteral("tcp.stream eq %1").arg(id)});
                    break;
                }
                if (std::strcmp(abbrev, "udp.stream") == 0) {
                    const unsigned id = static_cast<unsigned>(fvalue_get_uinteger(curr->finfo->value));
                    ctx.results.push_back(
                        StreamInfo{QStringLiteral("UDP"), id, QStringLiteral("udp.stream eq %1").arg(id)});
                    break;
                }
            }
            if (curr->first_child) {
                stack.push_back(curr->first_child);
            }
        }
    }

    std::stable_sort(ctx.results.begin(), ctx.results.end(), [](const StreamInfo &a, const StreamInfo &b) {
        const int pa = followerPriority(a.protocol);
        const int pb = followerPriority(b.protocol);
        if (pa != pb) {
            return pa < pb;
        }
        return a.protocol.compare(b.protocol, Qt::CaseInsensitive) < 0;
    });

    return cacheAndReturn(std::move(ctx.results));
}

std::optional<StreamInfo> StreamDiscovery::streamInfo(const capture_file *capture, int selectedRow, int rowCount,
                                                      const QString &preferredProtocol) const
{
    const QVector<StreamInfo> streams = availableStreams(capture, selectedRow, rowCount);
    if (streams.isEmpty()) {
        return std::nullopt;
    }
    if (!preferredProtocol.isEmpty()) {
        for (const auto &s : streams) {
            if (s.protocol.compare(preferredProtocol, Qt::CaseInsensitive) == 0) {
                return s;
            }
        }
    }
    return streams.first();
}

QString StreamDiscovery::selectedStream(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (const auto info = streamInfo(capture, selectedRow, rowCount)) {
        return info->filter;
    }
    return QString();
}

int StreamDiscovery::selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (const auto info = streamInfo(capture, selectedRow, rowCount)) {
        return static_cast<int>(info->streamId);
    }
    return -1;
}

QString StreamDiscovery::selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (const auto info = streamInfo(capture, selectedRow, rowCount)) {
        return info->protocol;
    }
    return QString();
}
