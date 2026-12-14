// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "core/capture_controller.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QStringList>
#include <algorithm>
#include <cstring>

#include "file.h"
#include <epan/column.h>
#include <epan/dfilter/dfilter.h>
#include <epan/epan_dissect.h>
#include <epan/prefs.h>
#include <epan/proto.h>
#include <ui/qt/utils/field_information.h>
#include <wsutil/buffer.h>

CaptureController::CaptureController(QObject *parent)
    : QObject(parent), packet_source_(nullptr, &capture_), settings_(&colorizer_, this)
{
    packets_.setSourceModel(&packet_source_);
    colorizer_.attach(&packet_source_);
    telemetry_.bindCapture(&capture_);

    connect(&packets_, &PacketListProxyModel::statusMessage, this, &CaptureController::report);
    connect(&packets_, &QAbstractItemModel::rowsInserted, this, &CaptureController::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::rowsRemoved, this, &CaptureController::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::modelReset, this, &CaptureController::syncVisibleCount);

    connect(&interfaces_, &InterfaceListModel::reportMessage, this, &CaptureController::report);
    connect(&followStream_, &FollowStreamModel::reportMessage, this, &CaptureController::report);

    followStream_.setContextProvider([this]() -> FollowStreamContext {
        return FollowStreamContext{
            &capture_, selectedRow_, packets_.rowCount(), busy_, runtime_.isInitialized(),
        };
    });

    LiveCaptureHost host;
    host.capture = &capture_;
    host.interfaces = &interfaces_;
    host.telemetry = &telemetry_;
    host.isInitialized = [this]() { return runtime_.isInitialized(); };
    host.isBusy = [this]() { return busy_; };
    host.setBusy = [this](bool busy) { setBusy(busy); };
    host.reportSerial = [this]() { return reportSerial_; };
    host.report = [this](const QString &msg) { report(msg); };
    host.closeCapture = [this]() { close(); };
    host.openCapture = [this](const QString &path) { open(path); };
    host.setFilename = [this](const QString &name) { setFilename(name); };
    host.filename = [this]() { return filename_; };
    host.onLivePacketsArrived = [this]() {
        packets_.flushVisibleRows();
        telemetry_.syncTotalBytes();
        emit totalCountChanged();
        syncVisibleCount();
    };
    host.onCaptureFinished = [this]() {
        packets_.flushVisibleRows();
        telemetry_.syncTotalBytes();
        emit totalCountChanged();
        syncVisibleCount();
    };
    liveCapture_.bindHost(std::move(host));
}

CaptureController::~CaptureController()
{
    settings_.flush();
    followStream_.shutdown();
    interfaces_.shutdown();
    liveCapture_.teardown();

    setBusy(false);
    close();
    colorizer_.detach();

    liveCapture_.cleanupSession();
    if (cfCallbackRegistered_) {
        cf_callback_remove(captureEventCallback, this);
        cfCallbackRegistered_ = false;
    }
    runtime_.cleanupCaptureFile(&capture_);
}

void CaptureController::captureEventCallback(int event, void *, void *userData)
{
    auto *controller = static_cast<CaptureController *>(userData);
    if (controller && event == cf_cb_file_closing) {
        controller->clearSelection();
    }
}

void CaptureController::onTerminalReport(const QString &message)
{
    report(message);
}

QString CaptureController::terminalStatus() const
{
    return status_;
}

unsigned CaptureController::terminalPacketCount() const
{
    return capture_.count;
}

void CaptureController::onTerminalPacketListClear()
{
    clearSelection();
    packet_source_.clear();
}

void CaptureController::onTerminalPacketListThawed()
{
    packets_.flushVisibleRows();
}

bool CaptureController::initialize(const char *executable, Wstui::InterfaceDiscovery discovery)
{
    if (runtime_.isInitialized()) {
        return true;
    }

    QString initError;
    if (!runtime_.initialize(executable, &capture_, this, initError)) {
        if (!initError.isEmpty()) {
            report(initError);
        }
        return false;
    }

    cf_callback_add(captureEventCallback, this);
    cfCallbackRegistered_ = true;

    liveCapture_.initializeSession();
    if (discovery == Wstui::InterfaceDiscovery::Enabled) {
        interfaces_.refresh();
    }

    packet_source_.resetColumns();
    settings_.setPersistenceReady(true);
    settings_.load();
    interfaces_.startStatsIfNeeded();
    return true;
}

void CaptureController::setFilename(const QString &name)
{
    if (filename_ != name) {
        filename_ = name;
        emit filenameChanged();
    }
}

