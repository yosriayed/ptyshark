// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/follow_stream_worker_client.h"
#include "services/stream_discovery.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <algorithm>

namespace
{

constexpr int kShutdownWaitMs = 1000;
constexpr int kStopGraceWaitMs = 100;
constexpr int kStopKillWaitMs = 100;
constexpr qsizetype kMaxWorkerStdoutBytes = 32 * 1024 * 1024;
constexpr qsizetype kMaxWorkerStderrBytes = 4096;

} // namespace

FollowStreamWorkerClient::FollowStreamWorkerClient(const StreamDiscovery *discovery, QObject *parent)
    : QObject(parent), discovery_(discovery)
{
    followWorkerIdleTimer_.setSingleShot(true);
    connect(&followWorkerIdleTimer_, &QTimer::timeout, this, [this]() {
        if (activeKind_ == ActiveRequestKind::None) {
            stopWorker();
        }
    });
}

FollowStreamWorkerClient::~FollowStreamWorkerClient()
{
    shutdown();
}

void FollowStreamWorkerClient::setIdleWorkerTimeout(std::chrono::milliseconds timeout)
{
    idleWorkerTimeout_ = (std::max)(std::chrono::milliseconds(0), timeout);
    if (idleWorkerTimeout_.count() == 0 && followWorkerIdleTimer_.isActive()) {
        followWorkerIdleTimer_.stop();
        if (activeKind_ == ActiveRequestKind::None) {
            stopWorker();
        }
    } else if (followWorkerIdleTimer_.isActive()) {
        followWorkerIdleTimer_.start(idleWorkerTimeout_);
    }
}

bool FollowStreamWorkerClient::hasLiveWorker() const
{
    return followWorker_ != nullptr && followWorker_->state() != QProcess::NotRunning;
}

void FollowStreamWorkerClient::shutdown()
{
    stopWorkerInternal(true);
    for (auto *process : findChildren<QProcess *>(QStringLiteral("followWorker"), Qt::FindDirectChildrenOnly)) {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(kShutdownWaitMs);
        }
        delete process;
    }
}

void FollowStreamWorkerClient::setActiveRequestKind(ActiveRequestKind kind)
{
    const bool prevLoading = followLoading();
    const bool prevExporting = exporting();
    activeKind_ = kind;
    if (followLoading() != prevLoading) {
        emit followLoadingChanged();
    }
    if (exporting() != prevExporting) {
        emit exportingChanged();
    }
}

void FollowStreamWorkerClient::stopWorker()
{
    stopWorkerInternal(false);
}

void FollowStreamWorkerClient::stopWorkerInternal(bool blocking)
{
    followWorkerIdleTimer_.stop();
    ++followRequest_;
    pendingLiveRefresh_ = false;
    if (auto *process = followWorker_) {
        followWorker_ = nullptr;
        disconnect(process, nullptr, this, nullptr);
        if (process->state() != QProcess::NotRunning) {
            process->closeWriteChannel();
            if (blocking) {
                if (!process->waitForFinished(kStopGraceWaitMs) && process->state() != QProcess::NotRunning) {
                    process->kill();
                    process->waitForFinished(kStopKillWaitMs);
                }
                delete process;
            } else {
                retiringWorkers_.erase(std::remove_if(retiringWorkers_.begin(), retiringWorkers_.end(),
                                                      [](const QPointer<QProcess> &p) { return p.isNull(); }),
                                       retiringWorkers_.end());
                retiringWorkers_.push_back(QPointer<QProcess>(process));
                connect(process, &QProcess::finished, process, &QObject::deleteLater);
                QPointer<QProcess> guard(process);
                QTimer::singleShot(kStopGraceWaitMs, process, [guard]() {
                    if (!guard) {
                        return;
                    }
                    if (guard->state() != QProcess::NotRunning) {
                        guard->kill();
                    } else {
                        guard->deleteLater();
                    }
                });
            }
        } else {
            if (blocking) {
                delete process;
            } else {
                process->deleteLater();
            }
        }
    }
    if (blocking) {
        for (const QPointer<QProcess> &retiring : retiringWorkers_) {
            if (!retiring) {
                continue;
            }
            disconnect(retiring, nullptr, nullptr, nullptr);
            if (retiring->state() != QProcess::NotRunning) {
                retiring->kill();
                retiring->waitForFinished(kStopKillWaitMs);
            }
            delete retiring.data();
        }
        retiringWorkers_.clear();
    }
    followWorkerPath_.clear();
    followProtocol_.clear();
    pendingWorkerCommand_.clear();
    followWorkerOutput_.clear();
    followWorkerError_.clear();
    setActiveRequestKind(ActiveRequestKind::None);
}

