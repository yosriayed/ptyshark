// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "core/capture_session.h"
#include "app/app_context.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QScopeGuard>
#include <QStringList>
#include <algorithm>
#include <cstring>
#include <limits>

#include "file.h"
#include <epan/column.h>
#include <epan/dfilter/dfilter.h>
#include <epan/epan_dissect.h>
#include <epan/packet.h>
#include <epan/prefs.h>
#include <epan/proto.h>
#include <epan/timestamp.h>
#include <ui/packet_range.h>
#include <ui/qt/models/packet_list_record.h>
#include <ui/qt/utils/field_information.h>
#include <wiretap/wtap.h>
#include <wsutil/buffer.h>
#include <wsutil/file_compressed.h>
#include <wsutil/filesystem.h>

namespace
{

bool hasDisplayFilterDependentColumns(const column_info &cinfo)
{
    const bool deltaDisTime = (timestamp_get_type() == TS_DELTA_DIS);
    for (unsigned i = 0; i < cinfo.num_cols; ++i) {
        switch (cinfo.columns[i].col_fmt) {
        case COL_NUMBER_DIS:
        case COL_DELTA_TIME_DIS:
        case COL_CUMULATIVE_BYTES:
        case COL_CUSTOM:
            return true;
        case COL_CLS_TIME:
            if (deltaDisTime) {
                return true;
            }
            break;
        default:
            break;
        }
    }
    return false;
}

} // namespace

CaptureSession::CaptureSession(AppContext *app, QObject *parent)
    : QObject(parent), app_(app), packet_source_(nullptr, &capture_)
{
    packets_.setSourceModel(&packet_source_);
    colorizer_.attach(&packet_source_);
    telemetry_.bindCapture(&capture_);

    if (app_) {
        SettingsStore *settings = app_->settings();
        colorizer_.setTheme(settings->theme());
        colorizer_.setColorMode(settings->colorMode());
        connect(settings, &SettingsStore::themeChanged, this,
                [this, settings]() { colorizer_.setTheme(settings->theme()); });
        connect(settings, &SettingsStore::colorModeChanged, this,
                [this, settings]() { colorizer_.setColorMode(settings->colorMode()); });
    }

    connect(&packets_, &PacketListProxyModel::statusMessage, this, &CaptureSession::report);
    connect(&packets_, &PacketListProxyModel::sortStarted, this, [this](const QString &msg, bool *stopFlag) {
        sortDidStart_ = true;
        beginProgress(msg, stopFlag != nullptr, stopFlag);
    });
    connect(&packets_, &PacketListProxyModel::sortProgress, this,
            [this](int percent) { updateProgress(percent, QStringLiteral("%1%").arg(std::clamp(percent, 0, 100))); });
    connect(&packets_, &PacketListProxyModel::sortFinished, this, [this]() { endProgress(); });
    connect(&packets_, &QAbstractItemModel::rowsInserted, this, &CaptureSession::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::rowsRemoved, this, &CaptureSession::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::modelReset, this, &CaptureSession::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::layoutChanged, this, &CaptureSession::syncVisibleCount);

    connect(&followStream_, &FollowStreamModel::reportMessage, this, &CaptureSession::report);

    followStream_.setContextProvider([this]() -> FollowStreamContext {
        return FollowStreamContext{
            &capture_, selectedRow_, packets_.rowCount(), busy_, isInitialized(),
        };
    });

    LiveCaptureHost host;
    host.capture = &capture_;
    host.interfaces = app_ ? app_->interfaces() : nullptr;
    host.telemetry = &telemetry_;
    host.isInitialized = [this]() { return isInitialized(); };
    host.isBusy = [this]() { return busy_; };
    host.setBusy = [this](bool busy) { setBusy(busy); };
    host.reportSerial = [this]() { return reportSerial_; };
    host.report = [this](const QString &msg) { report(msg); };
    host.closeCapture = [this]() { close(); };
    host.openCapture = [this](const QString &path) { open(path); };
    host.setFilename = [this](const QString &name) { setFilename(name); };
    host.filename = [this]() { return filename_; };
    host.displayFilter = [this]() { return filter_; };
    host.applyDisplayFilter = [this](const QString &flt) { return applyFilter(flt); };
    host.onLivePacketsArrived = [this]() {
        packets_.flushVisibleRows();
        telemetry_.syncTotalBytes();
        emit totalCountChanged();
        syncVisibleCount();
        emit unsavedStateChanged();
    };
    host.onCaptureFinished = [this]() {
        packets_.flushVisibleRows();
        telemetry_.syncTotalBytes();
        emit totalCountChanged();
        syncVisibleCount();
        emit unsavedStateChanged();
    };
    liveCapture_.bindHost(std::move(host));
    connect(&liveCapture_, &LiveCaptureController::capturingChanged, this, &CaptureSession::unsavedStateChanged);
    connect(&liveCapture_, &LiveCaptureController::writeFileChanged, this, &CaptureSession::unsavedStateChanged);

    PacketSearchHost searchHost;
    searchHost.capture = &capture_;
    searchHost.packets = &packets_;
    searchHost.packetBytes = &packetBytes_;
    searchHost.isInitialized = [this]() { return isInitialized(); };
    searchHost.isBusy = [this]() { return busy_; };
    searchHost.setBusy = [this](bool busy) { setBusy(busy); };
    searchHost.selectRow = [this](int row) { selectRow(row); };
    searchHost.selectMatchedField = [this](field_info *fi) { onTerminalSelectFieldInfo(fi); };
    searchHost.report = [this](const QString &msg) { report(msg); };
    search_.bindHost(std::move(searchHost));

    if (app_ && app_->isInitialized()) {
        initialize();
    }
}

