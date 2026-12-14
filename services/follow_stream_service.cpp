// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "follow_stream_service.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <cstring>

#include <epan/tap.h>
#include <epan/to_str.h>
#include <epan/proto.h>
#include <epan/follow.h>
#include <epan/epan_dissect.h>
#include <file.h>

FollowStreamService::FollowStreamService(QObject *parent)
    : QObject(parent)
{
}

void FollowStreamService::shutdown()
{
    stopFollowWorker();
    for (auto *process : findChildren<QProcess *>(QStringLiteral("followWorker"), Qt::FindDirectChildrenOnly)) {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
        delete process;
    }
}

FollowStreamService::~FollowStreamService()
{
    shutdown();
    clearFollowStreamCache();
}

void FollowStreamService::invalidateStreamInfoCache()
{
    streamInfoCached_ = false;
    streamInfoValid_ = false;
    cachedStreamProto_.clear();
    cachedStreamId_ = 0;
    cachedStreamFilter_.clear();
}

void FollowStreamService::clearFollowStreamCache()
{
    if (followInfoValid_) {
        follow_reset_stream(&follow_info_);
        followInfoValid_ = false;
    }
    std::memset(&follow_info_, 0, sizeof(follow_info_));
    followCachedProto_.clear();
    followCachedStreamNum_ = 0;
    followCachedDirection_ = -1;
    followCachedFormat_ = -1;
    followCachedResult_.clear();
}

void FollowStreamService::closeFollowStream()
{
    stopFollowWorker();
    clearFollowStreamCache();
    followProtocol_.clear();
    activeFollowProto_.clear();
}

bool FollowStreamService::getStreamInfo(const capture_file *capture, int selectedRow, int rowCount,
                                        QString &proto, unsigned &streamId, QString &filter) const
{
    if (!capture || selectedRow < 0 || selectedRow >= rowCount || !capture->edt)
        return false;

    if (streamInfoCached_) {
        if (!streamInfoValid_) return false;
        proto = cachedStreamProto_;
        streamId = cachedStreamId_;
        filter = cachedStreamFilter_;
        activeFollowProto_ = proto;
        return true;
    }

    auto saveAndReturn = [&](bool ok) -> bool {
        streamInfoCached_ = true;
        streamInfoValid_ = ok;
        if (ok) {
            cachedStreamProto_ = proto;
            cachedStreamId_ = streamId;
            cachedStreamFilter_ = filter;
            activeFollowProto_ = proto;
        } else {
            cachedStreamProto_.clear();
            cachedStreamId_ = 0;
            cachedStreamFilter_.clear();
        }
        return ok;
    };

    packet_info *pi = &capture->edt->pi;
    if (!pi || !pi->layers)
        return saveAndReturn(false);

    auto checkFollower = [&](const char *followerName, const char *layerName) -> bool {
        if (!proto_is_frame_protocol(pi->layers, layerName))
            return false;
        register_follow_t *follower = get_follow_by_name(followerName);
        if (!follower)
            return false;
        follow_conv_filter_func convFunc = get_follow_conv_func(follower);
        if (!convFunc)
            return false;
        unsigned sId = 0, subId = 0;
        char *flt = convFunc(capture->edt, pi, &sId, &subId);
        if (flt) {
            proto = QString::fromUtf8(followerName);
            streamId = sId;
            filter = QString::fromUtf8(flt);
            g_free(flt);
            return true;
        }
        return false;
    };

    if (checkFollower("TCP", "tcp")) return saveAndReturn(true);
    if (checkFollower("UDP", "udp")) return saveAndReturn(true);
    if (checkFollower("QUIC", "quic")) return saveAndReturn(true);
    if (checkFollower("DCCP", "dccp")) return saveAndReturn(true);
    if (checkFollower("HTTP", "http")) return saveAndReturn(true);
    if (checkFollower("TLS", "tls")) return saveAndReturn(true);
    if (checkFollower("HTTP2", "http2")) return saveAndReturn(true);

    auto findInTree = [&](proto_node *rootChild) -> bool {
        QVector<proto_node *> stack;
        if (rootChild) stack.push_back(rootChild);
        while (!stack.isEmpty()) {
            proto_node *curr = stack.takeLast();
            if (curr->next) {
                stack.push_back(curr->next);
            }
            if (curr->finfo && curr->finfo->hfinfo && curr->finfo->hfinfo->abbrev) {
                const char *abbrev = curr->finfo->hfinfo->abbrev;
                if (std::strcmp(abbrev, "tcp.stream") == 0) {
                    proto = QStringLiteral("TCP");
                    streamId = static_cast<unsigned>(fvalue_get_uinteger(curr->finfo->value));
                    filter = QString("tcp.stream eq %1").arg(streamId);
                    return true;
                }
                if (std::strcmp(abbrev, "udp.stream") == 0) {
                    proto = QStringLiteral("UDP");
                    streamId = static_cast<unsigned>(fvalue_get_uinteger(curr->finfo->value));
                    filter = QString("udp.stream eq %1").arg(streamId);
                    return true;
                }
            }
            if (curr->first_child) {
                stack.push_back(curr->first_child);
            }
        }
        return false;
    };

    if (capture->edt->tree && findInTree(capture->edt->tree->first_child))
        return saveAndReturn(true);

    return saveAndReturn(false);
}

