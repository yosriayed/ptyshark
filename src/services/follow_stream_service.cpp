// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/follow_stream_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QVariantList>
#include <QVector>
#include <algorithm>
#include <cstring>

#include <epan/epan_dissect.h>
#include <epan/follow.h>
#include <epan/proto.h>
#include <epan/tap.h>
#include <epan/to_str.h>
#include <file.h>

namespace
{

constexpr int kShutdownWaitMs = 1000;
constexpr qsizetype kMaxWorkerStdoutBytes = 32 * 1024 * 1024;
constexpr qsizetype kMaxWorkerStderrBytes = 4096;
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

} // namespace

FollowStreamService::FollowStreamService(QObject *parent) : QObject(parent) {}

void FollowStreamService::shutdown()
{
    stopFollowWorker();
    for (auto *process : findChildren<QProcess *>(QStringLiteral("followWorker"), Qt::FindDirectChildrenOnly)) {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(kShutdownWaitMs);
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
    cachedStreams_.clear();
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
    followCacheHasFormat_ = false;
    followCachedResult_.clear();
}

void FollowStreamService::closeFollowStream()
{
    stopFollowWorker();
    clearFollowStreamCache();
    followProtocol_.clear();
    activeFollowProto_.clear();
}

namespace
{

int followerPriority(const QString &protoName)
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

} // namespace

QVector<StreamInfo> FollowStreamService::availableStreams(const capture_file *capture, int selectedRow,
                                                          int rowCount) const
{
    if (!capture || selectedRow < 0 || selectedRow >= rowCount || !capture->edt) {
        return {};
    }

    if (streamInfoCached_) {
        return cachedStreams_;
    }

    auto cacheAndReturn = [&](QVector<StreamInfo> list) -> QVector<StreamInfo> {
        streamInfoCached_ = true;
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

    CollectCtx ctx{capture, pi, {}};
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
            c->results.push_back(StreamInfo{
                QString::fromUtf8(shortName),
                sId,
                QString::fromUtf8(flt),
            });
            g_free(flt);
            return false;
        },
        &ctx);

    if (ctx.results.isEmpty() && capture->edt->tree) {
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

std::optional<StreamInfo> FollowStreamService::streamInfo(const capture_file *capture, int selectedRow, int rowCount,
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

QString FollowStreamService::selectedStream(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (const auto info = streamInfo(capture, selectedRow, rowCount)) {
        return info->filter;
    }
    return QString();
}

int FollowStreamService::selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (const auto info = streamInfo(capture, selectedRow, rowCount)) {
        return static_cast<int>(info->streamId);
    }
    return -1;
}

QString FollowStreamService::selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const
{
    if (const auto info = streamInfo(capture, selectedRow, rowCount)) {
        return info->protocol;
    }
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

QVariantMap FollowStreamService::makeExportError(const QString &error, bool exists)
{
    return {
        {QStringLiteral("ok"), false},
        {QStringLiteral("exists"), exists},
        {QStringLiteral("error"), error},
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
            if (error == QProcess::FailedToStart) {
                process->deleteLater();
            }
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
    activeRequestIsExport_ = false;
    if (followLoading_) {
        followLoading_ = false;
        emit followLoadingChanged();
    }
    if (exporting_) {
        exporting_ = false;
        emit exportingChanged();
    }
}

void FollowStreamService::finishFollowRequest(const QVariantMap &data)
{
    followRefreshing_ = false;
    activeRequestIsExport_ = false;
    if (followLoading_) {
        followLoading_ = false;
        emit followLoadingChanged();
    }
    emit followStreamReady(data);
}

void FollowStreamService::finishExportRequest(const QVariantMap &result)
{
    activeRequestIsExport_ = false;
    if (exporting_) {
        exporting_ = false;
        emit exportingChanged();
    }
    emit followExportReady(result);
}

void FollowStreamService::requestExportStream(const FollowStreamRequest &req, const QString &savePath,
                                              bool allowOverwrite)
{
    if (exporting_ || followLoading_ || followRefreshing_) {
        finishExportRequest(makeExportError(tr("Stream loader is busy")));
        return;
    }
    if (!req.initialized || req.busy || !req.capture || req.capture->state == FILE_CLOSED || !req.capture->filename) {
        finishExportRequest(makeExportError(tr("No capture is open")));
        return;
    }
    if (req.capture->count == 0) {
        finishExportRequest(makeExportError(tr("No packets captured yet")));
        return;
    }
    const QString trimmedPath = savePath.trimmed();
    if (trimmedPath.isEmpty()) {
        finishExportRequest(makeExportError(tr("Enter a destination file path")));
        return;
    }
    const QFileInfo fi(trimmedPath);
    if (fi.isDir()) {
        finishExportRequest(makeExportError(tr("Destination is a directory")));
        return;
    }
    if (!fi.dir().exists()) {
        finishExportRequest(makeExportError(tr("Parent directory does not exist: %1").arg(fi.dir().path())));
        return;
    }
    if (fi.exists() && !allowOverwrite) {
        finishExportRequest(makeExportError(tr("File already exists"), true));
        return;
    }

    const QString capturePath = QFileInfo(QString::fromUtf8(req.capture->filename)).absoluteFilePath();
    if (followWorker_ && followWorkerPath_ != capturePath) {
        stopFollowWorker();
    }

    unsigned stream = 0;
    if (!req.protocol.isEmpty()) {
        followProtocol_ = req.protocol;
    }
    if (req.streamIndex < 0 || followProtocol_.isEmpty()) {
        const auto info = streamInfo(req.capture, req.selectedRow, req.rowCount, req.protocol);
        if (!info.has_value()) {
            finishExportRequest(makeExportError(tr("No stream is available for this packet")));
            return;
        }
        followProtocol_ = info->protocol;
        stream = info->streamId;
    }
    if (req.streamIndex >= 0) {
        stream = static_cast<unsigned>(req.streamIndex);
    }

    const int requestId = ++followRequest_;
    activeRequestStreamId_ = static_cast<int>(stream);
    activeRequestIsLive_ = false;
    activeRequestIsExport_ = true;

    const QByteArray command = QJsonDocument(QJsonObject{
                                                 {QStringLiteral("request"), requestId},
                                                 {QStringLiteral("action"), QStringLiteral("export")},
                                                 {QStringLiteral("proto"), followProtocol_},
                                                 {QStringLiteral("stream"), static_cast<int>(stream)},
                                                 {QStringLiteral("direction"), static_cast<int>(req.direction)},
                                                 {QStringLiteral("format"), static_cast<int>(req.format)},
                                                 {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
                                                 {QStringLiteral("savePath"), fi.absoluteFilePath()},
                                                 {QStringLiteral("allowOverwrite"), allowOverwrite},
                                             })
                                   .toJson(QJsonDocument::Compact) +
                               '\n';

    dispatchWorkerCommand(req, capturePath, command, false, true);
}

void FollowStreamService::requestFollowStream(const FollowStreamRequest &req)
{
    const bool isLiveUpdate = (req.updateMode == Ptyshark::FollowUpdateMode::LiveRefresh);
    if (!Ptyshark::followDirectionFromInt(static_cast<int>(req.direction)).has_value() ||
        !Ptyshark::followFormatFromInt(static_cast<int>(req.format)).has_value()) {
        if (!isLiveUpdate) {
            finishFollowRequest(makeErrorPayload(tr("Invalid stream direction or format"), req.streamIndex, false));
        }
        return;
    }
    if (isLiveUpdate && (followLoading_ || followRefreshing_ || exporting_)) {
        return;
    }
    if (!isLiveUpdate && (followLoading_ || followRefreshing_ || exporting_)) {
        stopFollowWorker();
    }
    if (!req.initialized || req.busy || !req.capture || req.capture->state == FILE_CLOSED || !req.capture->filename) {
        if (!isLiveUpdate) {
            finishFollowRequest(makeErrorPayload(tr("No capture is open"), req.streamIndex, false));
        }
        return;
    }
    if (req.capture->count == 0) {
        if (!isLiveUpdate) {
            finishFollowRequest(makeErrorPayload(tr("No packets captured yet"), req.streamIndex, false));
        }
        return;
    }

    const QString capturePath = QFileInfo(QString::fromUtf8(req.capture->filename)).absoluteFilePath();
    if (followWorker_ && followWorkerPath_ != capturePath) {
        stopFollowWorker();
    }

    unsigned stream = 0;
    if (!req.protocol.isEmpty()) {
        followProtocol_ = req.protocol;
    }
    if (req.streamIndex < 0 || followProtocol_.isEmpty()) {
        const auto info = streamInfo(req.capture, req.selectedRow, req.rowCount, req.protocol);
        if (!info.has_value()) {
            if (!isLiveUpdate) {
                finishFollowRequest(
                    makeErrorPayload(tr("No stream is available for this packet"), req.streamIndex, false));
            }
            return;
        }
        followProtocol_ = info->protocol;
        stream = info->streamId;
    }
    if (req.streamIndex >= 0) {
        stream = static_cast<unsigned>(req.streamIndex);
    }

    const int maxLines = std::clamp(req.maxLines > 0 ? req.maxLines : kDefaultPreviewLines, 1, kMaxPreviewLinesCap);
    const int requestId = ++followRequest_;
    activeRequestStreamId_ = static_cast<int>(stream);
    activeRequestIsLive_ = isLiveUpdate;
    activeRequestIsExport_ = false;
    const QByteArray command = QJsonDocument(QJsonObject{
                                                 {QStringLiteral("request"), requestId},
                                                 {QStringLiteral("proto"), followProtocol_},
                                                 {QStringLiteral("stream"), static_cast<int>(stream)},
                                                 {QStringLiteral("direction"), static_cast<int>(req.direction)},
                                                 {QStringLiteral("format"), static_cast<int>(req.format)},
                                                 {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
                                                 {QStringLiteral("maxLines"), maxLines},
                                             })
                                   .toJson(QJsonDocument::Compact) +
                               '\n';

    dispatchWorkerCommand(req, capturePath, command, isLiveUpdate, false);
}

void FollowStreamService::dispatchWorkerCommand(const FollowStreamRequest &req, const QString &capturePath,
                                                const QByteArray &command, bool isLiveUpdate, bool isExport)
{
    auto reportWorkerFailure = [this](const QString &errText) {
        const bool wasExport = exporting_;
        const bool notifyFollow = followLoading_;
        const int errStreamId = activeRequestStreamId_;
        stopFollowWorker();
        if (wasExport) {
            finishExportRequest(makeExportError(errText));
        } else if (notifyFollow) {
            finishFollowRequest(makeErrorPayload(errText, errStreamId, false));
        } else {
            emit reportMessage(errText);
        }
    };

    if (isExport) {
        exporting_ = true;
        emit exportingChanged();
    } else if (isLiveUpdate) {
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
                reportWorkerFailure(tr("Failed to send stream request: %1").arg(followWorker_->errorString()));
            }
            return;
        }
        stopFollowWorker();
        activeRequestIsExport_ = isExport;
        if (isExport) {
            exporting_ = true;
            emit exportingChanged();
        } else if (isLiveUpdate) {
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
    const QStringList keys = environment.keys();
    for (const QString &key : keys) {
        if (key.startsWith(QStringLiteral("QMLTUI_RUNNER_")) || key == QStringLiteral("PTYSHARK_LOG")) {
            environment.remove(key);
        }
    }
    process->setProcessEnvironment(environment);

    connect(process, &QProcess::started, this, [this, process] {
        if (process != followWorker_ || pendingWorkerCommand_.isEmpty()) {
            return;
        }
        const QByteArray cmd = std::move(pendingWorkerCommand_);
        pendingWorkerCommand_.clear();
        if (process->write(cmd) != cmd.size()) {
            const QString message = process->errorString();
            const bool wasExport = exporting_;
            const bool notify = followLoading_;
            const int errStreamId = activeRequestStreamId_;
            stopFollowWorker();
            if (wasExport) {
                finishExportRequest(makeExportError(tr("Failed to send stream request: %1").arg(message)));
            } else if (notify) {
                finishFollowRequest(
                    makeErrorPayload(tr("Failed to send stream request: %1").arg(message), errStreamId, false));
            }
        }
    });

    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        if (process != followWorker_) {
            return;
        }
        followWorkerError_ = (followWorkerError_ + process->readAllStandardError()).right(kMaxWorkerStderrBytes);
    });

    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        if (process != followWorker_) {
            return;
        }
        followWorkerOutput_ += process->readAllStandardOutput();
        if (followWorkerOutput_.size() > kMaxWorkerStdoutBytes) {
            const bool wasExport = exporting_;
            const bool notify = followLoading_;
            const int errStreamId = activeRequestStreamId_;
            stopFollowWorker();
            if (wasExport) {
                finishExportRequest(makeExportError(tr("Stream response is too large")));
            } else if (notify) {
                finishFollowRequest(makeErrorPayload(tr("Stream response is too large"), errStreamId, false));
            } else {
                emit reportMessage(tr("Stream response is too large"));
            }
            return;
        }
        qsizetype newline = -1;
        while ((newline = followWorkerOutput_.indexOf('\n')) >= 0) {
            const QByteArray message = followWorkerOutput_.left(newline);
            followWorkerOutput_.remove(0, newline + 1);
            const auto document = QJsonDocument::fromJson(message);
            if (!document.isObject()) {
                const bool wasExport = exporting_;
                const bool notify = followLoading_;
                const int errStreamId = activeRequestStreamId_;
                stopFollowWorker();
                if (wasExport) {
                    finishExportRequest(makeExportError(tr("Invalid stream response")));
                } else if (notify) {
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
                const bool wasExport = exporting_;
                const bool notify = followLoading_;
                const int errStreamId = activeRequestStreamId_;
                stopFollowWorker();
                if (wasExport) {
                    finishExportRequest(makeExportError(tr("Malformed stream response")));
                } else if (notify) {
                    finishFollowRequest(makeErrorPayload(tr("Malformed stream response"), errStreamId, false));
                } else {
                    emit reportMessage(tr("Malformed stream response"));
                }
                return;
            }
            if (reqVal.toInt(-1) == followRequest_) {
                QVariantMap payload = dataVal.toObject().toVariantMap();
                if (response.value(QStringLiteral("action")).toString() == QLatin1String("export")) {
                    finishExportRequest(payload);
                } else {
                    if (!payload.contains(QStringLiteral("streamId"))) {
                        payload[QStringLiteral("streamId")] = activeRequestStreamId_;
                    }
                    payload[QStringLiteral("isLiveUpdate")] = activeRequestIsLive_;
                    finishFollowRequest(payload);
                }
            }
        }
    });

    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (process != followWorker_) {
            return;
        }
        if (error != QProcess::FailedToStart && error != QProcess::WriteError && error != QProcess::ReadError &&
            error != QProcess::Timedout) {
            return;
        }
        const QString message = process->errorString();
        const bool wasExport = exporting_;
        const bool notify = followLoading_;
        const int errStreamId = activeRequestStreamId_;
        stopFollowWorker();
        const QString errText = (error == QProcess::FailedToStart)
                                    ? tr("Unable to start stream loader: %1").arg(message)
                                    : tr("Stream loader I/O error: %1").arg(message);
        if (wasExport) {
            finishExportRequest(makeExportError(errText));
        } else if (notify) {
            finishFollowRequest(makeErrorPayload(errText, errStreamId, false));
        } else {
            emit reportMessage(errText);
        }
    });

    connect(process, &QProcess::finished, this, [this, process](int, QProcess::ExitStatus) {
        if (process != followWorker_) {
            return;
        }
        const bool wasExport = exporting_;
        const bool pending = followLoading_;
        const int errStreamId = activeRequestStreamId_;
        const QString error = QString::fromUtf8(followWorkerError_).trimmed();
        stopFollowWorker();
        if (wasExport) {
            finishExportRequest(
                makeExportError(error.isEmpty() ? tr("Stream loader exited before completing export") : error));
        } else if (pending) {
            finishFollowRequest(
                makeErrorPayload(error.isEmpty() ? tr("Stream loader exited before completing the request") : error,
                                 errStreamId, false));
        } else if (!error.isEmpty()) {
            emit reportMessage(error);
        }
    });

    const QByteArray source = QJsonDocument(QJsonObject{
                                                {QStringLiteral("path"), capturePath},
                                                {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
                                            })
                                  .toJson(QJsonDocument::Compact);
    process->start(QCoreApplication::applicationFilePath(),
                   {QStringLiteral("--follow-worker"), QString::fromUtf8(source)});
}

bool FollowStreamService::ensureStreamTapped(const FollowStreamRequest &req, QString &outProto, unsigned &outStreamNum,
                                             unsigned &outStreamCount, QString &outFilter, QString &outError)
{
    if (!req.initialized || req.busy || !req.capture || req.capture->state == FILE_CLOSED) {
        return false;
    }

    if (!Ptyshark::followDirectionFromInt(static_cast<int>(req.direction)).has_value() ||
        !Ptyshark::followFormatFromInt(static_cast<int>(req.format)).has_value()) {
        outError = tr("Invalid stream direction or format");
        return false;
    }

    if (!req.protocol.isEmpty()) {
        activeFollowProto_ = req.protocol;
    }

    QString proto;
    unsigned stream_num = 0;
    const unsigned sub_stream_num = 0;
    QString filter;

    if (req.streamIndex < 0) {
        const auto info = streamInfo(req.capture, req.selectedRow, req.rowCount);
        if (!info.has_value()) {
            return false;
        }
        proto = info->protocol;
        stream_num = info->streamId;
        filter = info->filter;
        activeFollowProto_ = proto;
    } else {
        proto = activeFollowProto_;
        if (proto.isEmpty()) {
            if (const auto info = streamInfo(req.capture, req.selectedRow, req.rowCount)) {
                proto = info->protocol;
            } else {
                proto = QStringLiteral("TCP");
            }
            activeFollowProto_ = proto;
        }
        stream_num = static_cast<unsigned>(req.streamIndex);
    }

    register_follow_t *follower = get_follow_by_name(proto.toUtf8().constData());
    if (!follower) {
        follower = get_follow_by_name("TCP");
        if (!follower) {
            return false;
        }
        proto = QStringLiteral("TCP");
    }

    follow_stream_count_func streamCountFunc = get_follow_stream_count_func(follower);
    const unsigned streamCount = streamCountFunc ? streamCountFunc() : 0;
    if (streamCount > 0 && stream_num >= streamCount) {
        stream_num = streamCount - 1;
    }

    if (req.streamIndex >= 0 || filter.isEmpty()) {
        follow_index_filter_func indexFunc = get_follow_index_func(follower);
        if (indexFunc) {
            char *flt = indexFunc(stream_num, sub_stream_num);
            if (flt) {
                filter = QString::fromUtf8(flt);
                g_free(flt);
            }
        }
        if (filter.isEmpty()) {
            filter = QStringLiteral("%1.stream eq %2").arg(proto.toLower()).arg(stream_num);
        }
    }

    const bool needRetap = !followInfoValid_ || (followCachedProto_ != proto) || (followCachedStreamNum_ != stream_num);
    if (needRetap) {
        if (followInfoValid_) {
            follow_reset_stream(&follow_info_);
            followInfoValid_ = false;
        }

        std::memset(&follow_info_, 0, sizeof(follow_info_));
        follow_info_.stream_id = stream_num;
        follow_sub_stream_id_func subStreamFunc = get_follow_sub_stream_id_func(follower);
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
            outError = QStringLiteral("Tap error: ") + QString::fromUtf8(err_str->str);
            g_string_free(err_str, TRUE);
            emit reportMessage(outError);
            return false;
        }

        const cf_read_status_t retapStatus = cf_retap_packets(req.capture);
        remove_tap_listener(&follow_info_);
        if (retapStatus != CF_READ_OK) {
            follow_reset_stream(&follow_info_);
            followCachedResult_.clear();
            outError = QStringLiteral("Unable to finish following stream");
            emit reportMessage(outError);
            return false;
        }
        followInfoValid_ = true;
        followCachedProto_ = proto;
        followCachedStreamNum_ = stream_num;
        followCacheHasFormat_ = false;
    }

    outProto = proto;
    outStreamNum = stream_num;
    outStreamCount = streamCount;
    outFilter = filter;
    return true;
}

QVariantMap FollowStreamService::followStreamData(const FollowStreamRequest &req)
{
    QVariantMap result;
    result[QStringLiteral("valid")] = false;

    QString proto;
    unsigned stream_num = 0;
    unsigned streamCount = 0;
    QString filter;
    QString tapError;
    if (!ensureStreamTapped(req, proto, stream_num, streamCount, filter, tapError)) {
        if (!tapError.isEmpty()) {
            result[QStringLiteral("error")] = tapError;
        }
        return result;
    }

    const int maxLines = std::clamp(req.maxLines > 0 ? req.maxLines : kDefaultPreviewLines, 1, kMaxPreviewLinesCap);
    if (followCacheHasFormat_ && followCachedProto_ == proto && followCachedStreamNum_ == stream_num &&
        followCachedDirection_ == req.direction && followCachedFormat_ == req.format &&
        followCachedMaxLines_ == maxLines && !followCachedResult_.isEmpty()) {
        return followCachedResult_;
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

    const qulonglong clientBytes = static_cast<qulonglong>(follow_info_.bytes_written[0]);
    const qulonglong serverBytes = static_cast<qulonglong>(follow_info_.bytes_written[1]);
    const qulonglong totalBytes = clientBytes + serverBytes;

    QVariantList lines;
    uint32_t global_pos = 0;
    bool truncated = false;

    for (GList *cur = g_list_last(follow_info_.payload); cur != nullptr; cur = g_list_previous(cur)) {
        if (lines.size() >= maxLines) {
            truncated = true;
            break;
        }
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
                if (lines.size() >= maxLines) {
                    truncated = true;
                    break;
                }
                QString line;
                line.reserve(kAsciiWrapColumn);
                while (offset < rec->data->len && data[offset] != '\n' && line.size() < kAsciiWrapColumn) {
                    const unsigned char c = data[offset++];
                    line += QLatin1Char(c == '\r' || c == '\t' || (c >= 32 && c <= 126) ? static_cast<char>(c) : '.');
                }
                if (offset < rec->data->len && data[offset] == '\r' &&
                    (offset + 1 == rec->data->len || data[offset + 1] == '\n')) {
                    ++offset;
                } else if (offset == rec->data->len || data[offset] == '\n') {
                    if (line.endsWith(QLatin1Char('\r'))) {
                        line.chop(1);
                    }
                }
                if (offset < rec->data->len && data[offset] == '\n') {
                    ++offset;
                }

                QVariantMap item;
                item[QStringLiteral("text")] = line;
                item[QStringLiteral("isServer")] = rec->is_server;
                item[QStringLiteral("packet")] = rec->packet_num;
                lines.append(item);
            } while (offset < rec->data->len);
        }
    }

    if (lines.isEmpty()) {
        QVariantMap item;
        item[QStringLiteral("text")] = QStringLiteral("[No payload data in this stream]");
        item[QStringLiteral("isServer")] = false;
        item[QStringLiteral("packet")] = 0;
        lines.append(item);
    } else if (truncated) {
        QVariantMap item;
        item[QStringLiteral("text")] = QStringLiteral("[Stream truncated at %1 lines...]").arg(maxLines);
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
    result[QStringLiteral("truncated")] = truncated;
    result[QStringLiteral("maxLines")] = maxLines;
    result[QStringLiteral("lines")] = lines;

    followCachedDirection_ = req.direction;
    followCachedFormat_ = req.format;
    followCachedMaxLines_ = maxLines;
    followCacheHasFormat_ = true;
    followCachedResult_ = result;

    return result;
}

QVariantMap FollowStreamService::exportFollowStream(const FollowStreamRequest &req, const QString &savePath,
                                                    bool allowOverwrite)
{
    const QString trimmedPath = savePath.trimmed();
    if (trimmedPath.isEmpty()) {
        return makeExportError(tr("Enter a destination file path"));
    }
    const QFileInfo fi(trimmedPath);
    if (fi.isDir()) {
        return makeExportError(tr("Destination is a directory"));
    }
    if (!fi.dir().exists()) {
        return makeExportError(tr("Parent directory does not exist: %1").arg(fi.dir().path()));
    }
    if (fi.exists() && !allowOverwrite) {
        return makeExportError(tr("File already exists"), true);
    }

    QString proto;
    unsigned stream_num = 0;
    unsigned streamCount = 0;
    QString filter;
    QString tapError;
    if (!ensureStreamTapped(req, proto, stream_num, streamCount, filter, tapError)) {
        return makeExportError(tapError.isEmpty() ? tr("No stream data available") : tapError);
    }

    const QString absPath = fi.absoluteFilePath();
    QSaveFile out(absPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return makeExportError(tr("Unable to open %1 for writing: %2").arg(fi.fileName(), out.errorString()));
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
                    return makeExportError(tr("Failed while writing %1: %2").arg(fi.fileName(), out.errorString()));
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
                    return makeExportError(tr("Failed while writing %1: %2").arg(fi.fileName(), out.errorString()));
                }
                bytesWritten += w;
            }
        }
    }

    if (!out.commit()) {
        return makeExportError(tr("Failed to finalize %1: %2").arg(fi.fileName(), out.errorString()));
    }

    const QString successMsg = tr("Exported %1 to %2").arg(Ptyshark::formatByteSize(bytesWritten), fi.fileName());
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("exists"), false},
        {QStringLiteral("path"), absPath},
        {QStringLiteral("bytes"), bytesWritten},
        {QStringLiteral("lines"), linesWritten},
        {QStringLiteral("message"), successMsg},
    };
}
