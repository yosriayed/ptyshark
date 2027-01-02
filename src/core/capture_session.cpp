// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "core/capture_session.h"
#include "app/app_context.h"
#include "core/packet_list_layout.h"
#include "core/path_utils.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QScopeGuard>
#include <QStringList>
#include <algorithm>
#include <cstring>
#include <functional>
#include <limits>
#include <utility>

#include "file.h"
#include <app/application_flavor.h>
#include <epan/column.h>
#include <epan/dfilter/dfilter.h>
#include <epan/epan_dissect.h>
#include <epan/packet.h>
#include <epan/prefs.h>
#include <epan/proto.h>
#include <epan/secrets.h>
#include <epan/timestamp.h>
#include <ui/packet_range.h>
#include <ui/qt/core/field_information.h>
#include <ui/qt/core/packet_list_record.h>
#include <wiretap/wtap.h>
#include <wsutil/buffer.h>
#include <wsutil/file_compressed.h>
#include <wsutil/filesystem.h>
#include <wsutil/report_message.h>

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

class SessionSortProgressReporter final : public ProgressReporter
{
public:
    SessionSortProgressReporter(std::function<void(const QString &, bool, bool *)> onStart,
                                std::function<void(int, const QString &)> onUpdate, std::function<void()> onFinish,
                                QObject *parent = nullptr)
        : ProgressReporter(parent), onStart_(std::move(onStart)), onUpdate_(std::move(onUpdate)),
          onFinish_(std::move(onFinish))
    {
    }

    void start(const QString &title, Cancellation cancellation) override
    {
        canceled_ = false;
        if (onStart_) {
            onStart_(title, cancellation == Cancellation::Allowed, &canceled_);
        }
    }

    void update(int percent) override
    {
        if (onUpdate_) {
            const int clamped = std::clamp(percent, 0, 100);
            onUpdate_(clamped, QStringLiteral("%1%").arg(clamped));
        }
    }

    bool isCanceled() const override { return canceled_; }

    void finish() override
    {
        if (onFinish_) {
            onFinish_();
        }
    }

private:
    std::function<void(const QString &, bool, bool *)> onStart_;
    std::function<void(int, const QString &)> onUpdate_;
    std::function<void()> onFinish_;
    bool canceled_ = false;
};

} // namespace

class CaptureSession::LiveCaptureHostAdapter final : public ILiveCaptureHost
{
public:
    explicit LiveCaptureHostAdapter(CaptureSession &session) : session_(session) {}

    capture_file *captureFile() override { return &session_.capture_; }
    InterfaceListModel *interfaces() override { return session_.app_ ? session_.app_->interfaces() : nullptr; }
    TrafficTelemetry *telemetry() override { return &session_.telemetry_; }
    bool isInitialized() const override { return session_.isInitialized(); }
    bool isBusy() const override { return session_.busy_; }
    void setBusy(bool busy) override { session_.setBusy(busy); }
    quint64 reportSerial() const override { return session_.reportSerial_; }
    void report(const QString &message) override { session_.report(message); }
    void closeCapture() override { session_.close(); }
    void openCapture(const QString &path) override { session_.open(path); }
    void setFilename(const QString &name) override { session_.setFilename(name); }
    QString displayFilter() const override { return session_.filter_; }
    bool applyDisplayFilter(const QString &filter) override { return session_.applyFilter(filter); }
    void onLivePacketsArrived() override { session_.handleLivePacketsArrived(); }
    void onCaptureFinished() override { session_.handleLiveCaptureFinished(); }

private:
    CaptureSession &session_;
};

class CaptureSession::PacketSearchHostAdapter final : public IPacketSearchHost
{
public:
    explicit PacketSearchHostAdapter(CaptureSession &session) : session_(session) {}

    capture_file *captureFile() override { return &session_.capture_; }
    PacketListProxyModel *packetProxy() override { return &session_.packets_; }
    PacketBytesController *packetBytes() override { return &session_.packetBytes_; }
    bool isInitialized() const override { return session_.isInitialized(); }
    bool isBusy() const override { return session_.busy_; }
    void setBusy(bool busy) override { session_.setBusy(busy); }
    int selectedRow() const override { return session_.selectedRow_; }
    int sortColumn() const override { return session_.sortColumn_; }
    void selectRow(int row) override { session_.selectRow(row); }
    void selectRowDuringSearch(int row) override { session_.selectRowInternal(row); }
    void selectMatchedField(field_info *fi) override { session_.onTerminalSelectFieldInfo(fi); }
    void beginProgress(const QString &task, bool cancellable, bool *stopFlag) override
    {
        session_.beginProgress(task, cancellable, stopFlag);
    }
    void updateProgress(int percent, const QString &status) override { session_.updateProgress(percent, status); }
    void endProgress() override { session_.endProgress(); }
    void report(const QString &message) override { session_.report(message); }

private:
    CaptureSession &session_;
};