void CaptureController::setBusy(bool busy)
{
    if (busy_ != busy) {
        busy_ = busy;
        emit busyChanged();
        if (!busy_) {
            liveCapture_.notifyNotBusy();
        }
    }
}

void CaptureController::setLogPath(const QString &path)
{
    if (logPath_ != path) {
        logPath_ = path;
        emit logPathChanged();
    }
}

void CaptureController::setNoMouse(bool value)
{
    if (noMouse_ != value) {
        noMouse_ = value;
        emit noMouseChanged();
    }
}

void CaptureController::report(const QString &message)
{
    ++reportSerial_;
    status_ = message;
    emit statusChanged();
}

void CaptureController::syncVisibleCount()
{
    const int cur = packets_.rowCount();
    if (cur != lastVisibleCount_) {
        lastVisibleCount_ = cur;
        emit visibleCountChanged();
    }
}

void CaptureController::clearSelection()
{
    followStream_.invalidateStreamInfoCache();
    protocol_.setRootNode(nullptr, nullptr);
    if (capture_.edt || capture_.current_frame) {
        cf_unselect_packet(&capture_);
    }
    packetBytes_.clear();
    selectedRow_ = -1;
    emit selectedPacketChanged();
    emit streamInfoChanged();
}

void CaptureController::close()
{
    if (!runtime_.isInitialized() || busy_) {
        return;
    }
    if (liveCapture_.isActiveOrStopping()) {
        liveCapture_.queueClose();
        return;
    }
    setBusy(true);
    followStream_.stopWorker();
    followStream_.clearCache();
    clearSelection();
    if (capture_.state != FILE_CLOSED) {
        cf_close(&capture_);
    }
    cf_filter_packets(&capture_, nullptr, false);
    packet_source_.clear();
    if (!filter_.isEmpty()) {
        filter_.clear();
        emit filterChanged();
    }
    setFilename(QString());
    telemetry_.clearTimings();
    setBusy(false);
    liveCapture_.resetAfterClose();
    telemetry_.resetRate(true);
    telemetry_.syncTotalBytes();
    emit totalCountChanged();
    syncVisibleCount();
}

bool CaptureController::open(const QString &path)
{
    if (!runtime_.isInitialized() || busy_) {
        return false;
    }
    if (liveCapture_.isActiveOrStopping()) {
        liveCapture_.queueOpen(path);
        return true;
    }
    close();
    liveCapture_.clearInterfaceState();
    setBusy(true);
    report(QStringLiteral("Loading ") + path);
    const quint64 preOpenSerial = reportSerial_;
    QElapsedTimer timer;
    timer.start();
    int error = 0;
    const QByteArray filename = path.toUtf8();
    if (cf_open(&capture_, filename.constData(), WTAP_TYPE_AUTO, false, &error) != CF_OK) {
        setBusy(false);
        if (reportSerial_ == preOpenSerial) {
            report(QString::fromUtf8(wtap_strerror(error)));
        }
        return false;
    }
    setFilename(QFileInfo(path).fileName());
    const auto result = cf_read(&capture_, false);
    packets_.flushVisibleRows();
    setBusy(false);
    telemetry_.syncTotalBytes();
    emit totalCountChanged();
    syncVisibleCount();
    if (result != CF_READ_OK) {
        if (capture_.state == FILE_CLOSED) {
            setFilename(QString());
        }
        clearSelection();
        return false;
    }
    const qint64 elapsed = timer.elapsed();
    telemetry_.setLoadMs(elapsed);
    telemetry_.updateFromDistribution();
    selectRow(packets_.rowCount() ? 0 : -1);
    report(QStringLiteral("%1 packets | loaded in %2 ms").arg(capture_.count).arg(elapsed));
    return true;
}

void CaptureController::selectRow(int row)
{
    if (busy_) {
        return;
    }
    frame_data *frame = (row >= 0 && row < packets_.rowCount()) ? packets_.getRowFdata(row) : nullptr;
    if (frame && row == selectedRow_ && capture_.current_frame == frame && capture_.edt) {
        return;
    }
    setBusy(true);
    if (frame) {
        // Detach protocol tree before cf_select_packet() frees the previous epan_dissect_t.
        protocol_.setRootNode(nullptr, nullptr);
        cf_select_packet(&capture_, frame);
        if (capture_.current_frame == frame && capture_.edt) {
            selectedRow_ = row;
            protocol_.setRootNode(capture_.edt->tree, capture_.edt->tvb);
            packetBytes_.setBytes(QByteArray(reinterpret_cast<const char *>(ws_buffer_start_ptr(&capture_.rec.data)),
                                             static_cast<qsizetype>(frame->cap_len)));
            followStream_.invalidateStreamInfoCache();
            emit selectedPacketChanged();
            emit streamInfoChanged();
        } else {
            clearSelection();
        }
    } else {
        clearSelection();
    }
    setBusy(false);
}

