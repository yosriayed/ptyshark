// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <QtQml/qqmlregistration.h>
#include <chrono>
#include <functional>

#include "core/ptyshark_types.h"
#include "services/follow_protocol.h"
#include "services/follow_stream_worker_client.h"
#include "services/stream_discovery.h"

struct FollowStreamContext {
    capture_file *capture = nullptr;
    int selectedRow = -1;
    int rowCount = 0;
    bool busy = false;
    bool initialized = false;
};

class FollowStreamModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("FollowStreamModel is owned by CaptureSession")
    Q_DISABLE_COPY_MOVE(FollowStreamModel)

    Q_PROPERTY(int count READ count NOTIFY countChanged FINAL)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged FINAL)
    Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged FINAL)
    Q_PROPERTY(bool valid READ valid NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(bool truncated READ truncated NOTIFY pagingChanged FINAL)
    Q_PROPERTY(bool canLoadMore READ canLoadMore NOTIFY pagingChanged FINAL)
    Q_PROPERTY(int maxLines READ maxLines NOTIFY pagingChanged FINAL)
    Q_PROPERTY(QString proto READ proto NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(qint64 streamId READ streamId NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(qint64 streamCount READ streamCount NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(bool hasSubStream READ hasSubStream NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(qint64 subStreamId READ subStreamId NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(bool canPrevSubStream READ canPrevSubStream NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(bool canNextSubStream READ canNextSubStream NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(QString filter READ filter NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(QString clientEndpoint READ clientEndpoint NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(QString serverEndpoint READ serverEndpoint NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(qint64 clientBytes READ clientBytes NOTIFY byteStatsChanged FINAL)
    Q_PROPERTY(qint64 serverBytes READ serverBytes NOTIFY byteStatsChanged FINAL)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY byteStatsChanged FINAL)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged FINAL)
    Q_PROPERTY(QString statusMessage READ statusMessage WRITE setStatusMessage NOTIFY statusMessageChanged FINAL)
    Q_PROPERTY(Ptyshark::FollowDirection direction READ direction NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(Ptyshark::FollowFormat format READ format NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(QStringList availableProtocols READ availableProtocols NOTIFY streamIdentityChanged FINAL)
    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchChanged FINAL)
    Q_PROPERTY(int searchMatchCount READ searchMatchCount NOTIFY searchChanged FINAL)
    Q_PROPERTY(int currentSearchMatch READ currentSearchMatch NOTIFY searchChanged FINAL)

public:
    static constexpr auto kLiveRefreshDebounce = std::chrono::milliseconds(350);

    enum class Role : int {
        Text = Qt::UserRole + 1,
        IsServer,
        Packet,
        IsSearchMatch,
        IsCurrentSearchMatch,
    };
    Q_ENUM(Role)

    using ContextProvider = std::function<FollowStreamContext()>;

    explicit FollowStreamModel(const StreamDiscovery *discovery = nullptr, QObject *parent = nullptr);
    ~FollowStreamModel() override;

    void setContextProvider(ContextProvider provider) { contextProvider_ = std::move(provider); }
    void setTlsKeylogPath(const QString &path);
    void setWorkerExecutable(const QString &executable);
    void setLiveRefreshDebounce(std::chrono::milliseconds interval);
    bool isLiveRefreshScheduled() const { return liveRefreshTimer_.isActive(); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(lines_.size()); }
    bool loading() const { return worker_.followLoading(); }
    bool exporting() const { return worker_.exporting(); }
    bool valid() const { return valid_; }
    bool truncated() const { return truncated_; }
    bool canLoadMore() const { return truncated_ && maxLines_ < FollowProtocol::kMaxPreviewLinesCap; }
    int maxLines() const { return maxLines_; }
    QString proto() const { return proto_; }
    qint64 streamId() const { return streamId_; }
    qint64 streamCount() const { return streamCount_; }
    bool hasSubStream() const { return hasSubStream_; }
    qint64 subStreamId() const { return subStreamId_; }
    bool canPrevSubStream() const { return canPrevSubStream_; }
    bool canNextSubStream() const { return canNextSubStream_; }
    QString filter() const { return filter_; }
    QString clientEndpoint() const { return clientEndpoint_; }
    QString serverEndpoint() const { return serverEndpoint_; }
    qint64 clientBytes() const { return clientBytes_; }
    qint64 serverBytes() const { return serverBytes_; }
    qint64 totalBytes() const { return totalBytes_; }
    QString errorMessage() const { return errorMessage_; }
    QString statusMessage() const { return statusMessage_; }
    void setStatusMessage(const QString &msg);
    Ptyshark::FollowDirection direction() const { return direction_; }
    Ptyshark::FollowFormat format() const { return format_; }
    QStringList availableProtocols() const { return availableProtocols_; }
    QString searchQuery() const { return searchQuery_; }
    int searchMatchCount() const { return static_cast<int>(searchMatchRows_.size()); }
    int currentSearchMatch() const { return (currentSearchIdx_ >= 0) ? (currentSearchIdx_ + 1) : 0; }

    void stopWorker();
    void shutdown();

    // Live-capture refresh coordination (debounced in C++)
    Q_INVOKABLE void notifyLiveCaptureProgress(bool capturing);
    Q_INVOKABLE void onLiveCaptureStopped();

    // QML interactive actions
    Q_INVOKABLE void openForCurrentPacket();
    Q_INVOKABLE void request(qint64 streamIndex, Ptyshark::FollowDirection direction, Ptyshark::FollowFormat format);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void prevStream();
    Q_INVOKABLE void nextStream(bool allowBeyondCount);
    Q_INVOKABLE void prevSubStream();
    Q_INVOKABLE void nextSubStream();
    Q_INVOKABLE void selectSubStream(qint64 subStreamIndex);
    Q_INVOKABLE void nextProtocol();
    Q_INVOKABLE void prevProtocol();
    Q_INVOKABLE void selectProtocol(const QString &proto);
    Q_INVOKABLE void toggleDirection();
    Q_INVOKABLE void toggleFormat();
    Q_INVOKABLE void loadMoreLines();
    Q_INVOKABLE QString defaultExportFilename() const;
    Q_INVOKABLE void exportStream(const QString &path, bool allowOverwrite = false);
    Q_INVOKABLE void close();

    // In-stream search & packet navigation
    Q_INVOKABLE int setSearchQuery(const QString &query);
    Q_INVOKABLE int nextSearchMatch(int fromRow);
    Q_INVOKABLE int prevSearchMatch(int fromRow);
    Q_INVOKABLE void clearSearch();
    Q_INVOKABLE int packetAt(int row) const;

    // Clipboard text helpers (avoids copying 5,000-line arrays across QML/JS)
    Q_INVOKABLE QString textForAll() const;
    Q_INVOKABLE QString textForRange(int startRow, int endRow) const;
    Q_INVOKABLE QString textForRow(int row) const;

    void applyPayload(const FollowStreamPayload &data);

signals:
    void countChanged();
    void loadingChanged();
    void exportingChanged();
    void streamIdentityChanged();
    void byteStatsChanged();
    void pagingChanged();
    void errorMessageChanged();
    void statusMessageChanged();
    void searchChanged();
    void streamUpdated(bool isSameStream, int previousCount, int newCount);
    void exportFinished(bool ok, bool exists, const QString &path, const QString &message);
    void reportMessage(const QString &message);

private:
    enum class UpdateStrategy : uint8_t {
        Reset = 0,
        IncrementalAppend = 1,
    };

    struct MetadataSnapshot {
        bool valid = false;
        QString proto;
        qint64 streamId = 0;
        qint64 streamCount = 0;
        bool hasSubStream = false;
        qint64 subStreamId = 0;
        bool canPrevSubStream = false;
        bool canNextSubStream = false;
        QString filter;
        QString clientEndpoint;
        QString serverEndpoint;
        Ptyshark::FollowDirection direction = Ptyshark::FollowDirection::Both;
        Ptyshark::FollowFormat format = Ptyshark::FollowFormat::Ascii;
        QStringList availableProtocols;

        qint64 clientBytes = 0;
        qint64 serverBytes = 0;
        qint64 totalBytes = 0;

        bool truncated = false;
        int maxLines = FollowProtocol::kDefaultPreviewLines;

        QString errorMessage;
    };

    const StreamDiscovery &discovery() const { return discovery_ ? *discovery_ : fallbackDiscovery_; }
    MetadataSnapshot captureMetadata() const;
    void emitMetadataDiffs(const MetadataSnapshot &before);
    void setLines(const QVector<FollowStreamLine> &nextLines, UpdateStrategy strategy);
    void dispatchRequest(Ptyshark::FollowUpdateMode mode);
    void applyExportResult(const FollowExportResult &result);
    void recomputeSearchMatches(bool emitRowChange);
    void appendSearchMatchesFrom(int startRow);

    const StreamDiscovery *discovery_ = nullptr;
    StreamDiscovery fallbackDiscovery_;
    FollowStreamWorkerClient worker_;
    ContextProvider contextProvider_;
    QTimer liveRefreshTimer_;
    bool active_ = false;
    QVector<FollowStreamLine> lines_;

    qint64 requestedStreamIndex_ = -1;
    qint64 requestedSubStreamIndex_ = -1;
    QString requestedProtocol_;
    Ptyshark::FollowDirection direction_ = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat format_ = Ptyshark::FollowFormat::Ascii;
    Ptyshark::FollowDirection loadedDirection_ = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat loadedFormat_ = Ptyshark::FollowFormat::Ascii;

    bool valid_ = false;
    bool truncated_ = false;
    bool loadingMoreStatus_ = false;
    int maxLines_ = FollowProtocol::kDefaultPreviewLines;
    QString proto_;
    QStringList availableProtocols_;
    QVector<StreamInfo> packetStreams_;
    qint64 streamId_ = 0;
    qint64 streamCount_ = 0;
    bool hasSubStream_ = false;
    qint64 subStreamId_ = 0;
    bool canPrevSubStream_ = false;
    bool canNextSubStream_ = false;
    qint64 prevSubStreamId_ = 0;
    qint64 nextSubStreamId_ = 0;
    QString filter_;
    QString clientEndpoint_;
    QString serverEndpoint_;
    qint64 clientBytes_ = 0;
    qint64 serverBytes_ = 0;
    qint64 totalBytes_ = 0;
    QString errorMessage_;
    QString statusMessage_;

    QString searchQuery_;
    QVector<int> searchMatchRows_;
    int currentSearchIdx_ = -1;
};