class CaptureSession::RunSessionHostAdapter final : public IRunSessionHost
{
public:
    explicit RunSessionHostAdapter(CaptureSession &session) : session_(session) {}

    AppContext *appContext() override { return session_.app_.data(); }
    LiveCaptureController *liveCapture() override { return &session_.liveCapture_; }
    InterfaceListModel *interfaces() override { return session_.app_ ? session_.app_->interfaces() : nullptr; }
    TlsStreamCorrelator *tlsStreamCorrelator() override { return &session_.tlsCorrelator_; }
    bool isBusy() const override { return session_.busy_; }
    bool applyDisplayFilter(const QString &filter) override { return session_.applyFilterInternal(filter, false); }
    QString displayFilter() const override { return session_.filter_; }
    void report(const QString &message) override { session_.report(message); }
    void refreshTlsSecrets() override { session_.refreshTlsSecrets(); }
    bool embedSecretsIntoFile(const QString &path) override
    {
        if (path.isEmpty() || !path.toLower().endsWith(QLatin1String(".pcapng"))) {
            return false;
        }
        const SaveCaptureResult res = session_.saveCapture(path, Ptyshark::SaveScope::AllPackets, true, true);
        return res.ok;
    }

private:
    CaptureSession &session_;
};

CaptureSession::CaptureSession(AppContext *app, QObject *parent)
    : QObject(parent), app_(app), packet_source_(nullptr, &capture_), followEngine_(&streamDiscovery_),
      followStream_(&streamDiscovery_), liveCaptureHost_(std::make_unique<LiveCaptureHostAdapter>(*this)),
      packetSearchHost_(std::make_unique<PacketSearchHostAdapter>(*this)),
      runSessionHost_(std::make_unique<RunSessionHostAdapter>(*this))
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
        followStream_.setTlsKeylogPath(app_->activeTlsKeylogPath());
        connect(app_, &AppContext::activeTlsKeylogPathChanged, this,
                [this]() { followStream_.setTlsKeylogPath(app_ ? app_->activeTlsKeylogPath() : QString()); });
    }

    sortProgressReporter_ = std::make_unique<SessionSortProgressReporter>(
        [this](const QString &task, bool cancellable, bool *stopFlag) { beginProgress(task, cancellable, stopFlag); },
        [this](int percent, const QString &status) { updateProgress(percent, status); }, [this]() { endProgress(); });
    packets_.setProgressReporter(sortProgressReporter_.get());

    connect(&packets_, &PacketListProxyModel::sortFinished, this,
            [this](int column, PacketListProxyModel::SortResult result) {
                lastSortResult_ = result;
                switch (result) {
                case PacketListProxyModel::SortResult::ExceedsCacheLimit: {
                    const QString colTitle = packets_.headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
                    report(QStringLiteral("%1 can only be sorted with %2 or fewer visible rows")
                               .arg(colTitle.isEmpty() ? QStringLiteral("Column") : colTitle)
                               .arg(prefs.gui_packet_list_cached_rows_max));
                    break;
                }
                case PacketListProxyModel::SortResult::Aborted:
                    report(QStringLiteral("Sorting aborted"));
                    break;
                case PacketListProxyModel::SortResult::CaptureFileBusy:
                    report(QStringLiteral("Capture file is busy"));
                    break;
                case PacketListProxyModel::SortResult::Completed:
                    break;
                }
            });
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

    liveCapture_.bindHost(liveCaptureHost_.get());
    connect(&liveCapture_, &LiveCaptureController::capturingChanged, this, &CaptureSession::unsavedStateChanged);
    connect(&liveCapture_, &LiveCaptureController::writeFileChanged, this, &CaptureSession::unsavedStateChanged);

    search_.bindHost(packetSearchHost_.get());
    runSession_.bindHost(runSessionHost_.get());

    if (app_ && app_->isInitialized()) {
        initialize();
    }
}

