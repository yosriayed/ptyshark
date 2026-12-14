// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QByteArray>
#include <QVariantList>
#include <QTimer>
#include <QList>
#include <QtQml/qqmlregistration.h>
#include <ui/qt/models/packet_list_model.h>
#include <ui/qt/models/packet_list_proxy_model.h>
#include "models/tui_packet_colorizer.h"
#include "models/tui_proto_tree_model.h"
#include "services/filter_suggestion_service.h"
#include "services/follow_stream_service.h"

#include <ui/capture_opts.h>
#include <ui/capture.h>
#include <capture/capture_session.h>
#include <capture/capture_ifinfo.h>
#include <epan/follow.h>

class InterfaceStatistics;

class CaptureController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("CaptureController is instantiated by C++")
    Q_DISABLE_COPY_MOVE(CaptureController)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QAbstractItemModel *packets READ packets CONSTANT)
    Q_PROPERTY(QAbstractItemModel *protocol READ protocol CONSTANT)
    Q_PROPERTY(QString bytes READ bytes NOTIFY bytesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString filter READ filter NOTIFY filterChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectedPacketChanged)
    Q_PROPERTY(QString filename READ filename NOTIFY changed)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY totalCountChanged)
    Q_PROPERTY(int visibleCount READ visibleCount NOTIFY visibleCountChanged)
    Q_PROPERTY(QString selectedProtocol READ selectedProtocol NOTIFY selectedPacketChanged)
    Q_PROPERTY(QString selectedStream READ selectedStream NOTIFY streamInfoChanged)
    Q_PROPERTY(int selectedStreamId READ selectedStreamId NOTIFY streamInfoChanged)
    Q_PROPERTY(QString selectedStreamProto READ selectedStreamProto NOTIFY streamInfoChanged)
    Q_PROPERTY(int selectedFrame READ selectedFrame NOTIFY selectedPacketChanged)
    Q_PROPERTY(int byteCount READ byteCount NOTIFY selectedPacketChanged)
    Q_PROPERTY(qint64 loadMs READ loadMs NOTIFY timingsChanged)
    Q_PROPERTY(qint64 filterMs READ filterMs NOTIFY timingsChanged)
    Q_PROPERTY(int fieldStart READ fieldStart NOTIFY highlightChanged)
    Q_PROPERTY(int fieldLength READ fieldLength NOTIFY highlightChanged)
    Q_PROPERTY(int selectedByte READ selectedByte NOTIFY selectedByteChanged)
    Q_PROPERTY(bool capturing READ isCapturing NOTIFY capturingChanged)
    Q_PROPERTY(bool captureStopped READ isCaptureStopped NOTIFY capturingChanged)
    Q_PROPERTY(QString captureInterface READ captureInterface NOTIFY captureInterfaceChanged)
    Q_PROPERTY(QString captureFilter READ captureFilter NOTIFY captureFilterChanged)
    Q_PROPERTY(QVariantList interfaceList READ interfaceList NOTIFY interfaceListChanged)
    Q_PROPERTY(bool interfacePickerOpen READ isInterfacePickerOpen WRITE setInterfacePickerOpen NOTIFY interfacePickerOpenChanged)
    Q_PROPERTY(int interfaceStatsRevision READ interfaceStatsRevision NOTIFY interfaceStatsUpdated)
    Q_PROPERTY(QString logPath READ logPath WRITE setLogPath NOTIFY logPathChanged)
    Q_PROPERTY(QString sparkline READ sparkline NOTIFY trafficRateChanged)
    Q_PROPERTY(QList<int> rateHistory READ rateHistory NOTIFY trafficRateChanged)
    Q_PROPERTY(int packetsPerSecond READ packetsPerSecond NOTIFY trafficRateChanged)
    Q_PROPERTY(int peakPacketsPerSecond READ peakPacketsPerSecond NOTIFY trafficRateChanged)
    Q_PROPERTY(qint64 bytesPerSecond READ bytesPerSecond NOTIFY trafficRateChanged)
    Q_PROPERTY(QString trafficRateFormatted READ trafficRateFormatted NOTIFY trafficRateChanged)
    Q_PROPERTY(QString totalBytesFormatted READ totalBytesFormatted NOTIFY totalCountChanged)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(int colorMode READ colorMode WRITE setColorMode NOTIFY colorModeChanged)
    Q_PROPERTY(QString colorModeName READ colorModeName NOTIFY colorModeChanged)
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged)
    Q_PROPERTY(bool noMouse READ noMouse WRITE setNoMouse NOTIFY noMouseChanged)
    Q_PROPERTY(bool followLoading READ followLoading NOTIFY followLoadingChanged)