bool CaptureController::applyFilter(const QString &filter)
{
    if (busy_ || capture_.state == FILE_CLOSED) {
        return false;
    }
    QByteArray expression = filter.toUtf8();
    dfilter_t *compiled = nullptr;
    df_error_t *error = nullptr;
    if (!dfilter_compile(expression.constData(), &compiled, &error)) {
        report(QString::fromUtf8(error->msg));
        df_error_free(&error);
        return false;
    }
    dfilter_free(compiled);
    const unsigned selected = capture_.current_frame ? capture_.current_frame->num : 0;
    setBusy(true);
    clearSelection();
    report(QStringLiteral("Applying filter..."));
    QElapsedTimer timer;
    timer.start();
    // cf_filter_packets makes its own copy.
    const auto result = cf_filter_packets(&capture_, expression.data(), false);
    packets_.flushVisibleRows();
    packet_source_.invalidateAllColumnStrings();
    setBusy(false);
    syncVisibleCount();
    if (result != CF_OK) {
        return false;
    }
    filter_ = filter;
    const qint64 elapsed = timer.elapsed();
    telemetry_.setFilterMs(elapsed);
    emit filterChanged();
    int row = selected ? packets_.packetNumberToRow(selected) : -1;
    if (row < 0 && packets_.rowCount()) {
        row = 0;
    }
    selectRow(row);
    report(
        QStringLiteral("%1 / %2 packets | filter in %3 ms").arg(packets_.rowCount()).arg(capture_.count).arg(elapsed));
    return true;
}

QString CaptureController::selectedProtocol() const
{
    if (selectedRow_ < 0 || selectedRow_ >= packets_.rowCount()) {
        return QString();
    }

    if (capture_.edt && capture_.edt->tree) {
        proto_node *highestNode = nullptr;
        for (proto_node *node = capture_.edt->tree->first_child; node != nullptr; node = node->next) {
            if (node->finfo && node->finfo->hfinfo && node->finfo->hfinfo->abbrev) {
                const char *abbrev = node->finfo->hfinfo->abbrev;
                if (std::strcmp(abbrev, "frame") != 0 && std::strcmp(abbrev, "geninfo") != 0) {
                    highestNode = node;
                }
            }
        }
        if (highestNode && highestNode->finfo && highestNode->finfo->hfinfo && highestNode->finfo->hfinfo->abbrev) {
            const char *abbrev = highestNode->finfo->hfinfo->abbrev;
            if (proto_get_id_by_filter_name(abbrev) != -1) {
                return QString::fromUtf8(abbrev).trimmed();
            }
        }
    }

    for (int col = 0; col < static_cast<int>(prefs.num_cols); ++col) {
        if (get_column_format(col) == COL_PROTOCOL) {
            const QString colProto =
                packets_.data(packets_.index(selectedRow_, col), Qt::DisplayRole).toString().trimmed().toLower();
            if (!colProto.isEmpty()) {
                if (proto_get_id_by_filter_name(colProto.toUtf8().constData()) != -1) {
                    return colProto;
                }
                if (colProto.startsWith(QLatin1String("tls"))) {
                    return QStringLiteral("tls");
                }
                if (colProto == QLatin1String("dhcp")) {
                    return QStringLiteral("dhcp");
                }
                if (colProto.startsWith(QLatin1String("http"))) {
                    return QStringLiteral("http");
                }
                if (colProto == QLatin1String("dns")) {
                    return QStringLiteral("dns");
                }
                if (colProto == QLatin1String("ntp")) {
                    return QStringLiteral("ntp");
                }
            }
        }
    }

    return QString();
}

QString CaptureController::selectedStream() const
{
    return followStream_.selectedStream(&capture_, selectedRow_, packets_.rowCount());
}

int CaptureController::selectedStreamId() const
{
    return followStream_.selectedStreamId(&capture_, selectedRow_, packets_.rowCount());
}

QString CaptureController::selectedStreamProto() const
{
    return followStream_.selectedStreamProto(&capture_, selectedRow_, packets_.rowCount());
}

bool CaptureController::followCurrentStream()
{
    const auto info = followStream_.streamInfo(&capture_, selectedRow_, packets_.rowCount());
    if (!info.has_value() || info->filter.isEmpty()) {
        return false;
    }
    report(QStringLiteral("Following %1 stream %2").arg(info->protocol).arg(info->streamId));
    return applyFilter(info->filter);
}