CaptureSession::~CaptureSession()
{
    if (app_ && app_->activeSession() == this) {
        app_->setActiveSession(nullptr);
    }
    followStream_.shutdown();
    liveCapture_.teardown();

    setBusy(false);
    close();
    restoreSortCacheLimit();
    colorizer_.detach();

    liveCapture_.cleanupSession();
    if (cfCallbackRegistered_) {
        cf_callback_remove(captureEventCallback, this);
        cfCallbackRegistered_ = false;
    }
    if (captureInitialized_) {
        g_free(capture_.sfilter);
        capture_.sfilter = nullptr;
        g_free(capture_.source);
        capture_.source = nullptr;
        col_cleanup(&capture_.cinfo);
        captureInitialized_ = false;
    }
}

void CaptureSession::captureEventCallback(int event, void *data, void *userData)
{
    if (auto *session = static_cast<CaptureSession *>(userData)) {
        session->handleCaptureFileEvent(event, data);
    }
}

void CaptureSession::handleCaptureFileEvent(int event, const void *data)
{
    if (data != &capture_) {
        return;
    }
    if (event == cf_cb_file_closing) {
        clearSelection();
        if (!busy_ && !liveCapture_.isCapturing()) {
            setFilename(QString());
        }
    }
}

void CaptureSession::onTerminalReport(const QString &message)
{
    report(message);
}

QString CaptureSession::terminalStatus() const
{
    return status_;
}

unsigned CaptureSession::terminalPacketCount() const
{
    return capture_.count;
}

void CaptureSession::onTerminalPacketListClear()
{
    clearSelection();
    packet_source_.clear();
}

void CaptureSession::onTerminalPacketListThawed()
{
    packets_.flushVisibleRows();
}

bool CaptureSession::onTerminalSelectFrame(struct _frame_data *fdata)
{
    if (!fdata) {
        clearSelection();
        return true;
    }
    const int row = packets_.packetNumberToRow(fdata->num);
    if (row < 0) {
        return false;
    }
    selectRowInternal(row);
    return selectedRow_ == row;
}

void CaptureSession::onTerminalProgressBegin(const QString &task, bool cancellable, bool *stopFlag)
{
    beginProgress(task, cancellable, stopFlag);
}

void CaptureSession::onTerminalProgressUpdate(int percent, const QString &status)
{
    updateProgress(percent, status);
}

void CaptureSession::onTerminalProgressEnd()
{
    endProgress();
}

void CaptureSession::beginProgress(const QString &task, bool cancellable, bool *stopFlag)
{
    progressActive_ = true;
    progressTask_ = task.isEmpty() ? QStringLiteral("Working") : task;
    progressStatus_.clear();
    progressPercent_ = 0;
    progressCancellable_ = cancellable && (stopFlag != nullptr);
    progressCancelled_ = false;
    lastOpCancelled_ = false;
    progressStopFlag_ = stopFlag;
    progressPumpTimer_.start();
    report(progressTask_);
    emit progressChanged();
}

void CaptureSession::updateProgress(int percent, const QString &status)
{
    const int clamped = std::clamp(percent, 0, 100);
    progressPercent_ = clamped;
    if (!status.isEmpty()) {
        progressStatus_ = status;
    }
    if (!progressCancelled_) {
        const QString msg = progressStatus_.isEmpty()
                                ? QStringLiteral("%1 (%2%)").arg(progressTask_).arg(progressPercent_)
                                : QStringLiteral("%1: %2").arg(progressTask_, progressStatus_);
        report(msg);
    }
    emit progressChanged();

    // Avoid pumping GLib sync_pipe callbacks while live capture is active/stopping,
    // preventing re-entrant cf_continue_tail / cf_close mutations mid-rescan or mid-search.
    if (!pumpingEvents_ && !liveCapture_.isActiveOrStopping() && QCoreApplication::instance() != nullptr &&
        (!progressPumpTimer_.isValid() || progressPumpTimer_.elapsed() >= 25)) {
        pumpingEvents_ = true;
        const auto resetPump = qScopeGuard([this] { pumpingEvents_ = false; });
        progressPumpTimer_.restart();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
}

void CaptureSession::endProgress()
{
    if (!progressActive_ && !progressStopFlag_) {
        return;
    }
    lastOpCancelled_ = progressCancelled_;
    progressActive_ = false;
    progressCancellable_ = false;
    progressCancelled_ = false;
    progressPercent_ = 0;
    progressTask_.clear();
    progressStatus_.clear();
    progressStopFlag_ = nullptr;
    emit progressChanged();
}

bool CaptureSession::cancelOperation()
{
    if (!progressActive_ || !progressCancellable_ || !progressStopFlag_ || progressCancelled_) {
        return false;
    }
    *progressStopFlag_ = true;
    progressCancelled_ = true;
    progressStatus_ = QStringLiteral("Cancelling...");
    report(QStringLiteral("Cancelling %1...").arg(progressTask_));
    emit progressChanged();
    return true;
}

bool CaptureSession::onTerminalSelectFieldInfo(struct field_info *fi)
{
    if (!fi || !capture_.edt || !capture_.edt->tree) {
        return false;
    }
    FieldInformation finfo(fi);
    const QModelIndex idx = protocol_.findFieldInformation(&finfo);
    if (!idx.isValid()) {
        return false;
    }
    const int start = protocol_.data(idx, static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldStart)).toInt();
    const int length = protocol_.data(idx, static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::FieldLength)).toInt();
    const int dsIdx = protocol_.data(idx, static_cast<int>(TuiProtoTreeModel::ProtoTreeRole::DataSourceIndex)).toInt();
    if (start >= 0 && length > 0) {
        packetBytes_.selectField(start, length, dsIdx);
    }
    emit matchedFieldRequested(idx);
    return true;
}

