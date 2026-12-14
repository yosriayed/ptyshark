// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QVariantMap>

#include <epan/follow.h>
#include <epan/cfile.h>

class FollowStreamService : public QObject
{
    Q_OBJECT
public:
    explicit FollowStreamService(QObject *parent = nullptr);
    ~FollowStreamService() override;

    bool getStreamInfo(const capture_file *capture, int selectedRow, int rowCount,
                       QString &proto, unsigned &streamId, QString &filter) const;
    QString selectedStream(const capture_file *capture, int selectedRow, int rowCount) const;
    int selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const;
    QString selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const;

    void invalidateStreamInfoCache();
    void clearFollowStreamCache();
    void closeFollowStream();
    void stopFollowWorker();
    void shutdown();

    void requestFollowStream(capture_file *capture, int selectedRow, int rowCount,
                             bool busy, bool initialized,
                             int streamIndex = -1, int direction = 0, int format = 0,
                             bool isLiveUpdate = false);

    QVariantMap getFollowStreamData(capture_file *capture, int selectedRow, int rowCount,
                                    bool busy, bool initialized,
                                    int streamIndex = -1, int direction = 0, int format = 0,
                                    const QString &protocol = QString());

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
    mutable bool streamInfoValid_ = false;
    mutable QString cachedStreamProto_;
    mutable unsigned cachedStreamId_ = 0;
    mutable QString cachedStreamFilter_;
    mutable QString activeFollowProto_;

    follow_info_t follow_info_{};
    bool followInfoValid_ = false;
    QString followCachedProto_;
    unsigned followCachedStreamNum_ = 0;
    int followCachedDirection_ = -1;
    int followCachedFormat_ = -1;
    QVariantMap followCachedResult_;
};