QVariantMap CaptureController::followStreamData(int streamIndex, Wstui::FollowDirection direction,
                                                Wstui::FollowFormat format, const QString &protocol)
{
    if (busy_) {
        return {{QStringLiteral("valid"), false}};
    }
    setBusy(true);
    FollowStreamRequest req;
    req.capture = &capture_;
    req.selectedRow = selectedRow_;
    req.rowCount = packets_.rowCount();
    req.busy = false;
    req.initialized = runtime_.isInitialized();
    req.streamIndex = streamIndex;
    req.direction = direction;
    req.format = format;
    req.protocol = protocol;
    auto res = followStream_.followStreamData(req);
    setBusy(false);
    return res;
}

QModelIndex CaptureController::findFieldAtOffset(int offset) const
{
    if (offset < 0 || !capture_.edt || !capture_.edt->tree || !capture_.edt->tvb) {
        return QModelIndex();
    }

    field_info *fi = proto_find_field_from_offset(capture_.edt->tree, static_cast<unsigned>(offset), capture_.edt->tvb);
    if (!fi) {
        return QModelIndex();
    }

    FieldInformation finfo(fi);
    return protocol_.findFieldInformation(&finfo);
}

QModelIndex CaptureController::selectByteAt(int offset)
{
    if (offset < 0 || offset >= packetBytes_.byteCount()) {
        return QModelIndex();
    }

    int fStart = -1;
    int fLen = 0;
    QModelIndex matchedIndex;

    if (capture_.edt && capture_.edt->tree && capture_.edt->tvb) {
        field_info *fi =
            proto_find_field_from_offset(capture_.edt->tree, static_cast<unsigned>(offset), capture_.edt->tvb);
        if (fi) {
            FieldInformation finfo(fi);
            matchedIndex = protocol_.findFieldInformation(&finfo);
            tvbuff_t *primaryDs = protocol_.primaryDataSource();
            if (fi->ds_tvb && (!primaryDs || fi->ds_tvb == primaryDs)) {
                const unsigned tvbLen = tvb_captured_length(fi->ds_tvb);
                int start = fi->start;
                int length = fi->length;
                if (start >= 0 && static_cast<unsigned>(start) >= tvbLen) {
                    if (fi->appendix_length > 0 && static_cast<unsigned>(fi->appendix_start) < tvbLen) {
                        start = static_cast<int>(fi->appendix_start);
                        length = static_cast<int>(fi->appendix_length);
                    }
                }
                if (length > 0 && start >= 0) {
                    fStart = start;
                    fLen = length;
                }
            }
        }
    }

    packetBytes_.selectByteAndField(offset, fStart, fLen);
    return matchedIndex;
}

QVariantList CaptureController::columns(int width) const
{
    QVariantList columns;
    int remaining = width;
    int infoColumn = -1;
    for (int col = 0; col < packets_.columnCount(); ++col) {
        const int format = get_column_format(col);
        int cells = 10;
        switch (format) {
        case COL_NUMBER:
        case COL_NUMBER_DIS:
            cells = 7;
            break;
        case COL_DEF_SRC:
        case COL_DEF_DST:
            cells = 16;
            break;
        case COL_PROTOCOL:
            cells = 9;
            break;
        case COL_PACKET_LENGTH:
            cells = 7;
            break;
        case COL_INFO:
            cells = 0;
            infoColumn = col;
            break;
        case COL_TAG:
        case COL_DELTA_TIME:
        case COL_DELTA_TIME_DIS:
            cells = width < 138 ? 0 : 10;
            break;
        default:
            break;
        }
        remaining -= cells;
        columns.append(QVariantMap{
            {QStringLiteral("title"), packets_.headerData(col, Qt::Horizontal, Qt::DisplayRole).toString()},
            {QStringLiteral("width"), cells},
            {QStringLiteral("leftPadding"), 0},
            {QStringLiteral("rightPadding"), 1},
        });
    }
    if (infoColumn >= 0) {
        auto info = columns[infoColumn].toMap();
        info[QStringLiteral("width")] = (std::max)(8, remaining);
        columns[infoColumn] = info;
    }
    return columns;
}

QString CaptureController::selectedPacketSummary() const
{
    if (selectedRow_ < 0 || selectedRow_ >= packets_.rowCount()) {
        return QString();
    }
    QStringList cols;
    cols.reserve(packets_.columnCount());
    for (int col = 0; col < packets_.columnCount(); ++col) {
        cols.append(packets_.data(packets_.index(selectedRow_, col), Qt::DisplayRole).toString());
    }
    return cols.join(QLatin1Char('\t'));
}