void FollowStreamWorkerClient::closeFollowStream()
{
    pendingLiveRefresh_ = false;
    const bool inFlight = (activeKind_ != ActiveRequestKind::None);
    const bool workerAlive = followWorker_ && followWorker_->state() == QProcess::Running;
    if (inFlight || !workerAlive || idleWorkerTimeout_.count() <= 0) {
        stopWorker();
    } else {
        ++followRequest_;
        followProtocol_.clear();
        followWorkerIdleTimer_.start(idleWorkerTimeout_);
    }
}

void FollowStreamWorkerClient::failActiveWorkerRequest(const QString &errText)
{
    const ActiveRequestKind failedKind = activeKind_;
    const qint64 errStreamId = activeRequestStreamId_;
    stopWorker();
    if (failedKind == ActiveRequestKind::Export) {
        finishExportRequest(FollowProtocol::makeExportError(errText));
    } else if (failedKind == ActiveRequestKind::FollowInitial) {
        finishFollowRequest(FollowProtocol::makeErrorPayload(errText, errStreamId, false));
    } else if (failedKind == ActiveRequestKind::FollowLive) {
        finishFollowRequest(FollowProtocol::makeErrorPayload(errText, errStreamId, true));
    } else if (!errText.isEmpty()) {
        emit reportMessage(errText);
    }
}

void FollowStreamWorkerClient::flushPendingLiveRefresh()
{
    if (pendingLiveRefresh_ && activeKind_ == ActiveRequestKind::None) {
        pendingLiveRefresh_ = false;
        emit liveRefreshRequested();
    }
}

void FollowStreamWorkerClient::finishFollowRequest(const FollowStreamPayload &data)
{
    setActiveRequestKind(ActiveRequestKind::None);
    emit followStreamReady(data);
    flushPendingLiveRefresh();
}

void FollowStreamWorkerClient::finishExportRequest(const FollowExportResult &result)
{
    setActiveRequestKind(ActiveRequestKind::None);
    emit followExportReady(result);
    flushPendingLiveRefresh();
}

