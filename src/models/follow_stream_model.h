// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtQml/qqmlregistration.h>
#include <functional>

#include "services/follow_stream_service.h"
#include "core/ptyshark_types.h"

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
    Q_PROPERTY(bool valid READ valid NOTIFY metadataChanged FINAL)
    Q_PROPERTY(bool truncated READ truncated NOTIFY metadataChanged FINAL)
    Q_PROPERTY(bool canLoadMore READ canLoadMore NOTIFY metadataChanged FINAL)
    Q_PROPERTY(int maxLines READ maxLines NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QString proto READ proto NOTIFY metadataChanged FINAL)
    Q_PROPERTY(int streamId READ streamId NOTIFY metadataChanged FINAL)
    Q_PROPERTY(int streamCount READ streamCount NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QString filter READ filter NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QString clientEndpoint READ clientEndpoint NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QString serverEndpoint READ serverEndpoint NOTIFY metadataChanged FINAL)
    Q_PROPERTY(qint64 clientBytes READ clientBytes NOTIFY metadataChanged FINAL)
    Q_PROPERTY(qint64 serverBytes READ serverBytes NOTIFY metadataChanged FINAL)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QString statusMessage READ statusMessage WRITE setStatusMessage NOTIFY statusMessageChanged FINAL)
    Q_PROPERTY(Ptyshark::FollowDirection direction READ direction NOTIFY metadataChanged FINAL)
    Q_PROPERTY(Ptyshark::FollowFormat format READ format NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QStringList availableProtocols READ availableProtocols NOTIFY metadataChanged FINAL)
    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchChanged FINAL)
    Q_PROPERTY(int searchMatchCount READ searchMatchCount NOTIFY searchChanged FINAL)
    Q_PROPERTY(int currentSearchMatch READ currentSearchMatch NOTIFY searchChanged FINAL)

public:
    enum class Role : int {
        Text = Qt::UserRole + 1,
        IsServer,
        Packet,
        IsSearchMatch,
        IsCurrentSearchMatch,
    };
    Q_ENUM(Role)

    using ContextProvider = std::function<FollowStreamContext()>;

    explicit FollowStreamModel(QObject *parent = nullptr);
    ~FollowStreamModel() override;

    void setContextProvider(ContextProvider provider) { contextProvider_ = std::move(provider); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(lines_.size()); }
    bool loading() const { return service_.followLoading(); }
    bool exporting() const { return service_.exporting(); }
    bool valid() const { return valid_; }
    bool truncated() const { return truncated_; }
    bool canLoadMore() const { return truncated_ && maxLines_ < FollowStreamService::kMaxPreviewLinesCap; }
    int maxLines() const { return maxLines_; }
    QString proto() const { return proto_; }
    int streamId() const { return streamId_; }
    int streamCount() const { return streamCount_; }
    QString filter() const { return filter_; }
    QString clientEndpoint() const { return clientEndpoint_; }
    QString serverEndpoint() const { return serverEndpoint_; }
    qint64 clientBytes() const { return clientBytes_; }
    qint64 serverBytes() const { return serverBytes_; }
    qint64 totalBytes() const { return totalBytes_; }
    QString statusMessage() const { return statusMessage_; }
    void setStatusMessage(const QString &msg);
    Ptyshark::FollowDirection direction() const { return direction_; }
    Ptyshark::FollowFormat format() const { return format_; }
    QStringList availableProtocols() const { return availableProtocols_; }
    QString searchQuery() const { return searchQuery_; }
    int searchMatchCount() const { return static_cast<int>(searchMatchRows_.size()); }
    int currentSearchMatch() const { return (currentSearchIdx_ >= 0) ? (currentSearchIdx_ + 1) : 0; }

    // Synchronous inspection/worker/controller helpers
    QVector<StreamInfo> availableStreams(const capture_file *capture, int selectedRow, int rowCount) const;
    std::optional<StreamInfo> streamInfo(const capture_file *capture, int selectedRow, int rowCount,
                                         const QString &preferredProtocol = QString()) const;
    QString selectedStream(const capture_file *capture, int selectedRow, int rowCount) const;
    int selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const;
    QString selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const;
    FollowStreamPayload followStreamData(const FollowStreamRequest &request);
    FollowExportResult exportFollowStream(const FollowStreamRequest &request, const QString &savePath,
                                          bool allowOverwrite);

    void invalidateStreamInfoCache();
    void invalidateFormattedCache() { service_.invalidateFormattedCache(); }
    void setIncrementalTailTap(bool enabled) { service_.setIncrementalTailTap(enabled); }
    bool prepareInitialTailTap(const QString &protocol, unsigned streamIndex)
    {
        return service_.prepareInitialTailTap(protocol, streamIndex);
    }
    void clearCache();
    void stopWorker();
    void shutdown();

    // QML interactive actions
    Q_INVOKABLE void openForCurrentPacket();
    Q_INVOKABLE void request(int streamIndex, Ptyshark::FollowDirection direction, Ptyshark::FollowFormat format);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void prevStream();
    Q_INVOKABLE void nextStream(bool allowBeyondCount);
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
    void metadataChanged();
    void statusMessageChanged();
    void searchChanged();
    void streamUpdated(bool isSameStream, int previousCount, int newCount);
    void exportFinished(bool ok, bool exists, const QString &path, const QString &message);
    void reportMessage(const QString &message);

private:
    void setLines(QVector<FollowStreamLine> &&nextLines, bool allowIncrementalAppend);
    void dispatchRequest(Ptyshark::FollowUpdateMode mode);
    void applyExportResult(const FollowExportResult &result);
    void recomputeSearchMatches(bool emitRowChange);

    FollowStreamService service_;
    ContextProvider contextProvider_;
    QVector<FollowStreamLine> lines_;

    int requestedStreamIndex_ = -1;
    QString requestedProtocol_;
    Ptyshark::FollowDirection direction_ = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat format_ = Ptyshark::FollowFormat::Ascii;
    Ptyshark::FollowDirection loadedDirection_ = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat loadedFormat_ = Ptyshark::FollowFormat::Ascii;

    bool valid_ = false;
    bool truncated_ = false;
    int maxLines_ = FollowStreamService::kDefaultPreviewLines;
    QString proto_;
    QStringList availableProtocols_;
    QVector<StreamInfo> packetStreams_;
    int streamId_ = 0;
    int streamCount_ = 0;
    QString filter_;
    QString clientEndpoint_;
    QString serverEndpoint_;
    qint64 clientBytes_ = 0;
    qint64 serverBytes_ = 0;
    qint64 totalBytes_ = 0;
    QString statusMessage_;

    QString searchQuery_;
    QVector<int> searchMatchRows_;
    QSet<int> searchMatchRowSet_;
    int currentSearchIdx_ = -1;
};