bool CaptureSession::hasUnsavedData() const
{
    if (capture_.state == FILE_CLOSED) {
        return false;
    }
    if (capture_.count == 0) {
        return false;
    }
    if (liveCapture_.isActiveOrStopping() && !liveCapture_.hasWriteFile()) {
        return true;
    }
    return cf_has_unsaved_data(const_cast<capture_file *>(&capture_));
}

bool CaptureSession::initialize()
{
    if (captureInitialized_) {
        return true;
    }
    if (!app_ || !app_->isInitialized()) {
        report(QStringLiteral("Wireshark runtime is not initialized"));
        return false;
    }

    cap_file_init(&capture_);
    build_column_format_array(&capture_.cinfo, prefs.num_cols, true);
    captureInitialized_ = true;

    cf_callback_add(captureEventCallback, this);
    cfCallbackRegistered_ = true;

    liveCapture_.initializeSession();
    packet_source_.resetColumns();
    return true;
}

bool CaptureSession::isInitialized() const
{
    return captureInitialized_ && app_ && app_->isInitialized();
}

AppContext *CaptureSession::app() const
{
    return app_.data();
}

void CaptureSession::setFilename(const QString &name)
{
    if (filename_ != name) {
        filename_ = name;
        emit filenameChanged();
    }
}

void CaptureSession::setBusy(bool busy)
{
    if (busy_ != busy) {
        busy_ = busy;
        emit busyChanged();
        if (!busy_) {
            liveCapture_.notifyNotBusy();
        }
    }
}

void CaptureSession::report(const QString &message)
{
    ++reportSerial_;
    status_ = message;
    emit statusChanged();
}

void CaptureSession::syncVisibleCount()
{
    const int cur = packets_.rowCount();
    if (cur != lastVisibleCount_) {
        lastVisibleCount_ = cur;
        emit visibleCountChanged();
    }
}

void CaptureSession::clearSelection()
{
    followStream_.invalidateStreamInfoCache();
    protocol_.setRootNode(nullptr, nullptr);
    packetBytes_.clear();
    if (capture_.edt || capture_.current_frame) {
        cf_unselect_packet(&capture_);
    }
    selectedRow_ = -1;
    emit selectedPacketChanged();
    emit packetFlagsChanged();
    emit streamInfoChanged();
}

void CaptureSession::close()
{
    closeInternal(false);
}