public:
    explicit CaptureController(QObject *parent = nullptr);
    ~CaptureController() override;
    bool initialize(const char *executable, bool discoverInterfaces = true);
    QAbstractItemModel *packets() const { return const_cast<PacketListProxyModel *>(&packets_); }
    QAbstractItemModel *protocol() const { return const_cast<TuiProtoTreeModel *>(&protocol_); }
    PacketListModel &packetSource() { return packet_source_; }
    PacketListProxyModel &packetProxy() { return packets_; }
    QString bytes() const;
    QByteArray rawBytes() const { return bytes_; }
    QString status() const { return status_; }
    QString filter() const { return filter_; }
    QString filename() const { return filename_; }
    int selectedRow() const { return selectedRow_; }
    int totalCount() const { return capture_.count; }
    int visibleCount() const { return packets_.rowCount(); }
    int selectedFrame() const { return capture_.current_frame ? capture_.current_frame->num : 0; }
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
    QString captureFilter() const { return captureFilter_; }
    QVariantList interfaceList() const { return interfaceList_; }
    bool isInterfacePickerOpen() const { return interfacePickerOpen_; }
    Q_INVOKABLE void setInterfacePickerOpen(bool open);
    int interfaceStatsRevision() const { return interfaceStatsRevision_; }
    Q_INVOKABLE QString interfaceActivity(const QString &ifaceName, int width = 14) const;
    Q_INVOKABLE QList<int> pointsFor(const QString &ifaceName) const;
    Q_INVOKABLE bool interfaceIsActive(const QString &ifaceName) const;
    Q_INVOKABLE unsigned interfaceRate(const QString &ifaceName) const;
    Q_INVOKABLE void startInterfaceStats();
    Q_INVOKABLE void pauseInterfaceStats();
    QString logPath() const { return logPath_; }
    void setLogPath(const QString &path) {
        if (logPath_ != path) {
            logPath_ = path;
            emit logPathChanged();
        }
    }
    QString sparkline() const { return sparkline_; }
    QList<int> rateHistory() const { return rateHistory_; }
    int packetsPerSecond() const { return pps_; }
    int peakPacketsPerSecond() const { return peakPps_; }
    qint64 bytesPerSecond() const { return bytesPerSec_; }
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
    Q_INVOKABLE void clearFilter() { applyFilter(""); }
    Q_INVOKABLE QVariantMap getFilterSuggestions(const QString &filterText, int cursorPosition = -1) const;
    Q_INVOKABLE QString selectedProtocol() const;
    Q_INVOKABLE bool followProtocol();
    Q_INVOKABLE QString selectedStream() const;
    Q_INVOKABLE int selectedStreamId() const;
    Q_INVOKABLE QString selectedStreamProto() const;
    Q_INVOKABLE bool followStream();
    QVariantMap getFollowStreamData(int streamIndex = -1, int direction = 0, int format = 0,
                                  const QString &protocol = QString());
    Q_INVOKABLE void requestFollowStream(int streamIndex = -1, int direction = 0, int format = 0, bool isLiveUpdate = false);
    bool followLoading() const;
    Q_INVOKABLE void closeFollowStream();
    void clearFollowStreamCache() { followStream_.clearFollowStreamCache(); }
    bool readMoreFrames(qint64 targetFrames);
    QString theme() const { return theme_; }
    Q_INVOKABLE void setTheme(const QString &theme, bool persist = true);
    int colorMode() const { return static_cast<int>(colorizer_.colorMode()); }
    Q_INVOKABLE void setColorMode(int mode, bool persist = true);
    QString colorModeName() const { return colorizer_.colorModeName(); }
    Q_INVOKABLE void nextColorMode();
    QString layout() const { return layout_; }
    Q_INVOKABLE void setLayout(const QString &layout, bool persist = true);
    Q_INVOKABLE void resetLayout();
    void loadSettings();
    void saveSettings();

    Q_INVOKABLE bool startCapture(const QString &iface = QString(), const QString &cfilter = QString(), int maxPackets = 0);
    Q_INVOKABLE void stopCapture();
    Q_INVOKABLE void toggleCapture();
    Q_INVOKABLE void restartCapture();
    Q_INVOKABLE QVariantList refreshInterfaces();
    QString lastInterfaceError() const { return lastInterfaceError_; }

    bool noMouse() const { return noMouse_; }
    void setNoMouse(bool value) {
        if (noMouse_ != value) {
            noMouse_ = value;
            emit noMouseChanged();
        }
    }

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
    void captureFilterChanged();
    void interfaceListChanged();
    void interfacePickerOpenChanged();
    void interfaceStatsUpdated();
    void logPathChanged();
    void trafficRateChanged();
    void themeChanged();
    void colorModeChanged();
    void layoutChanged();
    void noMouseChanged();
    void followLoadingChanged();
    void followStreamReady(const QVariantMap &data);

private:
    enum PendingAction : uint8_t {
        PendingNone,
        PendingClose,
        PendingOpen,
        PendingStartCapture,
    };
    void updateTrafficRate();
    void updateSparklineFromDistribution();
    void onInterfaceStatsUpdated();
    void executePendingAction();
    void syncVisibleCount();
    void teardownLiveCapture();
    void invalidateBytesCache();
    QString formatBytesAnsi() const;

    mutable QString cachedBytesFormatted_;
    mutable bool bytesDirty_ = true;

    FilterSuggestionService filterSuggestions_;
    FollowStreamService followStream_;

    capture_file capture_{};
    capture_options capture_opts_{};
    capture_session cap_session_{};
    info_data_t info_data_{};

    TuiPacketColorizer colorizer_;
    PacketListModel packet_source_;
    PacketListProxyModel packets_;
    TuiProtoTreeModel protocol_;
    QByteArray bytes_;
    QString status_, filter_, filename_;
    QString theme_ = QStringLiteral("ws-dark");
    QString layout_;
    QString logPath_;
    qint64 loadMs_ = 0, filterMs_ = 0;
    int selectedRow_ = -1;
    int fieldStart_ = -1;
    int fieldLength_ = 0;
    int selectedByte_ = -1;
    bool busy_ = false;
    bool initialized_ = false;

    bool capturing_ = false;
    bool captureStopped_ = false;
    bool captureStopping_ = false;
    PendingAction pendingAction_ = PendingNone;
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
    int pps_ = 0;
    int peakPps_ = 0;
    qint64 bytesPerSec_ = 0;
    QString sparkline_ = "                ";
    QString trafficRateFormatted_ = "0 pps (0 B/s)";
    QList<int> rateHistory_;
    int lastPacketCount_ = 0;
    qint64 lastBytesCount_ = 0;
    bool noMouse_ = false;

    InterfaceStatistics *interfaceStats_ = nullptr;
    int interfaceStatsRevision_ = 0;
};
extern CaptureController *terminalController;