QString FollowStreamService::selectedStream(const capture_file *capture, int selectedRow, int rowCount) const
{
    QString proto, filter;
    unsigned streamId = 0;
    if (getStreamInfo(capture, selectedRow, rowCount, proto, streamId, filter))
        return filter;
    return QString();
}

int FollowStreamService::selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const
{
    QString proto, filter;
    unsigned streamId = 0;
    if (getStreamInfo(capture, selectedRow, rowCount, proto, streamId, filter))
        return static_cast<int>(streamId);
    return -1;
}

QString FollowStreamService::selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const
{
    QString proto, filter;
    unsigned streamId = 0;
    if (getStreamInfo(capture, selectedRow, rowCount, proto, streamId, filter))
        return proto;
    return QString();
}

QVariantMap FollowStreamService::makeErrorPayload(const QString &error, int streamId, bool isLiveUpdate)
{
    return {
        {QStringLiteral("valid"), false},
        {QStringLiteral("error"), error},
        {QStringLiteral("streamId"), streamId},
        {QStringLiteral("isLiveUpdate"), isLiveUpdate},
    };
}

void FollowStreamService::stopFollowWorker()
{
    ++followRequest_;
    if (auto *process = followWorker_) {
        followWorker_ = nullptr;
        disconnect(process, nullptr, this, nullptr);
        connect(process, &QProcess::finished, process, &QObject::deleteLater);
        connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) process->deleteLater();
        });
        if (process->state() == QProcess::NotRunning) {
            process->deleteLater();
        } else {
            connect(process, &QProcess::started, process, &QProcess::kill);
            process->kill();
        }
    }
    followWorkerPath_.clear();
    pendingWorkerCommand_.clear();
    followWorkerOutput_.clear();
    followWorkerError_.clear();
    followRefreshing_ = false;
    if (followLoading_) {
        followLoading_ = false;
        emit followLoadingChanged();
    }
}

void FollowStreamService::finishFollowRequest(const QVariantMap &data)
{
    followRefreshing_ = false;
    if (followLoading_) {
        followLoading_ = false;
        emit followLoadingChanged();
    }
    emit followStreamReady(data);
}