void CaptureSession::closeInternal(bool preserveStagedFilter)
{
    if (!isInitialized() || busy_) {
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
    if (!preserveStagedFilter) {
        cf_filter_packets(&capture_, nullptr, false);
    }
    packet_source_.clear();
    if (!preserveStagedFilter && !filter_.isEmpty()) {
        filter_.clear();
        emit filterChanged();
    }
    if (sortColumn_ != -1 || sortOrder_ != Qt::AscendingOrder) {
        sortColumn_ = -1;
        sortOrder_ = Qt::AscendingOrder;
        emit sortChanged();
    }
    restoreSortCacheLimit();
    setFilename(QString());
    telemetry_.clearTimings();
    setBusy(false);
    liveCapture_.resetAfterClose();
    telemetry_.resetRate(true);
    telemetry_.syncTotalBytes();
    emit totalCountChanged();
    syncVisibleCount();
    emit packetFlagsChanged();
    emit unsavedStateChanged();
}

SaveCaptureResult CaptureSession::saveCapture(const QString &path, Ptyshark::SaveScope scope, bool allowOverwrite)
{
    auto fail = [this](const QString &msg, bool exists = false) -> SaveCaptureResult {
        if (!exists && !msg.isEmpty()) {
            report(msg);
        }
        SaveCaptureResult res;
        res.ok = false;
        res.exists = exists;
        res.error = msg;
        return res;
    };

    if (!isInitialized() || busy_) {
        return fail(QStringLiteral("Capture session is busy"));
    }
    if (capture_.state == FILE_CLOSED) {
        return fail(QStringLiteral("No capture is open"));
    }
    if (liveCapture_.isActiveOrStopping()) {
        return fail(QStringLiteral("Stop live capture before saving"));
    }

    const QString resolvedPath =
        app_ ? app_->fileBrowser()->resolvePath(path) : QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (resolvedPath.isEmpty()) {
        return fail(QStringLiteral("Enter a destination file path"));
    }

    const QFileInfo fi(resolvedPath);
    if (fi.isDir()) {
        return fail(QStringLiteral("Destination is a directory"));
    }
    if (!fi.dir().exists()) {
        return fail(QStringLiteral("Parent directory does not exist: %1").arg(fi.dir().path()));
    }

    const QByteArray encodedPath = resolvedPath.toUtf8();
    const bool isDisplayedExport = (scope == Ptyshark::SaveScope::DisplayedPackets);

    if (isDisplayedExport && capture_.filename && files_identical(capture_.filename, encodedPath.constData())) {
        return fail(QStringLiteral("Cannot export displayed packets onto the currently open capture file"));
    }

    if (fi.exists() && !allowOverwrite) {
        return fail(QStringLiteral("File already exists"), true);
    }

    // Infer compression and Wiretap file type from extension (default: pcapng).
    QString lower = resolvedPath.toLower();
    ws_compression_type compression = WS_FILE_UNCOMPRESSED;
    const QString suffix = fi.suffix().toLower();
    if (!suffix.isEmpty()) {
        const ws_compression_type detected = ws_extension_to_compression_type(suffix.toUtf8().constData());
        if (detected != WS_FILE_UNKNOWN_COMPRESSION && detected != WS_FILE_UNCOMPRESSED) {
            if (!ws_can_write_compression_type(detected)) {
                return fail(QStringLiteral("Compression format '.%1' is not supported for writing").arg(suffix));
            }
            compression = detected;
            lower.chop(suffix.length() + 1);
        }
    }

    unsigned saveFormat = static_cast<unsigned>(wtap_pcapng_file_type_subtype());
    bool discardComments = false;
    if (lower.endsWith(QLatin1String(".pcap")) || lower.endsWith(QLatin1String(".cap"))) {
        const int nsecType = wtap_pcap_nsec_file_type_subtype();
        if (nsecType >= 0 && capture_.cd_t == static_cast<unsigned>(nsecType)) {
            saveFormat = static_cast<unsigned>(nsecType);
        } else {
            saveFormat = static_cast<unsigned>(wtap_pcap_file_type_subtype());
        }
        discardComments = true;
    }

    const unsigned prevFrame = capture_.current_frame ? capture_.current_frame->num : 0;
    const int preSaveCount = static_cast<int>(capture_.count);
    const quint64 preSaveSerial = reportSerial_;
    setBusy(true);

    cf_write_status_t status = CF_WRITE_ERROR;
    int exportedCount = preSaveCount;
    if (isDisplayedExport) {
        packet_range_t range = {};
        packet_range_init(&range, &capture_);
        const auto cleanupRange = qScopeGuard([&] { packet_range_cleanup(&range); });
        range.process = range_process_all;
        range.process_filtered = true;
        range.include_dependents = true;
        exportedCount = static_cast<int>(range.displayed_cnt);
        status = cf_export_specified_packets(&capture_, encodedPath.constData(), &range, saveFormat, compression);
    } else {
        followStream_.stopWorker();
        followStream_.clearCache();
        status = cf_save_records(&capture_, encodedPath.constData(), saveFormat, compression, discardComments, false);
        packets_.flushVisibleRows();
    }

    setBusy(false);

    if (status != CF_WRITE_OK) {
        const QString errMsg = (reportSerial_ != preSaveSerial && !status_.isEmpty())
                                   ? status_
                                   : QStringLiteral("Failed to write capture to %1").arg(resolvedPath);
        return fail(errMsg);
    }

    int reportedCount = isDisplayedExport ? exportedCount : preSaveCount;
    bool closedAfterSave = false;
    if (!isDisplayedExport) {
        liveCapture_.clearInterfaceState();
        if (capture_.state != FILE_CLOSED) {
            reportedCount = static_cast<int>(capture_.count);
            setFilename(fi.fileName());
            if (discardComments) {
                packet_source_.invalidateAllColumnStrings();
                clearSelection();
            }
            int nextRow = prevFrame ? packets_.packetNumberToRow(prevFrame) : -1;
            if (nextRow < 0 && packets_.rowCount() > 0) {
                nextRow = 0;
            }
            selectRow(nextRow);
        } else {
            closedAfterSave = true;
            setFilename(QString());
            clearSelection();
            packet_source_.clear();
        }
        emit totalCountChanged();
        syncVisibleCount();
        emit unsavedStateChanged();
    }

    if (app_) {
        app_->settings()->recordRecentFile(resolvedPath);
    }
    const QString successMsg =
        isDisplayedExport
            ? QStringLiteral("Exported %1 displayed packets to %2").arg(reportedCount).arg(fi.fileName())
            : (closedAfterSave ? QStringLiteral("Saved %1 packets to %2 (capture closed during rescan)")
                                     .arg(reportedCount)
                                     .arg(fi.fileName())
                               : QStringLiteral("Saved %1 packets to %2").arg(reportedCount).arg(fi.fileName()));
    report(successMsg);
    SaveCaptureResult res;
    res.ok = true;
    res.exists = false;
    res.path = resolvedPath;
    res.count = reportedCount;
    res.message = successMsg;
    return res;
}

bool CaptureSession::open(const QString &path)
{
    if (!isInitialized() || busy_) {
        return false;
    }
    if (liveCapture_.isActiveOrStopping()) {
        liveCapture_.queueOpen(path);
        return true;
    }
    closeInternal(capture_.state == FILE_CLOSED);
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
            clearSelection();
        } else if (capture_.stop_flag && packets_.rowCount() > 0) {
            telemetry_.setLoadMs(timer.elapsed());
            telemetry_.updateFromDistribution();
            selectRow(0);
            emit unsavedStateChanged();
            report(QStringLiteral("Loading cancelled (%1 packets loaded)").arg(capture_.count));
        } else {
            clearSelection();
        }
        return false;
    }
    const qint64 elapsed = timer.elapsed();
    telemetry_.setLoadMs(elapsed);
    telemetry_.updateFromDistribution();
    selectRow(packets_.rowCount() ? 0 : -1);
    if (app_) {
        app_->settings()->recordRecentFile(path);
    }
    emit unsavedStateChanged();
    if (!filter_.trimmed().isEmpty()) {
        report(QStringLiteral("%1 / %2 packets | loaded in %3 ms")
                   .arg(packets_.rowCount())
                   .arg(capture_.count)
                   .arg(elapsed));
    } else {
        report(QStringLiteral("%1 packets | loaded in %2 ms").arg(capture_.count).arg(elapsed));
    }
    return true;
}