void CaptureSession::handleLivePacketsArrived()
{
    packets_.flushVisibleRows();
    telemetry_.syncTotalBytes();
    emit totalCountChanged();
    syncVisibleCount();
    emit unsavedStateChanged();
    runSession_.onLivePacketsArrived();
    refreshTlsSecrets();
    followStream_.notifyLiveCaptureProgress(liveCapture_.isCapturing());
}

void CaptureSession::handleLiveCaptureFinished()
{
    packets_.flushVisibleRows();
    telemetry_.syncTotalBytes();
    emit totalCountChanged();
    syncVisibleCount();
    emit unsavedStateChanged();
    runSession_.onLivePacketsArrived();
    if (runSession_.decryptedKeyCount() > 0) {
        redissectForNewSecrets();
    }
    refreshTlsSecrets();
    followStream_.onLiveCaptureStopped();
}

CaptureSession::~CaptureSession()
{
    packets_.setProgressReporter(nullptr);
    if (app_ && app_->activeSession() == this) {
        app_->setActiveSession(nullptr);
    }
    runSession_.cleanup();
    tlsCorrelator_.setEnabled(false);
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
    ProgressFrame frame;
    frame.task = task.isEmpty() ? QStringLiteral("Working") : task;
    frame.cancellable = cancellable && (stopFlag != nullptr);
    frame.cancelled = false;
    frame.stopFlag = stopFlag;
    progressStack_.push_back(frame);

    progressActive_ = true;
    progressTask_ = frame.task;
    progressStatus_.clear();
    progressPercent_ = 0;
    progressCancellable_ = frame.cancellable;
    progressCancelled_ = false;
    lastOpCancelled_ = false;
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
    if (progressStack_.isEmpty() && !progressActive_) {
        return;
    }
    if (!progressStack_.isEmpty()) {
        lastOpCancelled_ = progressStack_.last().cancelled;
        progressStack_.pop_back();
    } else {
        lastOpCancelled_ = progressCancelled_;
    }

    if (!progressStack_.isEmpty()) {
        const ProgressFrame &parentFrame = progressStack_.last();
        progressActive_ = true;
        progressTask_ = parentFrame.task;
        progressStatus_.clear();
        progressCancellable_ = parentFrame.cancellable;
        progressCancelled_ = parentFrame.cancelled;
        progressPercent_ = 0;
    } else {
        progressActive_ = false;
        progressCancellable_ = false;
        progressCancelled_ = false;
        progressPercent_ = 0;
        progressTask_.clear();
        progressStatus_.clear();
    }
    emit progressChanged();
}

bool CaptureSession::cancelOperation()
{
    if (!progressActive_ || progressStack_.isEmpty()) {
        return false;
    }
    ProgressFrame &top = progressStack_.last();
    if (!top.cancellable || !top.stopFlag || top.cancelled) {
        return false;
    }
    *top.stopFlag = true;
    top.cancelled = true;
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
    if (message.contains(QLatin1Char('\n')) || message.contains(QLatin1Char('\r'))) {
        QString normalized = message;
        normalized.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        const QStringList rawLines = normalized.split(QLatin1Char('\n'));
        QStringList cleanLines;
        cleanLines.reserve(rawLines.size());
        for (const QString &line : rawLines) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty()) {
                cleanLines.append(trimmed);
            }
        }
        status_ = cleanLines.join(QStringLiteral(" — "));
    } else {
        status_ = message;
    }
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
    streamDiscovery_.invalidateCache();
    protocol_.setDissectionRoot(nullptr, nullptr);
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
    followEngine_.clearCache();
    clearSelection();
    if (capture_.state != FILE_CLOSED) {
        cf_close(&capture_);
    }
    capture_.marked_count = 0;
    capture_.ignored_count = 0;
    tlsDsbInjected_ = false;
    tlsCorrelator_.reset();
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
    telemetry_.resetCapturedBytes();
    telemetry_.resetRate(Ptyshark::HistoryReset::Clear);
    telemetry_.syncTotalBytes();
    emit totalCountChanged();
    syncVisibleCount();
    emit packetFlagsChanged();
    refreshTlsSecrets();
    emit unsavedStateChanged();
}

int CaptureSession::tlsSecretCount() const
{
    if (!isInitialized() || capture_.state == FILE_CLOSED) {
        return 0;
    }
    return static_cast<int>(secrets_get_count("TLS"));
}

void CaptureSession::refreshTlsSecrets()
{
    const int count = tlsSecretCount();
    if (count != lastTlsSecretCount_) {
        lastTlsSecretCount_ = count;
        emit tlsSecretsChanged();
    }
}