void FollowStreamService::requestFollowStream(capture_file *capture, int selectedRow, int rowCount,
                                             bool busy, bool initialized,
                                             int streamIndex, int direction, int format,
                                             bool isLiveUpdate)
{
    if (direction < 0 || direction > 2 || format < 0 || format > 1) {
        if (!isLiveUpdate) {
            finishFollowRequest(makeErrorPayload(tr("Invalid stream direction or format"), streamIndex, false));
        }
        return;
    }
    if (isLiveUpdate && (followLoading_ || followRefreshing_)) return;
    if (!isLiveUpdate && (followLoading_ || followRefreshing_)) stopFollowWorker();
    if (!initialized || busy || !capture || capture->state == FILE_CLOSED || !capture->filename) {
        if (!isLiveUpdate) {
            finishFollowRequest(makeErrorPayload(tr("No capture is open"), streamIndex, false));
        }
        return;
    }
    if (capture->count == 0) {
        if (!isLiveUpdate) {
            finishFollowRequest(makeErrorPayload(tr("No packets captured yet"), streamIndex, false));
        }
        return;
    }
    const QString capturePath = QFileInfo(QString::fromUtf8(capture->filename)).absoluteFilePath();
    if (followWorker_ && followWorkerPath_ != capturePath) {
        stopFollowWorker();
    }
    unsigned stream = 0;
    QString filter;
    if (streamIndex < 0 || followProtocol_.isEmpty()) {
        if (!getStreamInfo(capture, selectedRow, rowCount, followProtocol_, stream, filter)) {
            if (!isLiveUpdate) {
                finishFollowRequest(makeErrorPayload(tr("No stream is available for this packet"), streamIndex, false));
            }
            return;
        }
    }
    if (streamIndex >= 0) stream = static_cast<unsigned>(streamIndex);
    const int request = ++followRequest_;
    activeRequestStreamId_ = static_cast<int>(stream);
    activeRequestIsLive_ = isLiveUpdate;
    const QByteArray command = QJsonDocument(QJsonObject{
        {"request", request}, {"proto", followProtocol_}, {"stream", static_cast<int>(stream)},
        {"direction", direction}, {"format", format},
        {"frames", static_cast<qint64>(capture->count)}
    }).toJson(QJsonDocument::Compact) + '\n';
    if (isLiveUpdate) {
        followRefreshing_ = true;
    } else {
        followLoading_ = true;
        emit followLoadingChanged();
    }

    if (followWorker_) {
        if (followWorker_->state() == QProcess::Starting) {
            pendingWorkerCommand_ = command;
            return;
        }
        if (followWorker_->state() == QProcess::Running) {
            if (followWorker_->write(command) != command.size()) {
                const QString message = followWorker_->errorString();
                const bool notify = followLoading_;
                const int errStreamId = activeRequestStreamId_;
                stopFollowWorker();
                if (notify) {
                    finishFollowRequest(makeErrorPayload(
                        tr("Failed to send stream request: %1").arg(message), errStreamId, false));
                }
            }
            return;
        }
        stopFollowWorker();
        if (isLiveUpdate) {
            followRefreshing_ = true;
        } else {
            followLoading_ = true;
            emit followLoadingChanged();
        }
    }

    followWorkerOutput_.clear();
    followWorkerError_.clear();
    auto *process = new QProcess(this);
    process->setObjectName(QStringLiteral("followWorker"));
    followWorker_ = process;
    followWorkerPath_ = capturePath;
    pendingWorkerCommand_ = command;
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const auto &key : environment.keys()) {
        if (key.startsWith(QStringLiteral("QMLTUI_RUNNER_")) || key == QStringLiteral("WIRESHARK_TUI_LOG"))
            environment.remove(key);
    }
    process->setProcessEnvironment(environment);
    connect(process, &QProcess::started, this, [this, process] {
        if (process != followWorker_ || pendingWorkerCommand_.isEmpty()) return;
        const QByteArray cmd = std::move(pendingWorkerCommand_);
        pendingWorkerCommand_.clear();
        if (process->write(cmd) != cmd.size()) {
            const QString message = process->errorString();
            const bool notify = followLoading_;
            const int errStreamId = activeRequestStreamId_;
            stopFollowWorker();
            if (notify) {
                finishFollowRequest(makeErrorPayload(
                    tr("Failed to send stream request: %1").arg(message), errStreamId, false));
            }
        }
    });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        if (process != followWorker_) return;
        followWorkerError_ = (followWorkerError_ + process->readAllStandardError()).right(4096);
    });
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        if (process != followWorker_) return;
        followWorkerOutput_ += process->readAllStandardOutput();
        if (followWorkerOutput_.size() > 8 * 1024 * 1024) {
            const bool notify = followLoading_;
            const int errStreamId = activeRequestStreamId_;
            stopFollowWorker();
            if (notify) {
                finishFollowRequest(makeErrorPayload(tr("Stream response is too large"), errStreamId, false));
            } else {
                emit reportMessage(tr("Stream response is too large"));
            }
            return;
        }
        qsizetype newline;
        while ((newline = followWorkerOutput_.indexOf('\n')) >= 0) {
            const QByteArray message = followWorkerOutput_.left(newline);
            followWorkerOutput_.remove(0, newline + 1);
            const auto document = QJsonDocument::fromJson(message);
            if (!document.isObject()) {
                const bool notify = followLoading_;
                const int errStreamId = activeRequestStreamId_;
                stopFollowWorker();
                if (notify) {
                    finishFollowRequest(makeErrorPayload(tr("Invalid stream response"), errStreamId, false));
                } else {
                    emit reportMessage(tr("Invalid stream response"));
                }
                return;
            }
            const auto response = document.object();
            const QJsonValue reqVal = response.value(QStringLiteral("request"));
            const QJsonValue dataVal = response.value(QStringLiteral("data"));
            if (!reqVal.isDouble() || !dataVal.isObject()) {
                const bool notify = followLoading_;
                const int errStreamId = activeRequestStreamId_;
                stopFollowWorker();
                if (notify) {
                    finishFollowRequest(makeErrorPayload(tr("Malformed stream response"), errStreamId, false));
                } else {
                    emit reportMessage(tr("Malformed stream response"));
                }
                return;
            }
            if (reqVal.toInt(-1) == followRequest_) {
                QVariantMap payload = dataVal.toObject().toVariantMap();
                if (!payload.contains(QStringLiteral("streamId"))) {
                    payload[QStringLiteral("streamId")] = activeRequestStreamId_;
                }
                payload[QStringLiteral("isLiveUpdate")] = activeRequestIsLive_;
                finishFollowRequest(payload);
            }
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (process != followWorker_) return;
        if (error != QProcess::FailedToStart && error != QProcess::WriteError &&
            error != QProcess::ReadError && error != QProcess::Timedout) {
            return;
        }
        const QString message = process->errorString();
        const bool notify = followLoading_;
        const int errStreamId = activeRequestStreamId_;
        stopFollowWorker();
        const QString errText = (error == QProcess::FailedToStart)
            ? tr("Unable to start stream loader: %1").arg(message)
            : tr("Stream loader I/O error: %1").arg(message);
        if (notify) {
            finishFollowRequest(makeErrorPayload(errText, errStreamId, false));
        } else {
            emit reportMessage(errText);
        }
    });
    connect(process, &QProcess::finished, this, [this, process](int, QProcess::ExitStatus) {
        if (process != followWorker_) return;
        const bool pending = followLoading_;
        const int errStreamId = activeRequestStreamId_;
        const QString error = QString::fromUtf8(followWorkerError_).trimmed();
        stopFollowWorker();
        if (pending) {
            finishFollowRequest(makeErrorPayload(error.isEmpty()
                ? tr("Stream loader exited before completing the request") : error, errStreamId, false));
        } else if (!error.isEmpty()) {
            emit reportMessage(error);
        }
    });
    const QByteArray source = QJsonDocument(QJsonObject{
        {"path", capturePath},
        {"frames", static_cast<qint64>(capture->count)}
    }).toJson(QJsonDocument::Compact);
    process->start(QCoreApplication::applicationFilePath(),
                   {QStringLiteral("--follow-worker"), QString::fromUtf8(source)});
}

