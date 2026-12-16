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

#include "core/ptyshark_types.h"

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
    Ptyshark::FollowDirection direction = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat format = Ptyshark::FollowFormat::Ascii;
    Ptyshark::FollowUpdateMode updateMode = Ptyshark::FollowUpdateMode::Initial;
    QString protocol;
    int maxLines = 5000;
};

class FollowStreamService : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(FollowStreamService)

public:
    static constexpr int kDefaultPreviewLines = 5000;
    static constexpr int kPreviewLinesStep = 5000;
    static constexpr int kMaxPreviewLinesCap = 50000;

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
    void requestExportStream(const FollowStreamRequest &request, const QString &savePath, bool allowOverwrite);
    QVariantMap followStreamData(const FollowStreamRequest &request);
    QVariantMap exportFollowStream(const FollowStreamRequest &request, const QString &savePath, bool allowOverwrite);

    bool followLoading() const { return followLoading_; }
    bool exporting() const { return exporting_; }

signals:
    void followLoadingChanged();
    void exportingChanged();
    void followStreamReady(const QVariantMap &data);
    void followExportReady(const QVariantMap &result);
    void reportMessage(const QString &message);

private:
    static QVariantMap makeErrorPayload(const QString &error, int streamId, bool isLiveUpdate);
    static QVariantMap makeExportError(const QString &error, bool exists = false);
    bool ensureStreamTapped(const FollowStreamRequest &req, QString &outProto, unsigned &outStreamNum,
                            unsigned &outStreamCount, QString &outFilter, QString &outError);
    void dispatchWorkerCommand(const FollowStreamRequest &req, const QString &capturePath, const QByteArray &command,
                               bool isLiveUpdate, bool isExport);
    void finishFollowRequest(const QVariantMap &data);
    void finishExportRequest(const QVariantMap &result);

    QProcess *followWorker_ = nullptr;
    QString followWorkerPath_;
    QByteArray pendingWorkerCommand_;
    QByteArray followWorkerOutput_;
    QByteArray followWorkerError_;
    int followRequest_ = 0;
    int activeRequestStreamId_ = -1;
    bool activeRequestIsLive_ = false;
    bool activeRequestIsExport_ = false;
    bool followLoading_ = false;
    bool followRefreshing_ = false;
    bool exporting_ = false;
    QString followProtocol_;

    mutable bool streamInfoCached_ = false;
    mutable QVector<StreamInfo> cachedStreams_;
    QString activeFollowProto_;

    follow_info_t follow_info_ = {};
    bool followInfoValid_ = false;
    QString followCachedProto_;
    unsigned followCachedStreamNum_ = 0;
    Ptyshark::FollowDirection followCachedDirection_ = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat followCachedFormat_ = Ptyshark::FollowFormat::Ascii;
    int followCachedMaxLines_ = kDefaultPreviewLines;
    bool followCacheHasFormat_ = false;
    QVariantMap followCachedResult_;
};