void CaptureSession::redissectForNewSecrets()
{
    if (!isInitialized() || busy_ || capture_.state == FILE_CLOSED || capture_.count == 0 ||
        liveCapture_.isActiveOrStopping()) {
        return;
    }
    const unsigned selected = capture_.current_frame ? capture_.current_frame->num : 0;
    setBusy(true);
    clearSelection();
    cf_redissect_packets(&capture_);
    packets_.flushVisibleRows();
    packet_source_.invalidateAllColumnStrings();
    setBusy(false);
    syncVisibleCount();
    int row = selected ? packets_.packetNumberToRow(selected) : -1;
    if (row < 0 && packets_.rowCount() > 0) {
        row = 0;
    }
    selectRow(row);
    refreshTlsSecrets();
}

QString CaptureSession::defaultSaveFilename() const
{
    const bool isLive =
        liveCapture_.isCapturing() || liveCapture_.isCaptureStopped() || filename_.startsWith(QLatin1String("live:"));
    return PathUtils::defaultSaveFilename(filename_, isLive);
}

SaveCaptureResult CaptureSession::saveCapture(const QString &path, Ptyshark::SaveScope scope, bool allowOverwrite,
                                              bool embedTlsSecrets)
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

    const QString resolvedPath = app_ ? app_->fileBrowser()->resolvePath(path) : PathUtils::resolvePath(path);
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
        saveFormat = (nsecType >= 0 && capture_.cd_t == static_cast<unsigned>(nsecType))
                         ? static_cast<unsigned>(nsecType)
                         : static_cast<unsigned>(wtap_pcap_file_type_subtype());
        discardComments = true;
    }

    bool embeddedDsb = false;
    if (embedTlsSecrets) {
        if (saveFormat != static_cast<unsigned>(wtap_pcapng_file_type_subtype())) {
            return fail(QStringLiteral("Embedding TLS secrets (DSB) requires .pcapng format"));
        }
        if (!capture_.provider.wth) {
            return fail(QStringLiteral("Capture file handle unavailable for TLS secrets export"));
        }
        if (tlsDsbInjected_) {
            embeddedDsb = true;
        } else {
            const secrets_export_values dsbRes = secrets_export_dsb("TLS", capture_.provider.wth);
            if (dsbRes == SECRETS_EXPORT_SUCCESS) {
                tlsDsbInjected_ = true;
                embeddedDsb = true;
                if (!isDisplayedExport) {
                    // Force cf_save_records() onto SAVE_WITH_WTAP so the new DSB is written.
                    capture_.unsaved_changes = true;
                }
            } else if (dsbRes != SECRETS_NO_SECRETS) {
                return fail(QStringLiteral("Failed to embed TLS decryption secrets into capture"));
            }
        }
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
        exportedCount = static_cast<int>(range.displayed_plus_dependents_cnt);
        status = cf_export_specified_packets(&capture_, encodedPath.constData(), &range, saveFormat, compression);
    } else {
        followStream_.stopWorker();
        followEngine_.clearCache();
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
        tlsDsbInjected_ = false;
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
    const QString dsbSuffix = embeddedDsb ? QStringLiteral(" (with TLS DSB)") : QString();
    const QString successMsg =
        isDisplayedExport
            ? QStringLiteral("Exported %1 displayed packets to %2%3").arg(reportedCount).arg(fi.fileName(), dsbSuffix)
            : (closedAfterSave
                   ? QStringLiteral("Saved %1 packets to %2%3 (capture closed during rescan)")
                         .arg(reportedCount)
                         .arg(fi.fileName(), dsbSuffix)
                   : QStringLiteral("Saved %1 packets to %2%3").arg(reportedCount).arg(fi.fileName(), dsbSuffix));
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
    const quint64 preOpenSerial = reportSerial_;
    int probeError = 0;
    char *probeErrInfo = nullptr;
    const QByteArray filename = path.toUtf8();
    wtap *probe = wtap_open_offline(filename.constData(), WTAP_TYPE_AUTO, &probeError, &probeErrInfo, true,
                                    application_configuration_environment_prefix());
    if (!probe) {
        report_cfile_open_failure(filename.constData(), probeError, probeErrInfo);
        if (reportSerial_ == preOpenSerial) {
            report(QString::fromUtf8(wtap_strerror(probeError)));
        }
        return false;
    }
    wtap_close(probe);

    closeInternal(capture_.state == FILE_CLOSED);
    liveCapture_.clearInterfaceState();
    setBusy(true);
    report(QStringLiteral("Loading ") + path);
    const quint64 openSerial = reportSerial_;
    QElapsedTimer timer;
    timer.start();
    int error = 0;
    if (cf_open(&capture_, filename.constData(), WTAP_TYPE_AUTO, false, &error) != CF_OK) {
        setBusy(false);
        if (reportSerial_ == openSerial) {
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
    refreshTlsSecrets();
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
            sources.push_back(DataSourceBuffer{name, std::move(bytes)});
        }
    }

    if (sources.isEmpty() && frame) {
        sources.push_back(DataSourceBuffer{
            QStringLiteral("Frame"),
            QByteArray(reinterpret_cast<const char *>(ws_buffer_start_ptr(&capture_.rec.data)),
                       static_cast<qsizetype>(frame->cap_len)),
        });
    }

    packetBytes_.setDataSources(std::move(sources));
}