QVariantMap FollowStreamService::getFollowStreamData(capture_file *capture, int selectedRow, int rowCount,
                                                     bool busy, bool initialized,
                                                     int streamIndex, int direction, int format,
                                                     const QString &protocol)
{
    QVariantMap result;
    result[QStringLiteral("valid")] = false;

    if (!initialized || busy || !capture || capture->state == FILE_CLOSED)
        return result;

    if (direction < 0 || direction > 2 || format < 0 || format > 1) {
        result[QStringLiteral("error")] = tr("Invalid stream direction or format");
        return result;
    }

    if (!protocol.isEmpty()) activeFollowProto_ = protocol;

    QString proto;
    unsigned stream_num = 0;
    unsigned sub_stream_num = 0;
    QString filter;

    if (streamIndex < 0) {
        if (!getStreamInfo(capture, selectedRow, rowCount, proto, stream_num, filter)) {
            return result;
        }
        activeFollowProto_ = proto;
    } else {
        proto = activeFollowProto_;
        if (proto.isEmpty()) {
            unsigned sId = 0;
            QString flt;
            if (getStreamInfo(capture, selectedRow, rowCount, proto, sId, flt)) {
                activeFollowProto_ = proto;
            } else {
                proto = QStringLiteral("TCP");
                activeFollowProto_ = proto;
            }
        }
        stream_num = static_cast<unsigned>(streamIndex);
    }

    register_follow_t *follower = get_follow_by_name(proto.toUtf8().constData());
    if (!follower) {
        follower = get_follow_by_name("TCP");
        if (!follower)
            return result;
        proto = QStringLiteral("TCP");
    }

    follow_stream_count_func streamCountFunc = get_follow_stream_count_func(follower);
    unsigned streamCount = streamCountFunc ? streamCountFunc() : 0;
    if (streamCount > 0 && stream_num >= streamCount) {
        stream_num = streamCount - 1;
    }

    if (streamIndex >= 0 || filter.isEmpty()) {
        follow_index_filter_func indexFunc = get_follow_index_func(follower);
        if (indexFunc) {
            char *flt = indexFunc(stream_num, sub_stream_num);
            if (flt) {
                filter = QString::fromUtf8(flt);
                g_free(flt);
            }
        }
        if (filter.isEmpty()) {
            filter = QString("%1.stream eq %2").arg(proto.toLower()).arg(stream_num);
        }
    }

    const bool needRetap = !followInfoValid_ || (followCachedProto_ != proto) || (followCachedStreamNum_ != stream_num);
    if (!needRetap && followCachedDirection_ == direction && followCachedFormat_ == format && !followCachedResult_.isEmpty()) {
        return followCachedResult_;
    }

    if (needRetap) {
        if (followInfoValid_) {
            follow_reset_stream(&follow_info_);
            followInfoValid_ = false;
        }

        std::memset(&follow_info_, 0, sizeof(follow_info_));
        follow_info_.stream_id = stream_num;
        follow_sub_stream_id_func subStreamFunc = get_follow_sub_stream_id_func(follower);
        if (!subStreamFunc) {
            follow_info_.substream_id = SUBSTREAM_UNUSED;
        } else {
            follow_info_.substream_id = sub_stream_num;
        }
        follow_info_.show_stream = BOTH_HOSTS;

        const char *tap_name = get_follow_tap_string(follower);
        tap_packet_cb tap_handler = get_follow_tap_handler(follower);

        GString *err_str = register_tap_listener(
            tap_name,
            &follow_info_,
            filter.toUtf8().constData(),
            TL_REQUIRES_NOTHING,
            [](void *tap_data) {
                auto *fi = static_cast<follow_info_t *>(tap_data);
                follow_reset_stream(fi);
            },
            tap_handler,
            nullptr,
            nullptr
        );

        if (err_str != nullptr) {
            const QString errMsg = QStringLiteral("Tap error: ") + QString::fromUtf8(err_str->str);
            g_string_free(err_str, TRUE);
            result[QStringLiteral("error")] = errMsg;
            emit reportMessage(errMsg);
            return result;
        }

        const cf_read_status_t retapStatus = cf_retap_packets(capture);
        remove_tap_listener(&follow_info_);
        if (retapStatus != CF_READ_OK) {
            follow_reset_stream(&follow_info_);
            followCachedResult_.clear();
            const QString errMsg = QStringLiteral("Unable to finish following stream");
            result[QStringLiteral("error")] = errMsg;
            emit reportMessage(errMsg);
            return result;
        }
        followInfoValid_ = true;
        followCachedProto_ = proto;
        followCachedStreamNum_ = stream_num;
    }

    char *c_addr = address_to_display(nullptr, &follow_info_.client_ip);
    char *s_addr = address_to_display(nullptr, &follow_info_.server_ip);
    QString clientEndpoint;
    QString serverEndpoint;
    if (c_addr) {
        clientEndpoint = (follow_info_.client_port > 0) ?
            QStringLiteral("%1:%2").arg(QString::fromUtf8(c_addr)).arg(follow_info_.client_port) :
            QString::fromUtf8(c_addr);
        wmem_free(nullptr, c_addr);
    }
    if (s_addr) {
        serverEndpoint = (follow_info_.server_port > 0) ?
            QStringLiteral("%1:%2").arg(QString::fromUtf8(s_addr)).arg(follow_info_.server_port) :
            QString::fromUtf8(s_addr);
        wmem_free(nullptr, s_addr);
    }

    qulonglong clientBytes = static_cast<qulonglong>(follow_info_.bytes_written[0]);
    qulonglong serverBytes = static_cast<qulonglong>(follow_info_.bytes_written[1]);
    qulonglong totalBytes = clientBytes + serverBytes;

    QVariantList lines;
    uint32_t global_pos = 0;

    for (GList *cur = g_list_last(follow_info_.payload); cur != nullptr; cur = g_list_previous(cur)) {
        if (lines.size() >= 5000) break;
        auto *rec = static_cast<follow_record_t *>(cur->data);
        if (!rec || !rec->data) continue;

        if (direction == 1 && rec->is_server) continue;
        if (direction == 2 && !rec->is_server) continue;

        if (format == 1) {
            static const char hexchars[16] = {'0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'};
            static const char upperHex[16] = {'0','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F'};
            const unsigned char *data = (const unsigned char *)rec->data->data;
            int len = static_cast<int>(rec->data->len);

            for (int offset = 0; offset < len && lines.size() < 5000; offset += 16) {
                char hexbuf[128];
                char *p = hexbuf;
                const uint32_t pos = global_pos + static_cast<uint32_t>(offset);
                for (int shift = 28; shift >= 0; shift -= 4) {
                    *p++ = upperHex[(pos >> shift) & 0x0f];
                }
                *p++ = ' ';
                *p++ = ' ';
                int chunkLen = std::min(16, len - offset);
                for (int i = 0; i < 16; ++i) {
                    if (i < chunkLen) {
                        unsigned char b = data[offset + i];
                        *p++ = hexchars[(b & 0xf0) >> 4];
                        *p++ = hexchars[b & 0x0f];
                        *p++ = ' ';
                    } else {
                        *p++ = ' ';
                        *p++ = ' ';
                        *p++ = ' ';
                    }
                    if (i == 7) *p++ = ' ';
                }
                *p++ = ' ';
                *p++ = '|';
                for (int i = 0; i < chunkLen; ++i) {
                    unsigned char b = data[offset + i];
                    *p++ = (b >= 32 && b <= 126) ? static_cast<char>(b) : '.';
                }
                *p++ = '|';
                *p = '\0';

                QVariantMap item;
                item[QStringLiteral("text")] = QString::fromLatin1(hexbuf);
                item[QStringLiteral("isServer")] = rec->is_server;
                item[QStringLiteral("packet")] = rec->packet_num;
                lines.append(item);
            }
            global_pos += len;
        } else {
            const auto *data = rec->data->data;
            unsigned offset = 0;
            do {
                QString line;
                line.reserve(120);
                while (offset < rec->data->len && data[offset] != '\n' && line.size() < 120) {
                    const unsigned char c = data[offset++];
                    line += QLatin1Char(c == '\r' || c == '\t' || (c >= 32 && c <= 126)
                                       ? static_cast<char>(c) : '.');
                }
                if (offset < rec->data->len && data[offset] == '\r' &&
                    (offset + 1 == rec->data->len || data[offset + 1] == '\n')) {
                    ++offset;
                } else if (offset == rec->data->len || data[offset] == '\n') {
                    if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
                }
                if (offset < rec->data->len && data[offset] == '\n') {
                    ++offset;
                }

                QVariantMap item;
                item[QStringLiteral("text")] = line;
                item[QStringLiteral("isServer")] = rec->is_server;
                item[QStringLiteral("packet")] = rec->packet_num;
                lines.append(item);
            } while (offset < rec->data->len && lines.size() < 5000);
        }
    }

    if (lines.isEmpty()) {
        QVariantMap item;
        item[QStringLiteral("text")] = QStringLiteral("[No payload data in this stream]");
        item[QStringLiteral("isServer")] = false;
        item[QStringLiteral("packet")] = 0;
        lines.append(item);
    } else if (lines.size() >= 5000) {
        QVariantMap item;
        item[QStringLiteral("text")] = QStringLiteral("[Stream truncated at 5000 lines...]");
        item[QStringLiteral("isServer")] = false;
        item[QStringLiteral("packet")] = 0;
        lines.append(item);
    }

    result[QStringLiteral("valid")] = true;
    result[QStringLiteral("proto")] = proto;
    result[QStringLiteral("streamId")] = static_cast<int>(stream_num);
    result[QStringLiteral("streamCount")] = static_cast<int>(streamCount);
    result[QStringLiteral("filter")] = filter;
    result[QStringLiteral("clientEndpoint")] = clientEndpoint;
    result[QStringLiteral("serverEndpoint")] = serverEndpoint;
    result[QStringLiteral("clientBytes")] = clientBytes;
    result[QStringLiteral("serverBytes")] = serverBytes;
    result[QStringLiteral("totalBytes")] = totalBytes;
    result[QStringLiteral("lines")] = lines;

    followCachedDirection_ = direction;
    followCachedFormat_ = format;
    followCachedResult_ = result;

    return result;
}
