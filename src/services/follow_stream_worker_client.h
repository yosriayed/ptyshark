// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVector>
#include <chrono>
#include <cstdint>

#include "services/follow_protocol.h"

class QProcess;
class StreamDiscovery;

class FollowStreamWorkerClient : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(FollowStreamWorkerClient)

public:
    explicit FollowStreamWorkerClient(const StreamDiscovery *discovery, QObject *parent = nullptr);
    ~FollowStreamWorkerClient() override;

    void setDiscovery(const StreamDiscovery *discovery) { discovery_ = discovery; }
    void setTlsKeylogPath(const QString &path);
    QString tlsKeylogPath() const { return tlsKeylogPath_; }
    void setWorkerExecutable(const QString &executable);

    bool followLoading() const { return activeKind_ == ActiveRequestKind::FollowInitial; }
    bool exporting() const { return activeKind_ == ActiveRequestKind::Export; }
    bool hasLiveWorker() const;

    void setIdleWorkerTimeout(std::chrono::milliseconds timeout);
    void requestFollowStream(const FollowStreamRequest &req);
    void requestExportStream(const FollowStreamRequest &req, const QString &savePath, bool allowOverwrite);
    void closeFollowStream();
    void stopWorker();
    void shutdown();

signals:
    void followStreamReady(const FollowStreamPayload &data);
    void followExportReady(const FollowExportResult &result);
    void followLoadingChanged();
    void exportingChanged();
    void liveRefreshRequested();
    void reportMessage(const QString &message);

private:
    enum class ActiveRequestKind : uint8_t {
        None = 0,
        FollowInitial,
        FollowLive,
        Export,
    };

    void setActiveRequestKind(ActiveRequestKind kind);
    void stopWorkerInternal(bool blocking);
    void failActiveWorkerRequest(const QString &errText);
    void dispatchWorkerCommand(const FollowStreamRequest &req, const QString &capturePath,
                               const QJsonObject &commandFields, ActiveRequestKind kind, qint64 streamId);
    void finishFollowRequest(const FollowStreamPayload &data);
    void finishExportRequest(const FollowExportResult &result);
    void flushPendingLiveRefresh();

    const StreamDiscovery *discovery_ = nullptr;
    QProcess *followWorker_ = nullptr;
    QVector<QPointer<QProcess>> retiringWorkers_;
    QTimer followWorkerIdleTimer_;
    std::chrono::milliseconds idleWorkerTimeout_ = FollowProtocol::kDefaultIdleWorkerTimeout;
    QString followWorkerPath_;
    QString tlsKeylogPath_;
    QString workerExecutable_;
    QByteArray pendingWorkerCommand_;
    QByteArray followWorkerOutput_;
    QByteArray followWorkerError_;
    int followRequest_ = 0;
    qint64 activeRequestStreamId_ = -1;
    ActiveRequestKind activeKind_ = ActiveRequestKind::None;
    QString followProtocol_;
    bool pendingLiveRefresh_ = false;
};