tvbuff_t *CaptureSession::activeDataSourceTvb() const
{
    if (!capture_.edt) {
        return nullptr;
    }
    const int targetIdx = packetBytes_.activeDataSourceIndex();
    if (capture_.edt->pi.data_src && targetIdx >= 0) {
        int idx = 0;
        for (GSList *cur = capture_.edt->pi.data_src; cur != nullptr; cur = cur->next) {
            auto *src = static_cast<struct data_source *>(cur->data);
            if (!src) {
                continue;
            }
            tvbuff_t *tvb = get_data_source_tvb(src);
            if (!tvb) {
                continue;
            }
            if (idx == targetIdx) {
                return tvb;
            }
            ++idx;
        }
    }
    return capture_.edt->tvb;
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
        // Detach protocol tree before cf_select_packet() frees the previous epan_dissect_t.
        protocol_.setDissectionRoot(nullptr, nullptr);
        cf_select_packet(&capture_, frame);
        if (capture_.current_frame == frame && capture_.edt) {
            selectedRow_ = row;
            protocol_.setDissectionRoot(capture_.edt->tree, capture_.edt);
            updateDataSourcesFromEdt(frame);
            streamDiscovery_.invalidateCache();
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
    return applyFilterInternal(filter, true);
}

bool CaptureSession::applyFilterInternal(const QString &filter, bool recordHistory)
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
            runSession_.onExternalFilterChanged(filter_);
            emit filterChanged();
        }
        if (recordHistory && !filter.trimmed().isEmpty() && app_) {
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
    if (cacheExpandedForSort_ && packets_.rowCount() <= static_cast<int>(baseMaxCachedRows_)) {
        restoreSortCacheLimit();
    }
    setBusy(false);
    telemetry_.syncTotalBytes();
    syncVisibleCount();
    if (result != CF_OK) {
        if (capture_.state != FILE_CLOSED && packets_.rowCount() > 0) {
            int fallbackRow = selected ? packets_.packetNumberToRow(selected) : -1;
            if (fallbackRow < 0) {
                fallbackRow = 0;
            }
            selectRow(fallbackRow);
        }
        return false;
    }
    filter_ = filter;
    runSession_.onExternalFilterChanged(filter_);
    if (recordHistory && !filter.trimmed().isEmpty() && app_) {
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
    return streamDiscovery_.selectedStream(&capture_, selectedRow_, packets_.rowCount());
}

int CaptureSession::selectedStreamId() const
{
    return streamDiscovery_.selectedStreamId(&capture_, selectedRow_, packets_.rowCount());
}

QString CaptureSession::selectedStreamProto() const
{
    return streamDiscovery_.selectedStreamProto(&capture_, selectedRow_, packets_.rowCount());
}

bool CaptureSession::followCurrentStream()
{
    const auto info = streamDiscovery_.streamInfo(&capture_, selectedRow_, packets_.rowCount());
    if (!info.has_value() || info->filter.isEmpty()) {
        return false;
    }
    report(QStringLiteral("Following %1 stream %2").arg(info->protocol).arg(info->streamId));
    return applyFilter(info->filter);
}

FollowStreamPayload CaptureSession::followStreamData(qint64 streamIndex, Ptyshark::FollowDirection direction,
                                                     Ptyshark::FollowFormat format, const QString &protocol,
                                                     int maxLines, qint64 subStreamIndex)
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
    req.subStreamIndex = subStreamIndex;
    req.direction = direction;
    req.format = format;
    req.protocol = protocol;
    req.maxLines = maxLines;
    auto res = followEngine_.followStreamData(req);
    setBusy(false);
    return res;
}

