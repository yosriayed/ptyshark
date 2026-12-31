// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/follow_stream_engine.h"

#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <cstring>
#include <limits>

#include <epan/follow.h>
#include <epan/proto.h>
#include <epan/tap.h>
#include <epan/to_str.h>
#include <file.h>

namespace
{

constexpr int kAsciiWrapColumn = 120;

void formatHexLine(char *buf, uint32_t pos, const uint8_t *data, unsigned chunkLen)
{
    static constexpr char hexchars[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                          '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    static constexpr char upperHex[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                          '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
    char *p = buf;
    for (int shift = 28; shift >= 0; shift -= 4) {
        *p++ = upperHex[(pos >> shift) & 0x0f];
    }
    *p++ = ' ';
    *p++ = ' ';
    for (unsigned i = 0; i < 16; ++i) {
        if (i < chunkLen) {
            const unsigned char b = data[i];
            *p++ = hexchars[(b & 0xf0) >> 4];
            *p++ = hexchars[b & 0x0f];
            *p++ = ' ';
        } else {
            *p++ = ' ';
            *p++ = ' ';
            *p++ = ' ';
        }
        if (i == 7) {
            *p++ = ' ';
        }
    }
    *p++ = ' ';
    *p++ = '|';
    for (unsigned i = 0; i < chunkLen; ++i) {
        const unsigned char b = data[i];
        *p++ = (b >= 32 && b <= 126) ? static_cast<char>(b) : '.';
    }
    *p++ = '|';
    *p = '\0';
}

register_follow_t *findFollowerCaseInsensitive(const QString &proto, QString &canonicalNameOut)
{
    if (proto.isEmpty()) {
        return nullptr;
    }
    const QByteArray utf8 = proto.toUtf8();
    if (register_follow_t *exact = get_follow_by_name(utf8.constData())) {
        canonicalNameOut = proto;
        return exact;
    }

    struct MatchCtx {
        QString needle;
        register_follow_t *found = nullptr;
        QString canonical;
    };
    MatchCtx ctx = {proto, nullptr, {}};
    follow_iterate_followers(
        [](const void *key, void *value, void *userData) -> bool {
            auto *c = static_cast<MatchCtx *>(userData);
            const char *shortName = static_cast<const char *>(key);
            if (!shortName || !value) {
                return false;
            }
            const QString candidate = QString::fromUtf8(shortName);
            if (candidate.compare(c->needle, Qt::CaseInsensitive) == 0) {
                c->found = static_cast<register_follow_t *>(value);
                c->canonical = candidate;
                return true;
            }
            return false;
        },
        &ctx);
    if (ctx.found) {
        canonicalNameOut = ctx.canonical;
    }
    return ctx.found;
}

QString synthesizeFallbackFilter(register_follow_t *follower, const QString &proto, unsigned streamNum)
{
    const char *protoFilter = follower ? proto_get_protocol_filter_name(get_follow_proto_id(follower)) : nullptr;
    const QString filterPrefix =
        (protoFilter && protoFilter[0] != '\0') ? QString::fromUtf8(protoFilter) : proto.toLower();
    return QStringLiteral("%1.stream eq %2").arg(filterPrefix).arg(streamNum);
}

} // namespace

FollowStreamEngine::FollowStreamEngine(const StreamDiscovery *discovery) : discovery_(discovery) {}

FollowStreamEngine::~FollowStreamEngine()
{
    clearCache();
}

void FollowStreamEngine::invalidateFormattedCache()
{
    followCacheHasFormat_ = false;
    followCachedResult_ = std::nullopt;
}

void FollowStreamEngine::clearCache()
{
    if (tapListenerRegistered_) {
        remove_tap_listener(&follow_info_);
        tapListenerRegistered_ = false;
    }
    if (followInfoValid_) {
        follow_reset_stream(&follow_info_);
        followInfoValid_ = false;
    }
    std::memset(&follow_info_, 0, sizeof(follow_info_));
    followCachedProto_.clear();
    followCachedStreamNum_ = 0;
    followCachedHasSubStream_ = false;
    followCachedSubStreamNum_ = 0;
    followCacheHasFormat_ = false;
    followCachedResult_ = std::nullopt;
    activeFollowProto_.clear();
}

bool FollowStreamEngine::prepareInitialTailTap(const QString &protocol, unsigned streamIndex, qint64 subStreamIndex)
{
    QString proto;
    register_follow_t *follower = nullptr;
    if (protocol.isEmpty()) {
        follower = get_follow_by_name("TCP");
        proto = QStringLiteral("TCP");
    } else {
        follower = findFollowerCaseInsensitive(protocol, proto);
    }
    if (!follower) {
        return false;
    }

    follow_sub_stream_id_func subStreamFunc = get_follow_sub_stream_id_func(follower);
    if (subStreamFunc && subStreamIndex < 0) {
        return false;
    }
    const unsigned sub_stream_num = (subStreamFunc && subStreamIndex >= 0) ? static_cast<unsigned>(subStreamIndex) : 0u;
    QString filter;
    follow_index_filter_func indexFunc = get_follow_index_func(follower);
    if (indexFunc) {
        char *flt = indexFunc(streamIndex, sub_stream_num);
        if (flt) {
            filter = QString::fromUtf8(flt);
            g_free(flt);
        }
    }
    if (filter.isEmpty()) {
        filter = synthesizeFallbackFilter(follower, proto, streamIndex);
    }

    clearCache();
    follow_info_.stream_id = streamIndex;
    follow_info_.substream_id = subStreamFunc ? sub_stream_num : SUBSTREAM_UNUSED;
    follow_info_.show_stream = BOTH_HOSTS;

    const char *tap_name = get_follow_tap_string(follower);
    tap_packet_cb tap_handler = get_follow_tap_handler(follower);
    GString *err_str = register_tap_listener(
        tap_name, &follow_info_, filter.toUtf8().constData(), TL_REQUIRES_NOTHING,
        [](void *tap_data) {
            auto *fi = static_cast<follow_info_t *>(tap_data);
            follow_reset_stream(fi);
        },
        tap_handler, nullptr, nullptr);

    if (err_str != nullptr) {
        g_string_free(err_str, TRUE);
        std::memset(&follow_info_, 0, sizeof(follow_info_));
        return false;
    }

    tapListenerRegistered_ = true;
    followInfoValid_ = true;
    followCachedProto_ = proto;
    followCachedStreamNum_ = streamIndex;
    followCachedHasSubStream_ = (subStreamFunc != nullptr);
    followCachedSubStreamNum_ = sub_stream_num;
    followCacheHasFormat_ = false;
    followCachedResult_ = std::nullopt;
    return true;
}

bool FollowStreamEngine::ensureStreamTapped(const FollowStreamRequest &req, ResolvedStreamInfo &out, QString &outError)
{
    outError.clear();
    if (!req.initialized || req.busy || !req.capture || req.capture->state == FILE_CLOSED) {
        return false;
    }

    QString proto = req.protocol;
    unsigned stream_num = 0;
    unsigned sub_stream_num = 0;
    bool subStreamSpecified = false;
    QString filter;

    if (req.streamIndex < 0) {
        const auto info = discovery().streamInfo(req.capture, req.selectedRow, req.rowCount, req.protocol);
        if (!info.has_value()) {
            return false;
        }
        proto = info->protocol;
        stream_num = info->streamId;
        filter = info->filter;
        if (req.subStreamIndex < 0 && info->hasSubStream) {
            sub_stream_num = info->subStreamId;
            subStreamSpecified = true;
        }
        activeFollowProto_ = proto;
    } else {
        if (proto.isEmpty()) {
            proto = activeFollowProto_;
        }
        if (proto.isEmpty()) {
            if (const auto info = discovery().streamInfo(req.capture, req.selectedRow, req.rowCount)) {
                proto = info->protocol;
            } else {
                proto = QStringLiteral("TCP");
            }
            activeFollowProto_ = proto;
        }
        stream_num = static_cast<unsigned>(req.streamIndex);
    }

    QString canonicalProto;
    register_follow_t *follower = nullptr;
    if (proto.isEmpty()) {
        follower = get_follow_by_name("TCP");
        canonicalProto = QStringLiteral("TCP");
    } else {
        follower = findFollowerCaseInsensitive(proto, canonicalProto);
    }
    if (!follower) {
        outError = QStringLiteral("Unknown follow protocol: %1").arg(proto);
        return false;
    }
    proto = canonicalProto;
    activeFollowProto_ = proto;

    follow_stream_count_func streamCountFunc = get_follow_stream_count_func(follower);
    const unsigned streamCount = streamCountFunc ? streamCountFunc() : 0;
    if (streamCount > 0 && stream_num >= streamCount) {
        stream_num = streamCount - 1;
    }

    follow_sub_stream_id_func subStreamFunc = get_follow_sub_stream_id_func(follower);
    const bool hasSub = (subStreamFunc != nullptr);
    bool canPrevSub = false;
    unsigned prevSubId = 0;
    bool canNextSub = false;
    unsigned nextSubId = 0;

    if (hasSub) {
        if (req.subStreamIndex >= 0) {
            const unsigned requestedSub = static_cast<unsigned>(req.subStreamIndex);
            unsigned resolved = requestedSub;
            if (subStreamFunc(stream_num, requestedSub, false, &resolved) ||
                subStreamFunc(stream_num, requestedSub, true, &resolved)) {
                sub_stream_num = resolved;
            } else {
                sub_stream_num = requestedSub;
            }
        } else if (!subStreamSpecified) {
            unsigned firstSub = 0;
            if (subStreamFunc(stream_num, 0, false, &firstSub)) {
                sub_stream_num = firstSub;
            } else {
                sub_stream_num = 0;
            }
        }

        if (sub_stream_num > 0) {
            canPrevSub = subStreamFunc(stream_num, sub_stream_num - 1, true, &prevSubId);
        }
        if (sub_stream_num < (std::numeric_limits<unsigned>::max)()) {
            canNextSub = subStreamFunc(stream_num, sub_stream_num + 1, false, &nextSubId);
        }
    } else {
        sub_stream_num = 0;
    }

    if (req.streamIndex >= 0 || (hasSub && req.subStreamIndex >= 0) || filter.isEmpty()) {
        follow_index_filter_func indexFunc = get_follow_index_func(follower);
        if (indexFunc) {
            char *flt = indexFunc(stream_num, sub_stream_num);
            if (flt) {
                filter = QString::fromUtf8(flt);
                g_free(flt);
            }
        }
        if (filter.isEmpty()) {
            filter = synthesizeFallbackFilter(follower, proto, stream_num);
        }
    }

    const bool needRetap = !followInfoValid_ || (followCachedProto_ != proto) ||
                           (followCachedStreamNum_ != stream_num) || (followCachedHasSubStream_ != hasSub) ||
                           (hasSub && followCachedSubStreamNum_ != sub_stream_num);
    if (needRetap) {
        if (tapListenerRegistered_) {
            remove_tap_listener(&follow_info_);
            tapListenerRegistered_ = false;
        }
        if (followInfoValid_) {
            follow_reset_stream(&follow_info_);
            followInfoValid_ = false;
        }

        std::memset(&follow_info_, 0, sizeof(follow_info_));
        follow_info_.stream_id = stream_num;
        follow_info_.substream_id = hasSub ? sub_stream_num : SUBSTREAM_UNUSED;
        follow_info_.show_stream = BOTH_HOSTS;

        const char *tap_name = get_follow_tap_string(follower);
        tap_packet_cb tap_handler = get_follow_tap_handler(follower);

        GString *err_str = register_tap_listener(
            tap_name, &follow_info_, filter.toUtf8().constData(), TL_REQUIRES_NOTHING,
            [](void *tap_data) {
                auto *fi = static_cast<follow_info_t *>(tap_data);
                follow_reset_stream(fi);
            },
            tap_handler, nullptr, nullptr);

        if (err_str != nullptr) {
            outError = QString::fromUtf8(err_str->str);
            g_string_free(err_str, TRUE);
            return false;
        }

        const cf_read_status_t retapStatus = cf_retap_packets(req.capture);
        if (retapStatus != CF_READ_OK) {
            remove_tap_listener(&follow_info_);
            follow_reset_stream(&follow_info_);
            std::memset(&follow_info_, 0, sizeof(follow_info_));
            outError = (retapStatus == CF_READ_ABORTED) ? QStringLiteral("Stream loading cancelled")
                                                        : QStringLiteral("Failed to read packets for stream");
            return false;
        }
        if (incrementalTailTap_) {
            tapListenerRegistered_ = true;
        } else {
            remove_tap_listener(&follow_info_);
        }

        followInfoValid_ = true;
        followCachedProto_ = proto;
        followCachedStreamNum_ = stream_num;
        followCachedHasSubStream_ = hasSub;
        followCachedSubStreamNum_ = sub_stream_num;
        followCacheHasFormat_ = false;
        followCachedResult_ = std::nullopt;
    }

    out.proto = proto;
    out.filter = filter;
    out.streamNum = stream_num;
    out.streamCount = streamCount;
    out.hasSubStream = hasSub;
    out.subStreamNum = sub_stream_num;
    out.canPrevSubStream = canPrevSub;
    out.prevSubStreamId = prevSubId;
    out.canNextSubStream = canNextSub;
    out.nextSubStreamId = nextSubId;
    return true;
}

FollowStreamPayload FollowStreamEngine::followStreamData(const FollowStreamRequest &req)
{
    FollowStreamPayload result;
    result.valid = false;
    result.streamId = req.streamIndex;

    ResolvedStreamInfo info;
    QString tapError;
    if (!ensureStreamTapped(req, info, tapError)) {
        if (!tapError.isEmpty()) {
            result.error = tapError;
        }
        return result;
    }

    const int maxLines = std::clamp(req.maxLines > 0 ? req.maxLines : FollowProtocol::kDefaultPreviewLines, 1,
                                    FollowProtocol::kMaxPreviewLinesCap);
    if (followCacheHasFormat_ && followCachedProto_ == info.proto && followCachedStreamNum_ == info.streamNum &&
        followCachedHasSubStream_ == info.hasSubStream &&
        (!info.hasSubStream || followCachedSubStreamNum_ == info.subStreamNum) &&
        followCachedDirection_ == req.direction && followCachedFormat_ == req.format &&
        followCachedMaxLines_ == maxLines && followCachedResult_.has_value()) {
        return *followCachedResult_;
    }

    char *c_addr = address_to_display(nullptr, &follow_info_.client_ip);
    char *s_addr = address_to_display(nullptr, &follow_info_.server_ip);
    QString clientEndpoint;
    QString serverEndpoint;
    if (c_addr) {
        clientEndpoint = (follow_info_.client_port > 0)
                             ? QStringLiteral("%1:%2").arg(QString::fromUtf8(c_addr)).arg(follow_info_.client_port)
                             : QString::fromUtf8(c_addr);
        wmem_free(nullptr, c_addr);
    }
    if (s_addr) {
        serverEndpoint = (follow_info_.server_port > 0)
                             ? QStringLiteral("%1:%2").arg(QString::fromUtf8(s_addr)).arg(follow_info_.server_port)
                             : QString::fromUtf8(s_addr);
        wmem_free(nullptr, s_addr);
    }

    const qint64 clientBytes = static_cast<qint64>(follow_info_.bytes_written[0]);
    const qint64 serverBytes = static_cast<qint64>(follow_info_.bytes_written[1]);
    const qint64 totalBytes = clientBytes + serverBytes;

    QVector<FollowStreamLine> lines;
    uint32_t global_pos = 0;
    bool truncated = false;

    for (GList *cur = g_list_last(follow_info_.payload); cur != nullptr; cur = g_list_previous(cur)) {
        auto *rec = static_cast<follow_record_t *>(cur->data);
        if (!rec || !rec->data || rec->data->len == 0) {
            continue;
        }

        if (req.direction == Ptyshark::FollowDirection::ClientToServer && rec->is_server) {
            continue;
        }
        if (req.direction == Ptyshark::FollowDirection::ServerToClient && !rec->is_server) {
            continue;
        }

        if (lines.size() >= maxLines) {
            truncated = true;
            break;
        }

        if (req.format == Ptyshark::FollowFormat::HexDump) {
            const auto *data = rec->data->data;
            const unsigned len = rec->data->len;

            for (unsigned offset = 0; offset < len; offset += 16) {
                if (lines.size() >= maxLines) {
                    truncated = true;
                    break;
                }
                char hexbuf[128];
                const uint32_t pos = global_pos + static_cast<uint32_t>(offset);
                const unsigned chunkLen = (std::min)(16u, len - offset);
                formatHexLine(hexbuf, pos, data + offset, chunkLen);

                lines.push_back(FollowStreamLine{
                    QString::fromLatin1(hexbuf),
                    rec->is_server != 0,
                    rec->packet_num,
                });
            }
            global_pos += len;
        } else {
            const auto *data = rec->data->data;
            const unsigned len = rec->data->len;
            unsigned offset = 0;
            while (offset < len) {
                if (lines.size() >= maxLines) {
                    truncated = true;
                    break;
                }
                QString line;
                line.reserve(kAsciiWrapColumn);
                while (offset < len && data[offset] != '\n' && line.size() < kAsciiWrapColumn) {
                    const unsigned char c = data[offset++];
                    if (c == '\r') {
                        if (offset == len || data[offset] == '\n') {
                            break;
                        }
                        line += QLatin1Char('.');
                    } else if (c == '\t' || (c >= 32 && c <= 126)) {
                        line += QLatin1Char(static_cast<char>(c));
                    } else {
                        line += QLatin1Char('.');
                    }
                }
                if (offset < len && data[offset] == '\r' && (offset + 1 == len || data[offset + 1] == '\n')) {
                    ++offset;
                }
                if (offset < len && data[offset] == '\n') {
                    ++offset;
                }

                lines.push_back(FollowStreamLine{
                    std::move(line),
                    rec->is_server != 0,
                    rec->packet_num,
                });
            }
        }
        if (truncated) {
            break;
        }
    }

    result.valid = true;
    result.proto = info.proto;
    result.streamId = static_cast<qint64>(info.streamNum);
    result.streamCount = static_cast<qint64>(info.streamCount);
    result.hasSubStream = info.hasSubStream;
    result.subStreamId = static_cast<qint64>(info.subStreamNum);
    result.canPrevSubStream = info.canPrevSubStream;
    result.canNextSubStream = info.canNextSubStream;
    result.prevSubStreamId = static_cast<qint64>(info.prevSubStreamId);
    result.nextSubStreamId = static_cast<qint64>(info.nextSubStreamId);
    result.filter = info.filter;
    result.clientEndpoint = clientEndpoint;
    result.serverEndpoint = serverEndpoint;
    result.clientBytes = clientBytes;
    result.serverBytes = serverBytes;
    result.totalBytes = totalBytes;
    result.truncated = truncated;
    result.maxLines = maxLines;
    result.lines = std::move(lines);

    followCachedDirection_ = req.direction;
    followCachedFormat_ = req.format;
    followCachedMaxLines_ = maxLines;
    followCacheHasFormat_ = true;
    followCachedResult_ = result;

    return result;
}

FollowExportResult FollowStreamEngine::exportFollowStream(const FollowStreamRequest &req, const QString &savePath,
                                                          bool allowOverwrite)
{
    QString absPath;
    FollowExportResult pathErr;
    if (!FollowProtocol::validateExportPath(req.capture, savePath, allowOverwrite, absPath, pathErr)) {
        return pathErr;
    }
    const QFileInfo fi(absPath);

    ResolvedStreamInfo info;
    QString tapError;
    if (!ensureStreamTapped(req, info, tapError)) {
        return FollowProtocol::makeExportError(tapError.isEmpty() ? QStringLiteral("No stream data available")
                                                                  : tapError);
    }

    QSaveFile out(absPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return FollowProtocol::makeExportError(
            QStringLiteral("Unable to open %1 for writing: %2").arg(fi.fileName(), out.errorString()));
    }

    qint64 bytesWritten = 0;
    qint64 linesWritten = 0;
    uint32_t global_pos = 0;

    for (GList *cur = g_list_last(follow_info_.payload); cur != nullptr; cur = g_list_previous(cur)) {
        auto *rec = static_cast<follow_record_t *>(cur->data);
        if (!rec || !rec->data) {
            continue;
        }
        if (req.direction == Ptyshark::FollowDirection::ClientToServer && rec->is_server) {
            continue;
        }
        if (req.direction == Ptyshark::FollowDirection::ServerToClient && !rec->is_server) {
            continue;
        }

        const auto *data = rec->data->data;
        const unsigned len = rec->data->len;
        if (req.format == Ptyshark::FollowFormat::HexDump) {
            for (unsigned offset = 0; offset < len; offset += 16) {
                char hexbuf[130];
                const uint32_t pos = global_pos + static_cast<uint32_t>(offset);
                const unsigned chunkLen = (std::min)(16u, len - offset);
                formatHexLine(hexbuf, pos, data + offset, chunkLen);
                const qsizetype lineLen = static_cast<qsizetype>(std::strlen(hexbuf));
                hexbuf[lineLen] = '\n';
                const qint64 w = out.write(hexbuf, lineLen + 1);
                if (w != lineLen + 1) {
                    out.cancelWriting();
                    return FollowProtocol::makeExportError(
                        QStringLiteral("Failed while writing %1: %2").arg(fi.fileName(), out.errorString()));
                }
                bytesWritten += w;
                ++linesWritten;
            }
            global_pos += len;
        } else {
            QByteArray chunk;
            chunk.reserve(static_cast<qsizetype>(len));
            for (unsigned i = 0; i < len; ++i) {
                const unsigned char c = data[i];
                if (c == '\n') {
                    ++linesWritten;
                }
                chunk.append((c == '\n' || c == '\r' || c == '\t' || (c >= 32 && c <= 126)) ? static_cast<char>(c)
                                                                                            : '.');
            }
            if (!chunk.isEmpty()) {
                const qint64 w = out.write(chunk);
                if (w != chunk.size()) {
                    out.cancelWriting();
                    return FollowProtocol::makeExportError(
                        QStringLiteral("Failed while writing %1: %2").arg(fi.fileName(), out.errorString()));
                }
                bytesWritten += w;
            }
        }
    }

    if (!out.commit()) {
        return FollowProtocol::makeExportError(
            QStringLiteral("Failed to finalize %1: %2").arg(fi.fileName(), out.errorString()));
    }

    const QString successMsg =
        QStringLiteral("Exported %1 to %2").arg(Ptyshark::formatByteSize(bytesWritten), fi.fileName());
    FollowExportResult result;
    result.ok = true;
    result.exists = false;
    result.path = absPath;
    result.bytes = bytesWritten;
    result.lines = linesWritten;
    result.message = successMsg;
    return result;
}
