// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QAbstractItemModel>
#include <QByteArray>
#include <QList>
#include <QModelIndex>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <cstdint>

#include <capture/capture_session.h>
#include <ui/capture.h>
#include <ui/capture_opts.h>
#include <ui/qt/models/packet_list_model.h>
#include <ui/qt/models/packet_list_proxy_model.h>

#include "models/tui_packet_colorizer.h"
#include "models/tui_proto_tree_model.h"
#include "services/filter_suggestion_service.h"
#include "services/follow_stream_service.h"
#include "wstui_types.h"

class InterfaceStatistics;

class CaptureController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CaptureController is instantiated by C++")
    Q_DISABLE_COPY_MOVE(CaptureController)

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
    Q_PROPERTY(QAbstractItemModel *packets READ packets CONSTANT FINAL)
    Q_PROPERTY(QAbstractItemModel *protocol READ protocol CONSTANT FINAL)
    Q_PROPERTY(QString bytes READ bytes NOTIFY bytesChanged FINAL)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged FINAL)
    Q_PROPERTY(QString filter READ filter NOTIFY filterChanged FINAL)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(QString filename READ filename NOTIFY changed FINAL)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY totalCountChanged FINAL)
    Q_PROPERTY(int visibleCount READ visibleCount NOTIFY visibleCountChanged FINAL)
    Q_PROPERTY(QString selectedProtocol READ selectedProtocol NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(QString selectedStream READ selectedStream NOTIFY streamInfoChanged FINAL)
    Q_PROPERTY(int selectedStreamId READ selectedStreamId NOTIFY streamInfoChanged FINAL)
    Q_PROPERTY(QString selectedStreamProto READ selectedStreamProto NOTIFY streamInfoChanged FINAL)
    Q_PROPERTY(int selectedFrame READ selectedFrame NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(int byteCount READ byteCount NOTIFY selectedPacketChanged FINAL)
    Q_PROPERTY(qint64 loadMs READ loadMs NOTIFY timingsChanged FINAL)
    Q_PROPERTY(qint64 filterMs READ filterMs NOTIFY timingsChanged FINAL)
    Q_PROPERTY(int fieldStart READ fieldStart NOTIFY highlightChanged FINAL)
    Q_PROPERTY(int fieldLength READ fieldLength NOTIFY highlightChanged FINAL)
    Q_PROPERTY(int selectedByte READ selectedByte NOTIFY selectedByteChanged FINAL)
    Q_PROPERTY(bool capturing READ isCapturing NOTIFY capturingChanged FINAL)
    Q_PROPERTY(bool captureStopped READ isCaptureStopped NOTIFY capturingChanged FINAL)
    Q_PROPERTY(QString captureInterface READ captureInterface NOTIFY captureInterfaceChanged FINAL)
    Q_PROPERTY(QVariantList interfaceList READ interfaceList NOTIFY interfaceListChanged FINAL)
    Q_PROPERTY(bool interfacePickerOpen READ isInterfacePickerOpen WRITE setInterfacePickerOpen NOTIFY
                   interfacePickerOpenChanged FINAL)
    Q_PROPERTY(int interfaceStatsRevision READ interfaceStatsRevision NOTIFY interfaceStatsUpdated FINAL)
    Q_PROPERTY(QString logPath READ logPath WRITE setLogPath NOTIFY logPathChanged FINAL)
    Q_PROPERTY(QList<int> rateHistory READ rateHistory NOTIFY trafficRateChanged FINAL)
    Q_PROPERTY(QString trafficRateFormatted READ trafficRateFormatted NOTIFY trafficRateChanged FINAL)
    Q_PROPERTY(QString totalBytesFormatted READ totalBytesFormatted NOTIFY totalCountChanged FINAL)
    Q_PROPERTY(Wstui::ThemeId theme READ theme WRITE setTheme NOTIFY themeChanged FINAL)
    Q_PROPERTY(Wstui::ColorMode colorMode READ colorMode WRITE setColorMode NOTIFY colorModeChanged FINAL)
    Q_PROPERTY(QString colorModeName READ colorModeName NOTIFY colorModeChanged FINAL)
    Q_PROPERTY(
        Wstui::LayoutPreset layoutPreset READ layoutPreset WRITE setLayoutPreset NOTIFY layoutPresetChanged FINAL)
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged FINAL)
    Q_PROPERTY(bool noMouse READ noMouse WRITE setNoMouse NOTIFY noMouseChanged FINAL)
    Q_PROPERTY(bool followLoading READ followLoading NOTIFY followLoadingChanged FINAL)

public:
    explicit CaptureController(QObject *parent = nullptr);
    ~CaptureController() override;

    bool initialize(const char *executable, Wstui::InterfaceDiscovery discovery = Wstui::InterfaceDiscovery::Enabled);

    QAbstractItemModel *packets() { return &packets_; }
    QAbstractItemModel *protocol() { return &protocol_; }
    PacketListModel &packetSource() { return packet_source_; }
    PacketListProxyModel &packetProxy() { return packets_; }

    QString bytes() const;
    QByteArray rawBytes() const { return bytes_; }
    QString status() const { return status_; }
    QString filter() const { return filter_; }
    QString filename() const { return filename_; }
    int selectedRow() const { return selectedRow_; }
    int totalCount() const { return static_cast<int>(capture_.count); }
    int visibleCount() const { return packets_.rowCount(); }
    int selectedFrame() const { return capture_.current_frame ? static_cast<int>(capture_.current_frame->num) : 0; }
    int byteCount() const { return static_cast<int>(bytes_.size()); }
    int fieldStart() const { return fieldStart_; }
    int fieldLength() const { return fieldLength_; }
    int selectedByte() const { return selectedByte_; }
    qint64 loadMs() const { return loadMs_; }
    qint64 filterMs() const { return filterMs_; }
    bool busy() const { return busy_; }
    void setBusy(bool busy);

    bool isCapturing() const { return capturing_; }
    bool isCaptureStopped() const { return captureStopped_; }
    QString captureInterface() const { return captureInterface_; }
    QVariantList interfaceList() const { return interfaceList_; }
    bool isInterfacePickerOpen() const { return interfacePickerOpen_; }
    void setInterfacePickerOpen(bool open);
    int interfaceStatsRevision() const { return interfaceStatsRevision_; }

    Q_INVOKABLE QList<int> pointsFor(const QString &ifaceName) const;
    Q_INVOKABLE bool interfaceIsActive(const QString &ifaceName) const;
    Q_INVOKABLE unsigned interfaceRate(const QString &ifaceName) const;

    QString logPath() const { return logPath_; }
    void setLogPath(const QString &path);

    QList<int> rateHistory() const { return rateHistory_; }
    QString trafficRateFormatted() const { return trafficRateFormatted_; }
    QString totalBytesFormatted() const;
    static QString formatBytes(qint64 bytes);

    Q_INVOKABLE QVariantList columns(int width) const;
    Q_INVOKABLE bool open(const QString &path);
    Q_INVOKABLE void close();
    Q_INVOKABLE void selectRow(int row);
    Q_INVOKABLE void selectField(int start, int length);
    Q_INVOKABLE void clearFieldSelection();
    Q_INVOKABLE QModelIndex findFieldAtOffset(int offset) const;
    Q_INVOKABLE void selectByte(int offset);
    Q_INVOKABLE bool applyFilter(const QString &filter);
    Q_INVOKABLE void clearFilter() { applyFilter(QString()); }
    Q_INVOKABLE QVariantMap filterSuggestions(const QString &filterText, int cursorPosition = -1) const;

    QString selectedProtocol() const;
    QString selectedStream() const;
    int selectedStreamId() const;
    QString selectedStreamProto() const;

    Q_INVOKABLE bool followStream();
    QVariantMap followStreamData(int streamIndex = -1, Wstui::FollowDirection direction = Wstui::FollowDirection::Both,
                                 Wstui::FollowFormat format = Wstui::FollowFormat::Ascii,
                                 const QString &protocol = QString());
    Q_INVOKABLE void requestFollowStream(int streamIndex = -1,
                                         Wstui::FollowDirection direction = Wstui::FollowDirection::Both,
                                         Wstui::FollowFormat format = Wstui::FollowFormat::Ascii);
    Q_INVOKABLE void refreshFollowStream(int streamIndex = -1,
                                         Wstui::FollowDirection direction = Wstui::FollowDirection::Both,
                                         Wstui::FollowFormat format = Wstui::FollowFormat::Ascii);
    bool followLoading() const;
    Q_INVOKABLE void closeFollowStream();
    void clearFollowStreamCache() { followStream_.clearFollowStreamCache(); }

    Wstui::ThemeId theme() const { return theme_; }
    void setTheme(Wstui::ThemeId theme);

    Wstui::ColorMode colorMode() const { return colorizer_.colorMode(); }
    void setColorMode(Wstui::ColorMode mode);
    void applyCliColorMode(Wstui::ColorMode mode);
    QString colorModeName() const { return colorizer_.colorModeName(); }
    Q_INVOKABLE void nextColorMode();
    Q_INVOKABLE void prevColorMode();

    Wstui::LayoutPreset layoutPreset() const { return layoutPreset_; }
    void setLayoutPreset(Wstui::LayoutPreset preset);
    QString layout() const { return layout_; }
    void setLayout(const QString &layout);
    Q_INVOKABLE void resetLayout();

    void loadSettings();
    void saveSettings();
    Q_INVOKABLE void flushSettings();

    Q_INVOKABLE bool startCapture(const QString &iface = QString(), const QString &cfilter = QString(),
                                  int maxPackets = 0);
    Q_INVOKABLE void stopCapture();
    Q_INVOKABLE void toggleCapture();
    Q_INVOKABLE void restartCapture();
    Q_INVOKABLE QVariantList refreshInterfaces();
    QString lastInterfaceError() const { return lastInterfaceError_; }

    bool noMouse() const { return noMouse_; }
    void setNoMouse(bool value);

    Q_INVOKABLE QString selectedPacketSummary() const;
    Q_INVOKABLE QString selectedBytesHex() const;

    Q_INVOKABLE void report(const QString &message);
    void clearSelection();
    capture_file *capture() { return &capture_; }
    void onCaptureSessionEvent(int event, capture_session *session);

signals:
    void busyChanged();
    void changed();
    void bytesChanged();
    void statusChanged();
    void selectedPacketChanged();
    void streamInfoChanged();
    void timingsChanged();
    void totalCountChanged();
    void visibleCountChanged();
    void filterChanged();
    void highlightChanged();
    void selectedByteChanged();
    void capturingChanged();
    void captureInterfaceChanged();
    void interfaceListChanged();
    void interfacePickerOpenChanged();
    void interfaceStatsUpdated();
    void logPathChanged();
    void trafficRateChanged();
    void themeChanged();
    void colorModeChanged();
    void layoutPresetChanged();
    void layoutChanged();
    void noMouseChanged();
    void followLoadingChanged();
    void followStreamReady(const QVariantMap &data);

private:
    enum class PendingAction : uint8_t {
        None = 0,
        Close = 1,
        Open = 2,
        StartCapture = 3,
    };

    void updateTrafficRate();
    void updateSparklineFromDistribution();
    void resetTrafficRate(bool clearHistory);
    void onInterfaceStatsUpdated();
    void executePendingAction();
    void syncVisibleCount();
    void teardownLiveCapture();
    void scheduleSaveSettings();
    void invalidateBytesCache();
    QString formatBytesAnsi() const;

    mutable QString cachedBytesFormatted_;
    mutable bool bytesDirty_ = true;

    FilterSuggestionService filterSuggestions_;
    FollowStreamService followStream_;

    capture_file capture_ = {};
    capture_options capture_opts_ = {};
    capture_session cap_session_ = {};
    info_data_t info_data_ = {};

    TuiPacketColorizer colorizer_;
    PacketListModel packet_source_;
    PacketListProxyModel packets_;
    TuiProtoTreeModel protocol_;
    QByteArray bytes_;
    QString status_;
    QString filter_;
    QString filename_;
    Wstui::ThemeId theme_ = Wstui::ThemeId::WiresharkDark;
    Wstui::LayoutPreset layoutPreset_ = Wstui::LayoutPreset::Auto;
    QString layout_;
    QString logPath_;
    qint64 loadMs_ = 0;
    qint64 filterMs_ = 0;
    int selectedRow_ = -1;
    int fieldStart_ = -1;
    int fieldLength_ = 0;
    int selectedByte_ = -1;
    bool busy_ = false;
    bool initialized_ = false;

    bool capturing_ = false;
    bool captureStopped_ = false;
    bool captureStopping_ = false;
    PendingAction pendingAction_ = PendingAction::None;
    QString pendingPath_;
    QString pendingIface_;
    QString pendingCfilter_;
    int pendingMaxPackets_ = 0;
    bool interfacePickerOpen_ = false;
    QString captureInterface_;
    QString captureFilter_;
    QVariantList interfaceList_;
    QString lastInterfaceError_;
    int maxPackets_ = 0;
    int lastVisibleCount_ = 0;
    quint64 reportSerial_ = 0;
    quint64 captureStatusSerial_ = 0;

    QTimer rateTimer_;
    QTimer saveSettingsTimer_;
    bool settingsDirty_ = false;
    int pps_ = 0;
    qint64 bytesPerSec_ = 0;
    QString trafficRateFormatted_ = QStringLiteral("0 pps (0 B/s)");
    QList<int> rateHistory_;
    int lastPacketCount_ = 0;
    qint64 lastBytesCount_ = 0;
    bool noMouse_ = false;

    InterfaceStatistics *interfaceStats_ = nullptr;
    int interfaceStatsRevision_ = 0;
};

extern CaptureController *terminalController;
