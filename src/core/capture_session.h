// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QAbstractItemModel>
#include <QElapsedTimer>
#include <QModelIndex>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <cstdint>
#include <memory>
#include <optional>

#include <ui/qt/core/packet_list_proxy_model.h>
#include <ui/qt/core/progress_reporter.h>

#include "core/ptyshark_types.h"
#include "models/filter_suggestion_model.h"
#include "models/follow_stream_model.h"
#include "models/packet_bytes_controller.h"
#include "models/tui_packet_colorizer.h"
#include "models/tui_packet_list_model.h"
#include "models/tui_proto_tree_model.h"
#include "runtime/terminal_callbacks.h"
#include "services/follow_stream_engine.h"
#include "services/live_capture_controller.h"
#include "services/packet_search_controller.h"
#include "services/run_session_controller.h"
#include "services/stream_discovery.h"
#include "services/tls_stream_correlator.h"
#include "services/traffic_telemetry.h"

class AppContext;

class CaptureSession : public QObject, private TerminalCallbackSink
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CaptureSession is instantiated by C++")
    Q_DISABLE_COPY_MOVE(CaptureSession)

    Q_PROPERTY(QAbstractItemModel *packets READ packets CONSTANT FINAL)
    Q_PROPERTY(QAbstractItemModel *protocol READ protocol CONSTANT FINAL)
    Q_PROPERTY(TrafficTelemetry *telemetry READ telemetry CONSTANT FINAL)
    Q_PROPERTY(PacketBytesController *packetBytes READ packetBytes CONSTANT FINAL)
    Q_PROPERTY(FilterSuggestionModel *filterSuggestions READ filterSuggestions CONSTANT FINAL)
    Q_PROPERTY(FollowStreamModel *followStream READ followStream CONSTANT FINAL)
    Q_PROPERTY(LiveCaptureController *liveCapture READ liveCapture CONSTANT FINAL)
    Q_PROPERTY(PacketSearchController *search READ search CONSTANT FINAL)
    Q_PROPERTY(RunSessionController *runSession READ runSession CONSTANT FINAL)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
    Q_PROPERTY(bool progressActive READ progressActive NOTIFY progressChanged FINAL)
    Q_PROPERTY(QString progressTask READ progressTask NOTIFY progressChanged FINAL)
    Q_PROPERTY(QString progressStatus READ progressStatus NOTIFY progressChanged FINAL)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY progressChanged FINAL)
    Q_PROPERTY(bool progressCancellable READ progressCancellable NOTIFY progressChanged FINAL)
    Q_PROPERTY(bool hasUnsavedData READ hasUnsavedData NOTIFY unsavedStateChanged FINAL)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged FINAL)
    Q_PROPERTY(QString filter READ filter NOTIFY filterChanged FINAL)
    Q_PROPERTY(QString filename READ filename NOTIFY filenameChanged FINAL)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY totalCountChanged FINAL)
    Q_PROPERTY(int visibleCount READ visibleCount NOTIFY visibleCountChanged FINAL)
    Q_PROPERTY(int selectedFrame READ selectedFrame NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(QString selectedProtocol READ selectedProtocol NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(QString selectedStream READ selectedStream NOTIFY streamInfoChanged FINAL)
    Q_PROPERTY(int selectedStreamId READ selectedStreamId NOTIFY streamInfoChanged FINAL)
    Q_PROPERTY(QString selectedStreamProto READ selectedStreamProto NOTIFY streamInfoChanged FINAL)
    Q_PROPERTY(int sortColumn READ sortColumn NOTIFY sortChanged FINAL)
    Q_PROPERTY(int sortOrder READ sortOrder NOTIFY sortChanged FINAL)
    Q_PROPERTY(int markedCount READ markedCount NOTIFY packetFlagsChanged FINAL)
    Q_PROPERTY(int ignoredCount READ ignoredCount NOTIFY packetFlagsChanged FINAL)
    Q_PROPERTY(bool selectedMarked READ selectedMarked NOTIFY packetFlagsChanged FINAL)
    Q_PROPERTY(bool selectedIgnored READ selectedIgnored NOTIFY packetFlagsChanged FINAL)
    Q_PROPERTY(int tlsSecretCount READ tlsSecretCount NOTIFY tlsSecretsChanged FINAL)
    Q_PROPERTY(bool hasTlsSecrets READ hasTlsSecrets NOTIFY tlsSecretsChanged FINAL)

public:
    explicit CaptureSession(AppContext *app, QObject *parent = nullptr);
    ~CaptureSession() override;

    bool initialize();
    bool isInitialized() const;

    AppContext *app() const;
    TerminalCallbackSink *terminalSink() { return this; }

    QAbstractItemModel *packets() { return &packets_; }
    QAbstractItemModel *protocol() { return &protocol_; }
    TrafficTelemetry *telemetry() { return &telemetry_; }
    PacketBytesController *packetBytes() { return &packetBytes_; }
    FilterSuggestionModel *filterSuggestions() { return &filterSuggestions_; }
    FollowStreamModel *followStream() { return &followStream_; }
    LiveCaptureController *liveCapture() { return &liveCapture_; }
    PacketSearchController *search() { return &search_; }
    RunSessionController *runSession() { return &runSession_; }
    TlsStreamCorrelator *tlsStreamCorrelator() { return &tlsCorrelator_; }
    const StreamDiscovery &streamDiscovery() const { return streamDiscovery_; }

    PacketListModel &packetSource() { return packet_source_; }
    PacketListProxyModel &packetProxy() { return packets_; }
    TuiPacketColorizer &colorizer() { return colorizer_; }
    capture_file *capture() { return &capture_; }
    const capture_file *capture() const { return &capture_; }

    bool busy() const { return busy_; }
    void setBusy(bool busy);
    bool progressActive() const { return progressActive_; }
    QString progressTask() const { return progressTask_; }
    QString progressStatus() const { return progressStatus_; }
    int progressPercent() const { return progressPercent_; }
    bool progressCancellable() const { return progressCancellable_; }
    bool hasUnsavedData() const;

    QString status() const { return status_; }
    QString filter() const { return filter_; }
    QString filename() const { return filename_; }
    int selectedRow() const { return selectedRow_; }
    int totalCount() const { return static_cast<int>(capture_.count); }
    int visibleCount() const { return packets_.rowCount(); }
    int selectedFrame() const { return capture_.current_frame ? static_cast<int>(capture_.current_frame->num) : 0; }
    QString selectedProtocol() const;
    QString selectedStream() const;
    int selectedStreamId() const;
    QString selectedStreamProto() const;
    int sortColumn() const { return sortColumn_; }
    int sortOrder() const { return static_cast<int>(sortOrder_); }
    int markedCount() const { return capture_.state == FILE_CLOSED ? 0 : static_cast<int>(capture_.marked_count); }
    int ignoredCount() const { return capture_.state == FILE_CLOSED ? 0 : static_cast<int>(capture_.ignored_count); }
    bool selectedMarked() const { return capture_.current_frame && capture_.current_frame->marked; }
    bool selectedIgnored() const { return capture_.current_frame && capture_.current_frame->ignored; }
    int tlsSecretCount() const;
    bool hasTlsSecrets() const { return tlsSecretCount() > 0; }
    void refreshTlsSecrets();
    void redissectForNewSecrets();

    Q_INVOKABLE bool open(const QString &path);
    Q_INVOKABLE QString defaultSaveFilename() const;
    Q_INVOKABLE SaveCaptureResult saveCapture(const QString &path,
                                              Ptyshark::SaveScope scope = Ptyshark::SaveScope::AllPackets,
                                              bool allowOverwrite = false, bool embedTlsSecrets = false);
    Q_INVOKABLE void close();
    Q_INVOKABLE void selectRow(int row);
    Q_INVOKABLE bool applyFilter(const QString &filter);
    Q_INVOKABLE bool clearFilter() { return applyFilter(QString()); }
    Q_INVOKABLE void report(const QString &message);
    Q_INVOKABLE QVariantList columns(int width) const;
    Q_INVOKABLE QVariantList columnsForLayout(int width, int sortColumn, int sortOrder) const;
    Q_INVOKABLE void sortByColumn(int column);
    Q_INVOKABLE void cycleSortColumn();
    Q_INVOKABLE void toggleSortOrder();
    Q_INVOKABLE void resetSort();
    Q_INVOKABLE bool toggleMarkSelected();
    Q_INVOKABLE bool toggleIgnoreSelected();
    Q_INVOKABLE void clearAllMarks();
    Q_INVOKABLE void clearAllIgnores();
    Q_INVOKABLE bool followCurrentStream();
    Q_INVOKABLE QModelIndex findFieldAtOffset(int offset) const;
    Q_INVOKABLE QModelIndex selectByteAt(int offset);
    FieldActionInfo protocolFieldAction(const QModelIndex &index) const;
    Q_INVOKABLE FieldActionInfo protocolFieldAction(const QVariant &index) const;
    Q_INVOKABLE FieldHighlightRange protocolFieldHighlight(const QVariant &index) const;
    Q_INVOKABLE bool cancelOperation();
    Q_INVOKABLE QString selectedPacketSummary() const;

    FollowStreamPayload
    followStreamData(qint64 streamIndex = -1, Ptyshark::FollowDirection direction = Ptyshark::FollowDirection::Both,
                     Ptyshark::FollowFormat format = Ptyshark::FollowFormat::Ascii, const QString &protocol = QString(),
                     int maxLines = FollowProtocol::kDefaultPreviewLines, qint64 subStreamIndex = -1);
    FollowExportResult exportFollowStream(const QString &savePath, bool allowOverwrite, qint64 streamIndex,
                                          Ptyshark::FollowDirection direction, Ptyshark::FollowFormat format,
                                          const QString &protocol, qint64 subStreamIndex = -1);

    void clearSelection();
    void handleCaptureFileEvent(int event, const void *data);

    static constexpr unsigned kDefaultAutoSortMaxRows = 100000;
    unsigned maxTextSortRows() const { return maxTextSortRows_; }
    void setMaxTextSortRows(unsigned limit) { maxTextSortRows_ = limit; }

signals:
    void busyChanged();
    void progressChanged();
    void unsavedStateChanged();
    void statusChanged();
    void filterChanged();
    void filenameChanged();
    void totalCountChanged();
    void visibleCountChanged();
    void selectedPacketChanged();
    void streamInfoChanged();
    void sortChanged();
    void packetFlagsChanged();
    void tlsSecretsChanged();
    void matchedFieldRequested(const QModelIndex &index);

private:
    class LiveCaptureHostAdapter;
    class PacketSearchHostAdapter;
    class RunSessionHostAdapter;

    static void captureEventCallback(int event, void *data, void *userData);

    // TerminalCallbackSink
    void onTerminalReport(const QString &message) override;
    QString terminalStatus() const override;
    unsigned terminalPacketCount() const override;
    void onTerminalPacketListClear() override;
    void onTerminalPacketListThawed() override;
    bool onTerminalSelectFrame(struct _frame_data *fdata) override;
    bool onTerminalSelectFieldInfo(struct field_info *fi) override;
    void onTerminalProgressBegin(const QString &task, bool cancellable, bool *stopFlag) override;
    void onTerminalProgressUpdate(int percent, const QString &status) override;
    void onTerminalProgressEnd() override;

    struct ProgressFrame {
        QString task;
        bool cancellable = false;
        bool cancelled = false;
        bool *stopFlag = nullptr;
    };

    void closeInternal(bool preserveStagedFilter);
    bool applyFilterInternal(const QString &filter, bool recordHistory);
    void restoreSortCacheLimit();
    void sortByColumnInternal(int column, std::optional<Qt::SortOrder> forcedOrder);
    struct tvbuff *activeDataSourceTvb() const;
    void beginProgress(const QString &task, bool cancellable, bool *stopFlag);
    void updateProgress(int percent, const QString &status);
    void endProgress();
    void selectRowInternal(int row);
    void setFilename(const QString &name);
    void syncVisibleCount();
    void updateDataSourcesFromEdt(const frame_data *frame);
    void handleLivePacketsArrived();
    void handleLiveCaptureFinished();

    QPointer<AppContext> app_;
    capture_file capture_ = {};
    bool captureInitialized_ = false;

    TuiPacketColorizer colorizer_;
    std::unique_ptr<ProgressReporter> sortProgressReporter_;
    TuiPacketListModel packet_source_;
    PacketListProxyModel packets_;
    TuiProtoTreeModel protocol_;

    TrafficTelemetry telemetry_;
    PacketBytesController packetBytes_;
    FilterSuggestionModel filterSuggestions_;
    StreamDiscovery streamDiscovery_;
    FollowStreamEngine followEngine_;
    FollowStreamModel followStream_;
    std::unique_ptr<LiveCaptureHostAdapter> liveCaptureHost_;
    std::unique_ptr<PacketSearchHostAdapter> packetSearchHost_;
    std::unique_ptr<RunSessionHostAdapter> runSessionHost_;
    LiveCaptureController liveCapture_;
    PacketSearchController search_;
    TlsStreamCorrelator tlsCorrelator_;
    RunSessionController runSession_;

    QString status_;
    QString filter_;
    QString filename_;
    int selectedRow_ = -1;
    int lastVisibleCount_ = 0;
    int sortColumn_ = -1;
    Qt::SortOrder sortOrder_ = Qt::AscendingOrder;
    std::optional<PacketListProxyModel::SortResult> lastSortResult_ = std::nullopt;
    bool cacheExpandedForSort_ = false;
    unsigned baseMaxCachedRows_ = 0;
    unsigned maxTextSortRows_ = kDefaultAutoSortMaxRows;
    bool lastOpCancelled_ = false;
    bool busy_ = false;
    bool selectingPacket_ = false;
    bool progressActive_ = false;
    bool progressCancellable_ = false;
    bool progressCancelled_ = false;
    bool pumpingEvents_ = false;
    int progressPercent_ = 0;
    QString progressTask_;
    QString progressStatus_;
    QVector<ProgressFrame> progressStack_;
    QElapsedTimer progressPumpTimer_;
    bool cfCallbackRegistered_ = false;
    bool tlsDsbInjected_ = false;
    int lastTlsSecretCount_ = 0;
    quint64 reportSerial_ = 0;
};
