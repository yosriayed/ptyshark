// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QAbstractItemModel>
#include <QModelIndex>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

#include <ui/qt/models/packet_list_model.h>
#include <ui/qt/models/packet_list_proxy_model.h>

#include "models/file_browser_model.h"
#include "models/filter_suggestion_model.h"
#include "models/follow_stream_model.h"
#include "models/interface_list_model.h"
#include "models/packet_bytes_controller.h"
#include "models/tui_packet_colorizer.h"
#include "models/tui_proto_tree_model.h"
#include "runtime/terminal_callbacks.h"
#include "runtime/wireshark_runtime.h"
#include "services/live_capture_controller.h"
#include "services/packet_search_controller.h"
#include "services/settings_store.h"
#include "services/traffic_telemetry.h"
#include "core/wstui_types.h"

class CaptureController : public QObject, private TerminalCallbackSink
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CaptureController is instantiated by C++")
    Q_DISABLE_COPY_MOVE(CaptureController)

    Q_PROPERTY(QAbstractItemModel *packets READ packets CONSTANT FINAL)
    Q_PROPERTY(QAbstractItemModel *protocol READ protocol CONSTANT FINAL)
    Q_PROPERTY(SettingsStore *settings READ settings CONSTANT FINAL)
    Q_PROPERTY(TrafficTelemetry *telemetry READ telemetry CONSTANT FINAL)
    Q_PROPERTY(PacketBytesController *packetBytes READ packetBytes CONSTANT FINAL)
    Q_PROPERTY(InterfaceListModel *interfaces READ interfaces CONSTANT FINAL)
    Q_PROPERTY(FilterSuggestionModel *filterSuggestions READ filterSuggestions CONSTANT FINAL)
    Q_PROPERTY(FollowStreamModel *followStream READ followStream CONSTANT FINAL)
    Q_PROPERTY(LiveCaptureController *liveCapture READ liveCapture CONSTANT FINAL)
    Q_PROPERTY(FileBrowserModel *fileBrowser READ fileBrowser CONSTANT FINAL)
    Q_PROPERTY(PacketSearchController *search READ search CONSTANT FINAL)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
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
    Q_PROPERTY(QString logPath READ logPath WRITE setLogPath NOTIFY logPathChanged FINAL)
    Q_PROPERTY(bool noMouse READ noMouse WRITE setNoMouse NOTIFY noMouseChanged FINAL)

public:
    explicit CaptureController(QObject *parent = nullptr);
    ~CaptureController() override;

    bool initialize(const char *executable, Wstui::InterfaceDiscovery discovery = Wstui::InterfaceDiscovery::Enabled);

    QAbstractItemModel *packets() { return &packets_; }
    QAbstractItemModel *protocol() { return &protocol_; }
    SettingsStore *settings() { return &settings_; }
    TrafficTelemetry *telemetry() { return &telemetry_; }
    PacketBytesController *packetBytes() { return &packetBytes_; }
    InterfaceListModel *interfaces() { return &interfaces_; }
    FilterSuggestionModel *filterSuggestions() { return &filterSuggestions_; }
    FollowStreamModel *followStream() { return &followStream_; }
    LiveCaptureController *liveCapture() { return &liveCapture_; }
    FileBrowserModel *fileBrowser() { return &fileBrowser_; }
    PacketSearchController *search() { return &search_; }

    PacketListModel &packetSource() { return packet_source_; }
    PacketListProxyModel &packetProxy() { return packets_; }
    capture_file *capture() { return &capture_; }
    const capture_file *capture() const { return &capture_; }

    bool busy() const { return busy_; }
    void setBusy(bool busy);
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

    QString logPath() const { return logPath_; }
    void setLogPath(const QString &path);

    bool noMouse() const { return noMouse_; }
    void setNoMouse(bool value);

    Q_INVOKABLE bool open(const QString &path);
    Q_INVOKABLE QVariantMap saveCapture(const QString &path, Wstui::SaveScope scope = Wstui::SaveScope::AllPackets,
                                        bool allowOverwrite = false);
    Q_INVOKABLE void close();
    Q_INVOKABLE void selectRow(int row);
    Q_INVOKABLE bool applyFilter(const QString &filter);
    Q_INVOKABLE bool clearFilter() { return applyFilter(QString()); }
    Q_INVOKABLE void report(const QString &message);
    Q_INVOKABLE QVariantList columns(int width) const;
    Q_INVOKABLE bool followCurrentStream();
    Q_INVOKABLE QModelIndex findFieldAtOffset(int offset) const;
    Q_INVOKABLE QModelIndex selectByteAt(int offset);
    Q_INVOKABLE QString selectedPacketSummary() const;

    QVariantMap followStreamData(int streamIndex = -1, Wstui::FollowDirection direction = Wstui::FollowDirection::Both,
                                 Wstui::FollowFormat format = Wstui::FollowFormat::Ascii,
                                 const QString &protocol = QString());

    void clearSelection();

signals:
    void busyChanged();
    void unsavedStateChanged();
    void statusChanged();
    void filterChanged();
    void filenameChanged();
    void totalCountChanged();
    void visibleCountChanged();
    void selectedPacketChanged();
    void streamInfoChanged();
    void logPathChanged();
    void noMouseChanged();
    void matchedFieldRequested(const QModelIndex &index);

private:
    static void captureEventCallback(int event, void *data, void *userData);

    // TerminalCallbackSink
    void onTerminalReport(const QString &message) override;
    QString terminalStatus() const override;
    unsigned terminalPacketCount() const override;
    void onTerminalPacketListClear() override;
    void onTerminalPacketListThawed() override;
    bool onTerminalSelectFrame(struct _frame_data *fdata) override;
    bool onTerminalSelectFieldInfo(struct field_info *fi) override;

    void setFilename(const QString &name);
    void syncVisibleCount();
    void updateDataSourcesFromEdt(const frame_data *frame);

    // Destruction runs in reverse order: runtime_ is torn down LAST, after
    // capture_, models, InterfaceListModel's worker thread, and dumpcap.
    WiresharkRuntime runtime_;
    capture_file capture_ = {};

    TuiPacketColorizer colorizer_;
    PacketListModel packet_source_;
    PacketListProxyModel packets_;
    TuiProtoTreeModel protocol_;

    SettingsStore settings_;
    TrafficTelemetry telemetry_;
    PacketBytesController packetBytes_;
    FilterSuggestionModel filterSuggestions_;
    FollowStreamModel followStream_;
    InterfaceListModel interfaces_;
    LiveCaptureController liveCapture_;
    FileBrowserModel fileBrowser_;
    PacketSearchController search_;

    QString status_;
    QString filter_;
    QString filename_;
    QString logPath_;
    int selectedRow_ = -1;
    int lastVisibleCount_ = 0;
    bool busy_ = false;
    bool noMouse_ = false;
    bool cfCallbackRegistered_ = false;
    quint64 reportSerial_ = 0;
};
