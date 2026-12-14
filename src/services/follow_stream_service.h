// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <optional>

#include <config.h>

#include <epan/cfile.h>
#include <epan/follow.h>

#include "core/wstui_types.h"

class QProcess;

struct StreamInfo {
    QString protocol;
    unsigned streamId = 0;
    QString filter;
};

struct FollowStreamRequest {
    capture_file *capture = nullptr;
    int selectedRow = -1;
    int rowCount = 0;
    bool busy = false;
    bool initialized = false;
    int streamIndex = -1;
    Wstui::FollowDirection direction = Wstui::FollowDirection::Both;
    Wstui::FollowFormat format = Wstui::FollowFormat::Ascii;
    Wstui::FollowUpdateMode updateMode = Wstui::FollowUpdateMode::Initial;
    QString protocol;
};

class FollowStreamService : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(FollowStreamService)

public:
    explicit FollowStreamService(QObject *parent = nullptr);
    ~FollowStreamService() override;

    QVector<StreamInfo> availableStreams(const capture_file *capture, int selectedRow, int rowCount) const;
    std::optional<StreamInfo> streamInfo(const capture_file *capture, int selectedRow, int rowCount,
                                         const QString &preferredProtocol = QString()) const;
    QString selectedStream(const capture_file *capture, int selectedRow, int rowCount) const;
    int selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const;
    QString selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const;

    void invalidateStreamInfoCache();
    void clearFollowStreamCache();
    void closeFollowStream();
    void stopFollowWorker();
    void shutdown();

    void requestFollowStream(const FollowStreamRequest &request);
    QVariantMap followStreamData(const FollowStreamRequest &request);

    bool followLoading() const { return followLoading_; }

signals:
    void followLoadingChanged();
    void followStreamReady(const QVariantMap &data);
    void reportMessage(const QString &message);

private:
    static QVariantMap makeErrorPayload(const QString &error, int streamId, bool isLiveUpdate);
    void finishFollowRequest(const QVariantMap &data);

    QProcess *followWorker_ = nullptr;
    QString followWorkerPath_;
    QByteArray pendingWorkerCommand_;
    QByteArray followWorkerOutput_;
    QByteArray followWorkerError_;
    int followRequest_ = 0;
    int activeRequestStreamId_ = -1;
    bool activeRequestIsLive_ = false;
    bool followLoading_ = false;
    bool followRefreshing_ = false;
    QString followProtocol_;

    mutable bool streamInfoCached_ = false;
    mutable QVector<StreamInfo> cachedStreams_;
    QString activeFollowProto_;

    follow_info_t follow_info_ = {};
    bool followInfoValid_ = false;
    QString followCachedProto_;
    unsigned followCachedStreamNum_ = 0;
    Wstui::FollowDirection followCachedDirection_ = Wstui::FollowDirection::Both;
    Wstui::FollowFormat followCachedFormat_ = Wstui::FollowFormat::Ascii;
    bool followCacheHasFormat_ = false;
    QVariantMap followCachedResult_;
};