void CaptureSession::updateDataSourcesFromEdt(const frame_data *frame)
{
    QVector<DataSourceBuffer> sources;
    if (capture_.edt && capture_.edt->pi.data_src) {
        for (GSList *cur = capture_.edt->pi.data_src; cur != nullptr; cur = cur->next) {
            auto *src = static_cast<struct data_source *>(cur->data);
            if (!src) {
                continue;
            }
            tvbuff_t *tvb = get_data_source_tvb(src);
            if (!tvb) {
                continue;
            }
            const unsigned len = tvb_captured_length(tvb);
            QByteArray bytes;
            if (len > 0) {
                const uint8_t *ptr = tvb_get_ptr(tvb, 0, static_cast<int>(len));
                if (ptr) {
                    bytes = QByteArray(reinterpret_cast<const char *>(ptr), static_cast<qsizetype>(len));
                }
            }
            const char *rawName = get_data_source_name(src);
            const QString name = (rawName && rawName[0] != '\0') ? QString::fromUtf8(rawName) : QStringLiteral("Frame");
            sources.push_back(DataSourceBuffer{name, std::move(bytes), tvb});
        }
    }

    if (sources.isEmpty() && frame) {
        sources.push_back(DataSourceBuffer{
            QStringLiteral("Frame"),
            QByteArray(reinterpret_cast<const char *>(ws_buffer_start_ptr(&capture_.rec.data)),
                       static_cast<qsizetype>(frame->cap_len)),
            capture_.edt ? capture_.edt->tvb : nullptr,
        });
    }

    packetBytes_.setDataSources(std::move(sources));
}

void CaptureSession::selectRow(int row)
{
    if (busy_ || selectingPacket_) {
        return;
    }
    selectRowInternal(row);
}

void CaptureSession::selectRowInternal(int row)
{
    if (selectingPacket_) {
        return;
    }
    frame_data *frame = (row >= 0 && row < packets_.rowCount()) ? packets_.getRowFdata(row) : nullptr;
    if (frame && row == selectedRow_ && capture_.current_frame == frame && capture_.edt) {
        return;
    }
    selectingPacket_ = true;
    const auto resetSelecting = qScopeGuard([this] { selectingPacket_ = false; });
    if (frame) {
        // Detach protocol tree and tvb pointers before cf_select_packet() frees the previous epan_dissect_t.
        protocol_.setRootNode(nullptr, nullptr);
        packetBytes_.clearTvbPointers();
        cf_select_packet(&capture_, frame);
        if (capture_.current_frame == frame && capture_.edt) {
            selectedRow_ = row;
            protocol_.setRootNode(capture_.edt->tree, capture_.edt);
            updateDataSourcesFromEdt(frame);
            followStream_.invalidateStreamInfoCache();
            emit selectedPacketChanged();
            emit packetFlagsChanged();
            emit streamInfoChanged();
        } else {
            clearSelection();
        }
    } else {
        clearSelection();
    }
}