void FollowStreamWorkerClient::requestExportStream(const FollowStreamRequest &req, const QString &savePath,
                                                   bool allowOverwrite)
{
    if (activeKind_ != ActiveRequestKind::None) {
        finishExportRequest(FollowProtocol::makeExportError(tr("Stream loader is busy")));
        return;
    }
    if (!req.initialized || req.busy || !req.capture || req.capture->state == FILE_CLOSED || !req.capture->filename) {
        finishExportRequest(FollowProtocol::makeExportError(tr("No capture is open")));
        return;
    }
    if (req.capture->count == 0) {
        finishExportRequest(FollowProtocol::makeExportError(tr("No packets captured yet")));
        return;
    }
    QString absSavePath;
    FollowExportResult pathErr;
    if (!FollowProtocol::validateExportPath(req.capture, savePath, allowOverwrite, absSavePath, pathErr)) {
        finishExportRequest(pathErr);
        return;
    }

    const QString capturePath = QFileInfo(QString::fromUtf8(req.capture->filename)).absoluteFilePath();
    if (followWorker_ && followWorkerPath_ != capturePath) {
        stopWorker();
    }

    qint64 stream = 0;
    qint64 subStream = req.subStreamIndex;
    QString proto = !req.protocol.isEmpty() ? req.protocol : followProtocol_;
    if (req.streamIndex < 0 || proto.isEmpty()) {
        const auto info = discovery_ ? discovery_->streamInfo(req.capture, req.selectedRow, req.rowCount, req.protocol)
                                     : std::optional<StreamInfo>{};
        if (!info.has_value()) {
            finishExportRequest(FollowProtocol::makeExportError(tr("No stream is available for this packet")));
            return;
        }
        proto = info->protocol;
        stream = static_cast<qint64>(info->streamId);
        if (subStream < 0 && info->hasSubStream) {
            subStream = static_cast<qint64>(info->subStreamId);
        }
    }
    if (req.streamIndex >= 0) {
        stream = req.streamIndex;
    }
    followProtocol_ = proto;

    const QJsonObject commandFields = {
        {QStringLiteral("action"), QStringLiteral("export")},
        {QStringLiteral("proto"), proto},
        {QStringLiteral("stream"), stream},
        {QStringLiteral("subStream"), subStream},
        {QStringLiteral("direction"), static_cast<int>(req.direction)},
        {QStringLiteral("format"), static_cast<int>(req.format)},
        {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
        {QStringLiteral("savePath"), absSavePath},
        {QStringLiteral("allowOverwrite"), allowOverwrite},
    };

    dispatchWorkerCommand(req, capturePath, commandFields, ActiveRequestKind::Export, stream);
}

void FollowStreamWorkerClient::requestFollowStream(const FollowStreamRequest &req)
{
    const bool isLiveUpdate = (req.updateMode == Ptyshark::FollowUpdateMode::LiveRefresh);
    if (!Ptyshark::followDirectionFromInt(static_cast<int>(req.direction)).has_value() ||
        !Ptyshark::followFormatFromInt(static_cast<int>(req.format)).has_value()) {
        if (!isLiveUpdate) {
            finishFollowRequest(
                FollowProtocol::makeErrorPayload(tr("Invalid stream direction or format"), req.streamIndex, false));
        }
        return;
    }
    if (isLiveUpdate && activeKind_ != ActiveRequestKind::None) {
        pendingLiveRefresh_ = true;
        return;
    }
    if (!isLiveUpdate) {
        pendingLiveRefresh_ = false;
        if (activeKind_ == ActiveRequestKind::Export) {
            return;
        }
        if (activeKind_ == ActiveRequestKind::FollowInitial) {
            stopWorker();
        } else if (activeKind_ == ActiveRequestKind::FollowLive) {
            if (!followWorker_ || followWorker_->state() != QProcess::Running) {
                stopWorker();
            } else {
                setActiveRequestKind(ActiveRequestKind::None);
            }
        }
    }
    if (!req.initialized || req.busy || !req.capture || req.capture->state == FILE_CLOSED || !req.capture->filename) {
        if (!isLiveUpdate) {
            finishFollowRequest(FollowProtocol::makeErrorPayload(tr("No capture is open"), req.streamIndex, false));
        }
        return;
    }
    if (req.capture->count == 0) {
        if (!isLiveUpdate) {
            finishFollowRequest(
                FollowProtocol::makeErrorPayload(tr("No packets captured yet"), req.streamIndex, false));
        }
        return;
    }

    const QString capturePath = QFileInfo(QString::fromUtf8(req.capture->filename)).absoluteFilePath();
    if (followWorker_ && followWorkerPath_ != capturePath) {
        stopWorker();
    }

    qint64 stream = 0;
    qint64 subStream = req.subStreamIndex;
    QString proto = !req.protocol.isEmpty() ? req.protocol : followProtocol_;
    if (req.streamIndex < 0 || proto.isEmpty()) {
        const auto info = discovery_ ? discovery_->streamInfo(req.capture, req.selectedRow, req.rowCount, req.protocol)
                                     : std::optional<StreamInfo>{};
        if (!info.has_value()) {
            if (!isLiveUpdate) {
                finishFollowRequest(FollowProtocol::makeErrorPayload(tr("No stream is available for this packet"),
                                                                     req.streamIndex, false));
            }
            return;
        }
        proto = info->protocol;
        stream = static_cast<qint64>(info->streamId);
        if (subStream < 0 && info->hasSubStream) {
            subStream = static_cast<qint64>(info->subStreamId);
        }
    }
    if (req.streamIndex >= 0) {
        stream = req.streamIndex;
    }
    followProtocol_ = proto;

    const int maxLines = std::clamp(req.maxLines > 0 ? req.maxLines : FollowProtocol::kDefaultPreviewLines, 1,
                                    FollowProtocol::kMaxPreviewLinesCap);
    const QJsonObject commandFields = {
        {QStringLiteral("proto"), proto},
        {QStringLiteral("stream"), stream},
        {QStringLiteral("subStream"), subStream},
        {QStringLiteral("direction"), static_cast<int>(req.direction)},
        {QStringLiteral("format"), static_cast<int>(req.format)},
        {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
        {QStringLiteral("maxLines"), maxLines},
    };

    dispatchWorkerCommand(req, capturePath, commandFields,
                          isLiveUpdate ? ActiveRequestKind::FollowLive : ActiveRequestKind::FollowInitial, stream);
}

void FollowStreamWorkerClient::dispatchWorkerCommand(const FollowStreamRequest &req, const QString &capturePath,
                                                     const QJsonObject &commandFields, ActiveRequestKind kind,
                                                     qint64 streamId)
{
    followWorkerIdleTimer_.stop();

    if (followWorker_ && followWorker_->state() == QProcess::NotRunning) {
        stopWorker();
    }

    const int requestId = ++followRequest_;
    activeRequestStreamId_ = streamId;
    setActiveRequestKind(kind);

    QJsonObject payload = commandFields;
    payload[QStringLiteral("request")] = requestId;
    const QByteArray command = QJsonDocument(payload).toJson(QJsonDocument::Compact) + '\n';

    if (followWorker_) {
        if (followWorker_->state() == QProcess::Starting) {
            const QByteArray initLine =
                QJsonDocument(QJsonObject{
                                  {QStringLiteral("action"), QStringLiteral("init")},
                                  {QStringLiteral("path"), capturePath},
                                  {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
                              })
                    .toJson(QJsonDocument::Compact) +
                '\n';
            pendingWorkerCommand_ = initLine + command;
            return;
        }
        if (followWorker_->state() == QProcess::Running) {
            followWorkerError_.clear();
            if (followWorker_->write(command) != command.size()) {
                failActiveWorkerRequest(tr("Failed to send stream request: %1").arg(followWorker_->errorString()));
            }
            return;
        }
    }

    followWorkerOutput_.clear();
    followWorkerError_.clear();
    auto *process = new QProcess(this);
    process->setObjectName(QStringLiteral("followWorker"));
    followWorker_ = process;
    followWorkerPath_ = capturePath;

    const QByteArray initLine = QJsonDocument(QJsonObject{
                                                  {QStringLiteral("action"), QStringLiteral("init")},
                                                  {QStringLiteral("path"), capturePath},
                                                  {QStringLiteral("frames"), static_cast<qint64>(req.capture->count)},
                                              })
                                    .toJson(QJsonDocument::Compact) +
                                '\n';
    pendingWorkerCommand_ = initLine + command;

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
            failActiveWorkerRequest(tr("Failed to send stream request: %1").arg(process->errorString()));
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
            failActiveWorkerRequest(tr("Stream response is too large"));
            return;
        }
        qsizetype newline = -1;
        while (process == followWorker_ && (newline = followWorkerOutput_.indexOf('\n')) >= 0) {
            const QByteArray message = followWorkerOutput_.left(newline);
            followWorkerOutput_.remove(0, newline + 1);
            const auto document = QJsonDocument::fromJson(message);
            if (!document.isObject()) {
                failActiveWorkerRequest(tr("Invalid stream response"));
                return;
            }
            const auto response = document.object();
            const QJsonValue reqVal = response.value(QStringLiteral("request"));
            const QJsonValue dataVal = response.value(QStringLiteral("data"));
            if (!reqVal.isDouble() || !dataVal.isObject()) {
                failActiveWorkerRequest(tr("Malformed stream response"));
                return;
            }
            if (reqVal.toInt(-1) == followRequest_) {
                const QJsonObject dataObj = dataVal.toObject();
                const bool responseIsExport =
                    (response.value(QStringLiteral("action")).toString() == QLatin1String("export"));
                const bool expectedExport = (activeKind_ == ActiveRequestKind::Export);
                if (responseIsExport != expectedExport) {
                    failActiveWorkerRequest(tr("Mismatched stream response action"));
                    return;
                }
                if (expectedExport) {
                    finishExportRequest(FollowExportResult::fromJson(dataObj));
                } else {
                    const bool isLive = (activeKind_ == ActiveRequestKind::FollowLive);
                    finishFollowRequest(FollowStreamPayload::fromJson(dataObj, activeRequestStreamId_, isLive));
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
        const QString errText = (error == QProcess::FailedToStart)
                                    ? tr("Unable to start stream loader: %1").arg(message)
                                    : tr("Stream loader I/O error: %1").arg(message);
        failActiveWorkerRequest(errText);
    });

    connect(process, &QProcess::finished, this, [this, process](int, QProcess::ExitStatus) {
        if (process != followWorker_) {
            return;
        }
        const QString error = QString::fromUtf8(followWorkerError_).trimmed();
        if (activeKind_ == ActiveRequestKind::Export) {
            failActiveWorkerRequest(error.isEmpty() ? tr("Stream loader exited before completing export") : error);
        } else if (activeKind_ == ActiveRequestKind::FollowInitial || activeKind_ == ActiveRequestKind::FollowLive) {
            failActiveWorkerRequest(error.isEmpty() ? tr("Stream loader exited before completing the request") : error);
        } else {
            stopWorker();
            if (!error.isEmpty()) {
                emit reportMessage(error);
            }
        }
    });

    process->start(QCoreApplication::applicationFilePath(), {QStringLiteral("--follow-worker")});
}