FollowExportResult CaptureSession::exportFollowStream(const QString &savePath, bool allowOverwrite, qint64 streamIndex,
                                                      Ptyshark::FollowDirection direction,
                                                      Ptyshark::FollowFormat format, const QString &protocol,
                                                      qint64 subStreamIndex)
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
    req.subStreamIndex = subStreamIndex;
    req.direction = direction;
    req.format = format;
    req.protocol = protocol;
    auto res = followEngine_.exportFollowStream(req, savePath, allowOverwrite);
    setBusy(false);
    return res;
}

QModelIndex CaptureSession::findFieldAtOffset(int offset) const
{
    if (busy_ || offset < 0 || !capture_.edt || !capture_.edt->tree) {
        return QModelIndex();
    }
    tvbuff_t *targetTvb = activeDataSourceTvb();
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

    tvbuff_t *targetTvb = activeDataSourceTvb();

    if (capture_.edt && capture_.edt->tree && targetTvb) {
        field_info *fi = proto_find_field_from_offset(capture_.edt->tree, static_cast<unsigned>(offset), targetTvb);
        if (fi) {
            FieldInformation finfo(fi);
            matchedIndex = protocol_.findFieldInformation(&finfo);
            tvbuff_t *targetDs = tvb_get_ds_tvb(targetTvb);
            if (fi->ds_tvb && (!targetDs || tvb_get_ds_tvb(fi->ds_tvb) == targetDs)) {
                const FieldByteRange range = TuiProtoTreeModel::resolveFieldByteRange(fi);
                fStart = range.start;
                fLen = range.length;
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
    return PacketListLayout::columnsForLayout(packets_, width, sortColumn, sortOrder);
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
    sortByColumnInternal(column, std::nullopt);
}

void CaptureSession::sortByColumnInternal(int column, std::optional<Qt::SortOrder> forcedOrder)
{
    if (busy_ || capture_.state == FILE_CLOSED || column < 0 || column >= packets_.columnCount()) {
        return;
    }
    if (liveCapture_.isActiveOrStopping()) {
        report(QStringLiteral("Stop live capture before sorting packets"));
        return;
    }
    bool expandedThisSort = false;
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
                expandedThisSort = true;
            }
            const int expanded =
                static_cast<int>((std::min)(visibleRows, static_cast<unsigned>((std::numeric_limits<int>::max)())));
            prefs.gui_packet_list_cached_rows_max = static_cast<unsigned>(expanded);
            PacketListRecord::setMaxCache(expanded);
        }
    }
    const Qt::SortOrder nextOrder = forcedOrder.value_or(
        (sortColumn_ == column && sortOrder_ == Qt::AscendingOrder) ? Qt::DescendingOrder : Qt::AscendingOrder);

    const unsigned prevFrame = capture_.current_frame ? capture_.current_frame->num : 0;
    lastSortResult_.reset();
    lastOpCancelled_ = false;
    setBusy(true);
    packets_.sort(column, nextOrder);
    setBusy(false);

    if (lastSortResult_ != PacketListProxyModel::SortResult::Completed || lastOpCancelled_) {
        if (expandedThisSort) {
            restoreSortCacheLimit();
        }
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
        // Default capture order is already ascending by frame number (column 0);
        // flip straight to descending in a single sort pass.
        sortByColumnInternal(0, Qt::DescendingOrder);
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
    lastSortResult_.reset();
    lastOpCancelled_ = false;
    setBusy(true);
    packets_.sort(0, Qt::AscendingOrder);
    setBusy(false);

    if (lastSortResult_ != PacketListProxyModel::SortResult::Completed || lastOpCancelled_) {
        return;
    }

    restoreSortCacheLimit();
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
        colorizer_.notifyChanged();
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
        colorizer_.notifyChanged();
        emit packetFlagsChanged();
        report(QStringLiteral("Cleared all ignored packets"));
    }
}

FieldActionInfo CaptureSession::protocolFieldAction(const QModelIndex &index) const
{
    return protocol_.fieldActionInfo(index);
}

FieldActionInfo CaptureSession::protocolFieldAction(const QVariant &index) const
{
    return protocol_.fieldActionInfo(TuiProtoTreeModel::unwrapIndex(index));
}

FieldHighlightRange CaptureSession::protocolFieldHighlight(const QVariant &index) const
{
    return protocol_.fieldHighlightRange(TuiProtoTreeModel::unwrapIndex(index));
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