bool CaptureSession::applyFilter(const QString &filter)
{
    if (!isInitialized() || busy_) {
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

    if (capture_.state == FILE_CLOSED) {
        const auto stagedResult = cf_filter_packets(&capture_, expression.data(), false);
        if (stagedResult != CF_OK) {
            return false;
        }
        if (filter_ != filter) {
            filter_ = filter;
            emit filterChanged();
        }
        if (!filter.trimmed().isEmpty() && app_) {
            app_->settings()->recordFilterHistory(filter);
        }
        if (!liveCapture_.isActiveOrStopping()) {
            report(filter.trimmed().isEmpty() ? QStringLiteral("Display filter cleared")
                                              : QStringLiteral("Display filter staged: %1").arg(filter));
        }
        return true;
    }
    const unsigned selected = capture_.current_frame ? capture_.current_frame->num : 0;
    setBusy(true);
    clearSelection();
    report(QStringLiteral("Applying filter..."));
    QElapsedTimer timer;
    timer.start();
    // cf_filter_packets makes its own copy.
    const auto result = cf_filter_packets(&capture_, expression.data(), false);
    packets_.flushVisibleRows();
    if (hasDisplayFilterDependentColumns(capture_.cinfo)) {
        packet_source_.invalidateAllColumnStrings();
    }
    if (sortColumn_ != -1 || sortOrder_ != Qt::AscendingOrder) {
        sortColumn_ = -1;
        sortOrder_ = Qt::AscendingOrder;
        emit sortChanged();
    }
    setBusy(false);
    syncVisibleCount();
    if (result != CF_OK) {
        return false;
    }
    filter_ = filter;
    if (!filter.trimmed().isEmpty() && app_) {
        app_->settings()->recordFilterHistory(filter);
    }
    const qint64 elapsed = timer.elapsed();
    telemetry_.setFilterMs(elapsed);
    emit filterChanged();
    int row = selected ? packets_.packetNumberToRow(selected) : -1;
    if (row < 0 && packets_.rowCount()) {
        row = 0;
    }
    selectRow(row);
    if (capture_.stop_flag) {
        report(QStringLiteral("Filter cancelled (%1 / %2 packets)").arg(packets_.rowCount()).arg(capture_.count));
    } else {
        report(QStringLiteral("%1 / %2 packets | filter in %3 ms")
                   .arg(packets_.rowCount())
                   .arg(capture_.count)
                   .arg(elapsed));
    }
    return true;
}

QString CaptureSession::selectedProtocol() const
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

QString CaptureSession::selectedStream() const
{
    return followStream_.selectedStream(&capture_, selectedRow_, packets_.rowCount());
}

int CaptureSession::selectedStreamId() const
{
    return followStream_.selectedStreamId(&capture_, selectedRow_, packets_.rowCount());
}

QString CaptureSession::selectedStreamProto() const
{
    return followStream_.selectedStreamProto(&capture_, selectedRow_, packets_.rowCount());
}

bool CaptureSession::followCurrentStream()
{
    const auto info = followStream_.streamInfo(&capture_, selectedRow_, packets_.rowCount());
    if (!info.has_value() || info->filter.isEmpty()) {
        return false;
    }
    report(QStringLiteral("Following %1 stream %2").arg(info->protocol).arg(info->streamId));
    return applyFilter(info->filter);
}

FollowStreamPayload CaptureSession::followStreamData(int streamIndex, Ptyshark::FollowDirection direction,
                                                     Ptyshark::FollowFormat format, const QString &protocol,
                                                     int maxLines)
{
    if (busy_) {
        FollowStreamPayload res;
        res.valid = false;
        return res;
    }
    setBusy(true);
    FollowStreamRequest req;
    req.capture = &capture_;
    req.selectedRow = selectedRow_;
    req.rowCount = packets_.rowCount();
    req.busy = false;
    req.initialized = isInitialized();
    req.streamIndex = streamIndex;
    req.direction = direction;
    req.format = format;
    req.protocol = protocol;
    req.maxLines = maxLines;
    auto res = followStream_.followStreamData(req);
    setBusy(false);
    return res;
}

FollowExportResult CaptureSession::exportFollowStream(const QString &savePath, bool allowOverwrite, int streamIndex,
                                                      Ptyshark::FollowDirection direction,
                                                      Ptyshark::FollowFormat format, const QString &protocol)
{
    if (busy_) {
        FollowExportResult res;
        res.ok = false;
        res.exists = false;
        res.error = QStringLiteral("Capture session is busy");
        return res;
    }
    setBusy(true);
    FollowStreamRequest req;
    req.capture = &capture_;
    req.selectedRow = selectedRow_;
    req.rowCount = packets_.rowCount();
    req.busy = false;
    req.initialized = isInitialized();
    req.streamIndex = streamIndex;
    req.direction = direction;
    req.format = format;
    req.protocol = protocol;
    auto res = followStream_.exportFollowStream(req, savePath, allowOverwrite);
    setBusy(false);
    return res;
}

QModelIndex CaptureSession::findFieldAtOffset(int offset) const
{
    if (busy_ || offset < 0 || !capture_.edt || !capture_.edt->tree) {
        return QModelIndex();
    }
    tvbuff_t *targetTvb = packetBytes_.activeTvb();
    if (!targetTvb) {
        targetTvb = capture_.edt->tvb;
    }
    if (!targetTvb) {
        return QModelIndex();
    }

    field_info *fi = proto_find_field_from_offset(capture_.edt->tree, static_cast<unsigned>(offset), targetTvb);
    if (!fi) {
        return QModelIndex();
    }

    FieldInformation finfo(fi);
    return protocol_.findFieldInformation(&finfo);
}

QModelIndex CaptureSession::selectByteAt(int offset)
{
    if (busy_ || offset < 0 || offset >= packetBytes_.byteCount()) {
        return QModelIndex();
    }

    int fStart = -1;
    int fLen = 0;
    QModelIndex matchedIndex;

    tvbuff_t *targetTvb = packetBytes_.activeTvb();
    if (!targetTvb && capture_.edt) {
        targetTvb = capture_.edt->tvb;
    }

    if (capture_.edt && capture_.edt->tree && targetTvb) {
        field_info *fi = proto_find_field_from_offset(capture_.edt->tree, static_cast<unsigned>(offset), targetTvb);
        if (fi) {
            FieldInformation finfo(fi);
            matchedIndex = protocol_.findFieldInformation(&finfo);
            tvbuff_t *targetDs = tvb_get_ds_tvb(targetTvb);
            if (fi->ds_tvb && (!targetDs || tvb_get_ds_tvb(fi->ds_tvb) == targetDs)) {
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

QVariantList CaptureSession::columns(int width) const
{
    return columnsForLayout(width, sortColumn_, static_cast<int>(sortOrder_));
}

QVariantList CaptureSession::columnsForLayout(int width, int sortColumn, int sortOrder) const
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
            cells = 11; // fits "Protocol ▲" (10 chars) + 1 rightPadding
            break;
        case COL_PACKET_LENGTH:
            cells = 9; // fits "Length ▲" (8 chars) + 1 rightPadding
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
        QString title = packets_.headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
        if (col == sortColumn) {
            title += (sortOrder == static_cast<int>(Qt::DescendingOrder)) ? QStringLiteral(" ▼") : QStringLiteral(" ▲");
            if (col != infoColumn && cells > 0) {
                cells = (std::max)(cells, static_cast<int>(title.size()) + 1);
            }
        }
        remaining -= cells;
        columns.append(QVariantMap{
            {QStringLiteral("title"), title},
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

void CaptureSession::restoreSortCacheLimit()
{
    if (!cacheExpandedForSort_) {
        return;
    }
    prefs.gui_packet_list_cached_rows_max = baseMaxCachedRows_;
    const int restored =
        static_cast<int>((std::min)(baseMaxCachedRows_, static_cast<unsigned>((std::numeric_limits<int>::max)())));
    PacketListRecord::setMaxCache(restored);
    cacheExpandedForSort_ = false;
}

void CaptureSession::sortByColumn(int column)
{
    if (busy_ || capture_.state == FILE_CLOSED || column < 0 || column >= packets_.columnCount()) {
        return;
    }
    if (liveCapture_.isActiveOrStopping()) {
        report(QStringLiteral("Stop live capture before sorting packets"));
        return;
    }
    if (PacketListRecord::textColumn(column) >= 0) {
        const unsigned visibleRows = static_cast<unsigned>((std::max)(0, packets_.rowCount()));
        const unsigned sortLimit = (std::max)(prefs.gui_packet_list_cached_rows_max, maxTextSortRows_);
        if (visibleRows > sortLimit) {
            const QString colTitle = packets_.headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
            report(QStringLiteral("Cannot sort by %1 with %2 visible rows (limit %3) — apply a display filter first")
                       .arg(colTitle.isEmpty() ? QStringLiteral("column") : colTitle)
                       .arg(visibleRows)
                       .arg(sortLimit));
            return;
        }
        if (visibleRows > prefs.gui_packet_list_cached_rows_max) {
            if (!cacheExpandedForSort_) {
                baseMaxCachedRows_ = prefs.gui_packet_list_cached_rows_max;
                cacheExpandedForSort_ = true;
            }
            const int expanded =
                static_cast<int>((std::min)(visibleRows, static_cast<unsigned>((std::numeric_limits<int>::max)())));
            prefs.gui_packet_list_cached_rows_max = static_cast<unsigned>(expanded);
            PacketListRecord::setMaxCache(expanded);
        }
    }
    const Qt::SortOrder nextOrder =
        (sortColumn_ == column && sortOrder_ == Qt::AscendingOrder) ? Qt::DescendingOrder : Qt::AscendingOrder;

    const unsigned prevFrame = capture_.current_frame ? capture_.current_frame->num : 0;
    sortDidStart_ = false;
    lastOpCancelled_ = false;
    setBusy(true);
    packets_.sort(column, nextOrder);
    setBusy(false);

    if (!sortDidStart_ || lastOpCancelled_) {
        return;
    }

    sortColumn_ = column;
    sortOrder_ = nextOrder;
    emit sortChanged();

    if (prevFrame > 0) {
        const int nextRow = packets_.packetNumberToRow(prevFrame);
        if (nextRow >= 0 && nextRow != selectedRow_) {
            selectedRow_ = nextRow;
            emit selectedPacketChanged();
        }
    }

    const QString colTitle = packets_.headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
    report(QStringLiteral("Sorted by %1 (%2)")
               .arg(colTitle,
                    nextOrder == Qt::DescendingOrder ? QStringLiteral("descending") : QStringLiteral("ascending")));
}

void CaptureSession::cycleSortColumn()
{
    if (busy_ || capture_.state == FILE_CLOSED) {
        return;
    }
    const int colCount = packets_.columnCount();
    if (colCount <= 0) {
        return;
    }
    const int nextCol = (sortColumn_ + 1) % colCount;
    sortByColumn(nextCol);
}

void CaptureSession::toggleSortOrder()
{
    if (sortColumn_ < 0) {
        sortByColumn(0);
        if (sortColumn_ == 0 && sortOrder_ == Qt::AscendingOrder) {
            sortByColumn(0);
        }
        return;
    }
    sortByColumn(sortColumn_);
}

void CaptureSession::resetSort()
{
    if (busy_ || capture_.state == FILE_CLOSED) {
        return;
    }
    if (liveCapture_.isActiveOrStopping()) {
        report(QStringLiteral("Stop live capture before sorting packets"));
        return;
    }
    if (sortColumn_ == -1) {
        return;
    }
    const unsigned prevFrame = capture_.current_frame ? capture_.current_frame->num : 0;
    sortDidStart_ = false;
    lastOpCancelled_ = false;
    setBusy(true);
    packets_.sort(0, Qt::AscendingOrder);
    setBusy(false);

    if (!sortDidStart_ || lastOpCancelled_) {
        return;
    }

    sortColumn_ = -1;
    sortOrder_ = Qt::AscendingOrder;
    emit sortChanged();

    if (prevFrame > 0) {
        const int nextRow = packets_.packetNumberToRow(prevFrame);
        if (nextRow >= 0 && nextRow != selectedRow_) {
            selectedRow_ = nextRow;
            emit selectedPacketChanged();
        }
    }
    report(QStringLiteral("Restored default frame order"));
}

bool CaptureSession::toggleMarkSelected()
{
    if (busy_ || capture_.state == FILE_CLOSED || selectedRow_ < 0 || selectedRow_ >= packets_.rowCount()) {
        return false;
    }
    const QModelIndex proxyIdx = packets_.index(selectedRow_, 0);
    const QModelIndex srcIdx = packets_.mapToSource(proxyIdx);
    if (!srcIdx.isValid()) {
        return false;
    }
    frame_data *fdata = packets_.getRowFdata(selectedRow_);
    if (!fdata) {
        return false;
    }
    packet_source_.toggleFrameMark({srcIdx});
    emit packetFlagsChanged();
    report(fdata->marked ? QStringLiteral("Marked Frame #%1").arg(fdata->num)
                         : QStringLiteral("Unmarked Frame #%1").arg(fdata->num));
    return true;
}

bool CaptureSession::toggleIgnoreSelected()
{
    if (busy_ || capture_.state == FILE_CLOSED || selectedRow_ < 0 || selectedRow_ >= packets_.rowCount()) {
        return false;
    }
    const QModelIndex proxyIdx = packets_.index(selectedRow_, 0);
    const QModelIndex srcIdx = packets_.mapToSource(proxyIdx);
    if (!srcIdx.isValid()) {
        return false;
    }
    frame_data *fdata = packets_.getRowFdata(selectedRow_);
    if (!fdata) {
        return false;
    }
    packet_source_.toggleFrameIgnore({srcIdx});
    emit packetFlagsChanged();
    report(fdata->ignored ? QStringLiteral("Ignored Frame #%1").arg(fdata->num)
                          : QStringLiteral("Unignored Frame #%1").arg(fdata->num));
    return true;
}

void CaptureSession::clearAllMarks()
{
    if (busy_ || capture_.state == FILE_CLOSED || capture_.marked_count == 0) {
        return;
    }
    QVector<PacketListRecord *> allRecords;
    const int total = packet_source_.rowCount();
    const qsizetype expected = static_cast<qsizetype>(capture_.marked_count);
    allRecords.reserve(expected);
    for (int r = 0; r < total && allRecords.size() < expected; ++r) {
        if (PacketListRecord *rec = packet_source_.physicalRecordAt(r)) {
            if (rec->frameData() && rec->frameData()->marked) {
                allRecords.append(rec);
            }
        }
    }
    if (!allRecords.isEmpty()) {
        packet_source_.setFrameMark(allRecords, false);
        packet_source_.notifyStyleChanged();
        emit packetFlagsChanged();
        report(QStringLiteral("Cleared all marked packets"));
    }
}

void CaptureSession::clearAllIgnores()
{
    if (busy_ || capture_.state == FILE_CLOSED || capture_.ignored_count == 0) {
        return;
    }
    QVector<PacketListRecord *> allRecords;
    const int total = packet_source_.rowCount();
    const qsizetype expected = static_cast<qsizetype>(capture_.ignored_count);
    allRecords.reserve(expected);
    for (int r = 0; r < total && allRecords.size() < expected; ++r) {
        if (PacketListRecord *rec = packet_source_.physicalRecordAt(r)) {
            if (rec->frameData() && rec->frameData()->ignored) {
                allRecords.append(rec);
            }
        }
    }
    if (!allRecords.isEmpty()) {
        packet_source_.setFrameIgnore(allRecords, false);
        packet_source_.notifyStyleChanged();
        emit packetFlagsChanged();
        report(QStringLiteral("Cleared all ignored packets"));
    }
}

QVariantMap CaptureSession::protocolFieldAction(const QModelIndex &index) const
{
    return protocol_.fieldActionInfo(index);
}

QString CaptureSession::selectedPacketSummary() const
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
