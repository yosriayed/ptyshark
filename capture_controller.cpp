// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "capture_controller.h"
#include "terminal_callbacks.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSettings>
#include <QStringList>
#include <QThread>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>

#include "file.h"
#include <app/application_flavor.h>
#include <capture/capture_sync.h>
#include <epan/color_filters.h>
#include <epan/column.h>
#include <epan/dfilter/dfilter.h>
#include <epan/epan.h>
#include <epan/epan_dissect.h>
#include <epan/prefs.h>
#include <epan/proto.h>
#include <epan/timestamp.h>
#include <extcap.h>
#include <ui/alert_box.h>
#include <ui/iface_toolbar.h>
#include <ui/qt/manager/interface_statistics.h>
#include <ui/recent.h>
#include <wsutil/buffer.h>
#include <wsutil/filesystem.h>
#include <wsutil/privileges.h>
#include <wsutil/wslog.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <process.h>
#include <windows.h>
#else
#include <signal.h>
#include <sys/wait.h>
#endif

CaptureController *terminalController = nullptr;

namespace
{

constexpr int kRateHistoryBins = 16;
constexpr int kSparklineSampleDivisor = 500;
constexpr auto kRateInterval = std::chrono::seconds(1);
constexpr auto kSettingsSaveDebounce = std::chrono::milliseconds(250);

void captureEvent(int event, void *, void *data)
{
    auto *controller = static_cast<CaptureController *>(data);
    if (event == cf_cb_file_closing) {
        controller->clearSelection();
    }
}

void captureSessionCallback(int event, capture_session *cap_session, void *user_data)
{
    auto *controller = static_cast<CaptureController *>(user_data);
    if (controller) {
        controller->onCaptureSessionEvent(event, cap_session);
    }
}

GList *getInterfaceListCallback(int *err, char **err_str)
{
    return capture_interface_list(err, err_str, nullptr);
}

QString settingsPath()
{
    char *path = get_persconffile_path("tui_settings.ini", false, application_configuration_environment_prefix());
    QString result = QString::fromUtf8(path);
    g_free(path);
    return result;
}

} // namespace

CaptureController::CaptureController(QObject *parent) : QObject(parent), packet_source_(nullptr, &capture_)
{
    terminalController = this;
    cap_session_.fork_child = WS_INVALID_PID;
    cap_session_.state = CAPTURE_STOPPED;
#ifdef _WIN32
    cap_session_.signal_pipe_write_fd = -1;
#endif

    packets_.setSourceModel(&packet_source_);
    colorizer_.attach(&packet_source_);

    connect(&packets_, &PacketListProxyModel::statusMessage, this, &CaptureController::report);
    connect(&packets_, &QAbstractItemModel::rowsInserted, this, &CaptureController::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::rowsRemoved, this, &CaptureController::syncVisibleCount);
    connect(&packets_, &QAbstractItemModel::modelReset, this, &CaptureController::syncVisibleCount);
    connect(&colorizer_, &TuiPacketColorizer::colorModeChanged, this, &CaptureController::colorModeChanged);

    rateTimer_.setInterval(kRateInterval);
    connect(&rateTimer_, &QTimer::timeout, this, &CaptureController::updateTrafficRate);

    saveSettingsTimer_.setSingleShot(true);
    saveSettingsTimer_.setInterval(kSettingsSaveDebounce);
    connect(&saveSettingsTimer_, &QTimer::timeout, this, &CaptureController::flushSettings);

    connect(&followStream_, &FollowStreamService::followStreamReady, this, &CaptureController::followStreamReady);
    connect(&followStream_, &FollowStreamService::followLoadingChanged, this, &CaptureController::followLoadingChanged);
    connect(&followStream_, &FollowStreamService::reportMessage, this, &CaptureController::report);

    interfaceStats_ = new InterfaceStatistics(this);
    connect(interfaceStats_, &InterfaceStatistics::statisticsUpdated, this,
            &CaptureController::onInterfaceStatsUpdated);
}

QString CaptureController::formatBytes(qint64 bytes)
{
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KiB").arg(bytes / 1024.0, 0, 'f', 1);
    }
    if (bytes < 1024LL * 1024 * 1024) {
        return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    }
    return QStringLiteral("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString CaptureController::totalBytesFormatted() const
{
    return formatBytes(capture_.cum_bytes);
}

void CaptureController::resetTrafficRate(bool clearHistory)
{
    rateTimer_.stop();
    pps_ = 0;
    bytesPerSec_ = 0;
    if (clearHistory) {
        lastPacketCount_ = 0;
        lastBytesCount_ = 0;
        rateHistory_.clear();
    }
    trafficRateFormatted_ = QStringLiteral("0 pps (0 B/s)");
    emit trafficRateChanged();
}

void CaptureController::updateTrafficRate()
{
    const int curCount = static_cast<int>(capture_.count);
    const qint64 curBytes = capture_.cum_bytes;
    const int deltaPackets = (std::max)(0, curCount - lastPacketCount_);
    const qint64 deltaBytes = (std::max)(0LL, curBytes - lastBytesCount_);
    lastPacketCount_ = curCount;
    lastBytesCount_ = curBytes;

    pps_ = deltaPackets;
    bytesPerSec_ = deltaBytes;

    rateHistory_.append(pps_);
    while (rateHistory_.size() > kRateHistoryBins) {
        rateHistory_.removeFirst();
    }

    trafficRateFormatted_ = QStringLiteral("%1 pps (%2/s)").arg(pps_).arg(formatBytes(bytesPerSec_));
    emit trafficRateChanged();
}

void CaptureController::updateSparklineFromDistribution()
{
    rateHistory_.assign(kRateHistoryBins, 0);

    if (capture_.count > 0 && capture_.provider.wth) {
        const nstime_t *tsStart = cap_file_provider_get_frame_ts(&capture_.provider, 1);
        const nstime_t *tsEnd = cap_file_provider_get_frame_ts(&capture_.provider, capture_.count);
        if (tsStart && tsEnd) {
            const double startSec = tsStart->secs + tsStart->nsecs / 1e9;
            const double endSec = tsEnd->secs + tsEnd->nsecs / 1e9;
            const double span = endSec - startSec;
            if (span > 0.0) {
                const uint32_t total = capture_.count;
                const uint32_t step = (std::max)(1u, total / static_cast<uint32_t>(kSparklineSampleDivisor));
                for (uint32_t f = 1; f <= total; f += step) {
                    const nstime_t *ts = cap_file_provider_get_frame_ts(&capture_.provider, f);
                    if (ts) {
                        const double s = ts->secs + ts->nsecs / 1e9;
                        const int bin =
                            std::clamp(static_cast<int>((s - startSec) / span * static_cast<double>(kRateHistoryBins)),
                                       0, kRateHistoryBins - 1);
                        rateHistory_[bin]++;
                    }
                }
            } else {
                rateHistory_[0] = static_cast<int>(capture_.count);
            }
        } else {
            rateHistory_[0] = static_cast<int>(capture_.count);
        }
    }

    pps_ = 0;
    bytesPerSec_ = 0;
    trafficRateFormatted_ = QStringLiteral("%1 pkts (%2)").arg(capture_.count).arg(formatBytes(capture_.cum_bytes));
    emit trafficRateChanged();
}

bool CaptureController::initialize(const char *executable, Wstui::InterfaceDiscovery discovery)
{
    if (initialized_) {
        return true;
    }

    bool progdirsInit = false;
    bool wtapInit = false;
    auto initRollback = qScopeGuard([&] {
        if (wtapInit) {
            wtap_cleanup();
        }
        if (progdirsInit) {
            free_progdirs();
        }
    });

    ws_log_init(nullptr, "wstui");
    init_process_policies();
    relinquish_special_privs_perm();
    char *error = configuration_init(executable, "wireshark");
    if (error) {
        report(QString::fromUtf8(error));
        g_free(error);
        return false;
    }
    progdirsInit = true;

    init_terminal_callbacks();
    init_report_alert_box("wstui");

    const file_extension_info *extensions = nullptr;
    unsigned count = 0;
    application_file_extensions(&extensions, &count);
    wtap_init(true, application_configuration_environment_prefix(), extensions, count);
    wtapInit = true;

    epan_app_data_t app = {};
    app.env_var_prefix = application_configuration_environment_prefix();
    app.col_fmt = application_columns();
    app.num_cols = application_num_columns();
    app.register_func = register_all_protocols;
    app.handoff_func = register_all_protocol_handoffs;
    if (!epan_init(nullptr, nullptr, true, &app)) {
        report(QStringLiteral("Cannot initialize dissection engine"));
        return false;
    }

    epan_load_settings();
    prefs_apply_all();
    recent_init();
    recent.packet_list_colorize = true;
    recent.aggregation_view = false;
    timestamp_set_type(TS_RELATIVE);
    timestamp_set_precision(TS_PREC_AUTO);
    timestamp_set_seconds_type(TS_SECONDS_DEFAULT);
    cap_file_init(&capture_);
    build_column_format_array(&capture_.cinfo, prefs.num_cols, true);

    char *colorError = nullptr;
    if (!color_filters_init(&colorError, nullptr, application_configuration_environment_prefix())) {
        report(QString::fromUtf8(colorError));
        g_free(colorError);
    }
    cf_callback_add(captureEvent, this);

    capture_opts_init(&capture_opts_, getInterfaceListCallback);
    capture_input_init(&cap_session_, &capture_);
    capture_callback_add(captureSessionCallback, this);
    if (discovery == Wstui::InterfaceDiscovery::Enabled) {
        refreshInterfaces();
    }

    PacketListRecord::setMaxCache(prefs.gui_packet_list_cached_rows_max);
    packet_source_.resetColumns();
    loadSettings();
    initialized_ = true;
    initRollback.dismiss();

    if (interfaceStats_ && interfacePickerOpen_ && !capturing_) {
        interfaceStats_->start();
    }
    return true;
}

void CaptureController::loadSettings()
{
    const QString path = settingsPath();
    if (path.isEmpty() || !QFile::exists(path)) {
        return;
    }

    QSettings settings(path, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        qWarning("Failed to read settings from %s (status %d)", qPrintable(path), int(settings.status()));
        return;
    }

    bool okSchema = false;
    const int schemaVersion = settings.value(QStringLiteral("schema_version")).toInt(&okSchema);
    if (!okSchema || schemaVersion != Wstui::kSettingsSchemaVersion) {
        qWarning("Ignoring settings in %s with unsupported schema_version", qPrintable(path));
        return;
    }

    const QString themeStr = settings.value(QStringLiteral("theme")).toString();
    if (const auto parsedTheme = Wstui::themeFromKey(themeStr)) {
        theme_ = *parsedTheme;
    }

    const QString colorModeStr = settings.value(QStringLiteral("color_mode")).toString();
    if (const auto parsedMode = Wstui::colorModeFromKey(colorModeStr)) {
        colorizer_.setColorMode(*parsedMode);
    }

    const QString presetStr = settings.value(QStringLiteral("layout_preset")).toString();
    if (const auto parsedPreset = Wstui::layoutPresetFromKey(presetStr)) {
        layoutPreset_ = *parsedPreset;
    }

    const QByteArray layoutB64 = settings.value(QStringLiteral("layout_b64")).toByteArray();
    if (!layoutB64.isEmpty()) {
        const auto decodedResult = QByteArray::fromBase64Encoding(layoutB64, QByteArray::AbortOnBase64DecodingErrors);
        if (decodedResult.decodingStatus == QByteArray::Base64DecodingStatus::Ok) {
            const QString decoded = QString::fromUtf8(decodedResult.decoded);
            if (!decoded.isEmpty()) {
                layout_ = decoded;
            }
        } else {
            qWarning("Ignoring malformed layout_b64 in %s", qPrintable(path));
        }
    }
}

void CaptureController::saveSettings()
{
    const QString path = settingsPath();
    if (path.isEmpty()) {
        return;
    }

    const QFileInfo fi(path);
    if (!fi.dir().mkpath(QStringLiteral("."))) {
        qWarning("Failed to create settings directory %s", qPrintable(fi.dir().path()));
        return;
    }

    QSettings settings(path, QSettings::IniFormat);
    settings.setValue(QStringLiteral("schema_version"), Wstui::kSettingsSchemaVersion);
    settings.setValue(QStringLiteral("theme"), Wstui::themeKey(theme_));
    settings.setValue(QStringLiteral("color_mode"), Wstui::colorModeKey(colorizer_.colorMode()));
    settings.setValue(QStringLiteral("layout_preset"), Wstui::layoutPresetKey(layoutPreset_));
    if (layout_.isEmpty()) {
        settings.remove(QStringLiteral("layout_b64"));
    } else {
        settings.setValue(QStringLiteral("layout_b64"), QString::fromLatin1(layout_.toUtf8().toBase64()));
    }
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qWarning("Failed to persist settings to %s (status %d)", qPrintable(path), int(settings.status()));
    }
}

void CaptureController::scheduleSaveSettings()
{
    settingsDirty_ = true;
    saveSettingsTimer_.start();
}

void CaptureController::flushSettings()
{
    saveSettingsTimer_.stop();
    if (!settingsDirty_) {
        return;
    }
    settingsDirty_ = false;
    if (initialized_) {
        saveSettings();
    }
}

void CaptureController::setTheme(Wstui::ThemeId theme)
{
    if (theme_ != theme) {
        theme_ = theme;
        invalidateBytesCache();
        emit themeChanged();
        scheduleSaveSettings();
    }
}

void CaptureController::setColorMode(Wstui::ColorMode mode)
{
    if (colorizer_.colorMode() != mode) {
        colorizer_.setColorMode(mode);
        scheduleSaveSettings();
    }
}

void CaptureController::applyCliColorMode(Wstui::ColorMode mode)
{
    colorizer_.setColorMode(mode);
}

void CaptureController::nextColorMode()
{
    colorizer_.nextColorMode();
    scheduleSaveSettings();
}

void CaptureController::prevColorMode()
{
    colorizer_.prevColorMode();
    scheduleSaveSettings();
}

void CaptureController::setLayoutPreset(Wstui::LayoutPreset preset)
{
    if (layoutPreset_ != preset) {
        layoutPreset_ = preset;
        emit layoutPresetChanged();
        scheduleSaveSettings();
    }
}

void CaptureController::setLayout(const QString &layout)
{
    if (layout_ != layout) {
        layout_ = layout;
        emit layoutChanged();
        scheduleSaveSettings();
    }
}

void CaptureController::resetLayout()
{
    setLayoutPreset(Wstui::LayoutPreset::Auto);
    setLayout(QString());
    flushSettings();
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

void CaptureController::teardownLiveCapture()
{
    if (capturing_ || captureStopping_) {
        capturing_ = false;
        captureStopping_ = false;
        pendingAction_ = PendingAction::None;
    }

    const bool sessionActive = (cap_session_.state != CAPTURE_STOPPED) || (cap_session_.pipe_input_id != 0) ||
                               (cap_session_.fork_child != WS_INVALID_PID);

    if (!sessionActive) {
        return;
    }

    if (cap_session_.capture_opts) {
        extcap_session_stop(&cap_session_);
    }

    if (cap_session_.pipe_input_id) {
        g_source_remove(cap_session_.pipe_input_id);
        cap_session_.pipe_input_id = 0;
    }

#ifdef _WIN32
    if (cap_session_.signal_pipe_write_fd >= 0) {
        _close(cap_session_.signal_pipe_write_fd);
        cap_session_.signal_pipe_write_fd = -1;
    }
    if (cap_session_.fork_child != WS_INVALID_PID && cap_session_.fork_child != nullptr) {
        HANDLE proc = reinterpret_cast<HANDLE>(cap_session_.fork_child);
        sync_pipe_kill(cap_session_.fork_child);
        WaitForSingleObject(proc, 1000);
        CloseHandle(proc);
        cap_session_.fork_child = WS_INVALID_PID;
    }
#else
    if (cap_session_.fork_child != WS_INVALID_PID && cap_session_.fork_child > 0) {
        const pid_t childPid = cap_session_.fork_child;
        sync_pipe_kill(childPid);
        auto waitBounded = [childPid](std::chrono::milliseconds timeout) -> bool {
            QDeadlineTimer deadline(timeout);
            for (;;) {
                int wstatus = 0;
                const pid_t res = waitpid(childPid, &wstatus, WNOHANG);
                if (res == childPid) {
                    return true;
                }
                if (res < 0) {
                    if (errno == EINTR) {
                        continue;
                    }
                    return true;
                }
                if (deadline.hasExpired()) {
                    return false;
                }
                QThread::msleep(10);
            }
        };
        if (!waitBounded(std::chrono::milliseconds(500))) {
            kill(childPid, SIGKILL);
            waitBounded(std::chrono::milliseconds(500));
        }
        cap_session_.fork_child = WS_INVALID_PID;
    }
#endif

    if (capture_.state == FILE_READ_IN_PROGRESS) {
        if (capture_.provider.wth) {
            wtap_sequential_close(capture_.provider.wth);
        }
        postseq_cleanup_all_protocols();
        capture_.state = FILE_READ_ABORTED;
    }

    if (cap_session_.state != CAPTURE_STOPPED) {
        wtap_rec_cleanup(&cap_session_.rec);
        if (cap_session_.frame_cksum != nullptr) {
            fifo_string_cache_free(&cap_session_.frame_dup_cache);
            g_checksum_free(cap_session_.frame_cksum);
            cap_session_.frame_cksum = nullptr;
        }
        if (cap_session_.wtap) {
            wtap_close(cap_session_.wtap);
            cap_session_.wtap = nullptr;
        }
        g_queue_clear_full(&cap_session_.toolbar_queue,
                           [](void *msg) { iface_toolbar_message_free(static_cast<iface_toolbar_message_t *>(msg)); });
        g_mutex_clear(&cap_session_.toolbar_mutex);
        cap_session_.state = CAPTURE_STOPPED;
    }
}

CaptureController::~CaptureController()
{
    flushSettings();
    followStream_.shutdown();

    // Stop and join InterfaceStatistics worker thread BEFORE closing captures
    // or tearing down global Wireshark state (epan_cleanup / free_progdirs).
    if (interfaceStats_) {
        delete interfaceStats_;
        interfaceStats_ = nullptr;
    }

    teardownLiveCapture();

    setBusy(false);
    close();
    colorizer_.detach();

    if (terminalController == this) {
        terminalController = nullptr;
    }

    if (initialized_) {
        g_free(capture_.source);
        capture_.source = nullptr;
        capture_callback_remove(captureSessionCallback, this);
        capture_opts_cleanup(&capture_opts_);
        cf_callback_remove(captureEvent, this);
        col_cleanup(&capture_.cinfo);
        recent_cleanup();
        epan_cleanup();
        wtap_cleanup();
        free_progdirs();
    }
}

void CaptureController::setBusy(bool busy)
{
    if (busy_ != busy) {
        busy_ = busy;
        emit busyChanged();
        if (!busy_ && pendingAction_ != PendingAction::None && !capturing_ && !captureStopping_) {
            QMetaObject::invokeMethod(this, &CaptureController::executePendingAction, Qt::QueuedConnection);
        }
    }
}

void CaptureController::report(const QString &message)
{
    ++reportSerial_;
    status_ = message;
    emit statusChanged();
    emit changed();
}

void CaptureController::syncVisibleCount()
{
    const int cur = packets_.rowCount();
    if (cur != lastVisibleCount_) {
        lastVisibleCount_ = cur;
        emit visibleCountChanged();
    }
}

bool CaptureController::followLoading() const
{
    return followStream_.followLoading();
}

void CaptureController::closeFollowStream()
{
    if (busy_) {
        return;
    }
    followStream_.closeFollowStream();
}

void CaptureController::invalidateBytesCache()
{
    bytesDirty_ = true;
    emit bytesChanged();
}

void CaptureController::clearSelection()
{
    followStream_.invalidateStreamInfoCache();
    protocol_.setRootNode(nullptr, nullptr);
    if (capture_.edt || capture_.current_frame) {
        cf_unselect_packet(&capture_);
    }
    bytes_.clear();
    invalidateBytesCache();
    selectedRow_ = -1;
    fieldStart_ = -1;
    fieldLength_ = 0;
    selectedByte_ = -1;
    emit highlightChanged();
    emit selectedByteChanged();
    emit selectedPacketChanged();
    emit streamInfoChanged();
}

void CaptureController::close()
{
    if (!initialized_ || busy_) {
        return;
    }
    if (capturing_ || captureStopping_) {
        pendingAction_ = PendingAction::Close;
        if (capturing_) {
            stopCapture();
        }
        return;
    }
    setBusy(true);
    followStream_.stopFollowWorker();
    followStream_.clearFollowStreamCache();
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
    filename_.clear();
    loadMs_ = 0;
    filterMs_ = 0;
    setBusy(false);
    capturing_ = false;
    captureStopping_ = false;
    resetTrafficRate(true);
    emit capturingChanged();
    emit changed();
    emit totalCountChanged();
    syncVisibleCount();
}

bool CaptureController::open(const QString &path)
{
    if (!initialized_ || busy_) {
        return false;
    }
    if (capturing_ || captureStopping_) {
        pendingAction_ = PendingAction::Open;
        pendingPath_ = path;
        if (capturing_) {
            stopCapture();
        }
        return true;
    }
    close();
    captureInterface_.clear();
    captureStopped_ = false;
    emit captureInterfaceChanged();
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
        emit changed();
        return false;
    }
    filename_ = QFileInfo(path).fileName();
    const auto result = cf_read(&capture_, false);
    packets_.flushVisibleRows();
    setBusy(false);
    emit totalCountChanged();
    syncVisibleCount();
    if (result != CF_READ_OK) {
        if (capture_.state == FILE_CLOSED) {
            filename_.clear();
        }
        clearSelection();
        emit changed();
        return false;
    }
    loadMs_ = timer.elapsed();
    emit timingsChanged();
    updateSparklineFromDistribution();
    selectRow(packets_.rowCount() ? 0 : -1);
    report(QStringLiteral("%1 packets | loaded in %2 ms").arg(capture_.count).arg(loadMs_));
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
            bytes_ = QByteArray(reinterpret_cast<const char *>(ws_buffer_start_ptr(&capture_.rec.data)),
                                static_cast<qsizetype>(frame->cap_len));
            fieldStart_ = -1;
            fieldLength_ = 0;
            selectedByte_ = -1;
            invalidateBytesCache();
            followStream_.invalidateStreamInfoCache();
            emit highlightChanged();
            emit selectedByteChanged();
            emit selectedPacketChanged();
            emit streamInfoChanged();
        } else {
            clearSelection();
        }
    } else {
        clearSelection();
    }
    setBusy(false);
    emit changed();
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
        emit changed();
        return false;
    }
    filter_ = filter;
    filterMs_ = timer.elapsed();
    emit filterChanged();
    emit timingsChanged();
    int row = selected ? packets_.packetNumberToRow(selected) : -1;
    if (row < 0 && packets_.rowCount()) {
        row = 0;
    }
    selectRow(row);
    report(QStringLiteral("%1 / %2 packets | filter in %3 ms")
               .arg(packets_.rowCount())
               .arg(capture_.count)
               .arg(filterMs_));
    return true;
}

QVariantMap CaptureController::filterSuggestions(const QString &filterText, int cursorPosition) const
{
    return filterSuggestions_.filterSuggestions(filterText, cursorPosition);
}

QString CaptureController::selectedProtocol() const
{
    if (selectedRow_ < 0 || selectedRow_ >= packets_.rowCount()) {
        return QString();
    }

    // 1. Check innermost / highest protocol layer from dissected edt tree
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

    // 2. Check the Protocol column in the packet list
    for (int col = 0; col < static_cast<int>(prefs.num_cols); ++col) {
        if (get_column_format(col) == COL_PROTOCOL) {
            const QString colProto =
                packets_.data(packets_.index(selectedRow_, col), Qt::DisplayRole).toString().trimmed().toLower();
            if (!colProto.isEmpty()) {
                if (proto_get_id_by_filter_name(colProto.toUtf8().constData()) != -1) {
                    return colProto;
                }
                if (colProto.startsWith(QLatin1String("tls")))
                    return QStringLiteral("tls");
                if (colProto == QLatin1String("dhcp"))
                    return QStringLiteral("dhcp");
                if (colProto.startsWith(QLatin1String("http")))
                    return QStringLiteral("http");
                if (colProto == QLatin1String("dns"))
                    return QStringLiteral("dns");
                if (colProto == QLatin1String("ntp"))
                    return QStringLiteral("ntp");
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

bool CaptureController::followStream()
{
    const auto info = followStream_.streamInfo(&capture_, selectedRow_, packets_.rowCount());
    if (!info.has_value() || info->filter.isEmpty()) {
        return false;
    }
    report(QStringLiteral("Following %1 stream %2").arg(info->protocol).arg(info->streamId));
    return applyFilter(info->filter);
}

void CaptureController::requestFollowStream(int streamIndex, Wstui::FollowDirection direction,
                                            Wstui::FollowFormat format)
{
    FollowStreamRequest req;
    req.capture = &capture_;
    req.selectedRow = selectedRow_;
    req.rowCount = packets_.rowCount();
    req.busy = busy_;
    req.initialized = initialized_;
    req.streamIndex = streamIndex;
    req.direction = direction;
    req.format = format;
    req.updateMode = Wstui::FollowUpdateMode::Initial;
    followStream_.requestFollowStream(req);
}

void CaptureController::refreshFollowStream(int streamIndex, Wstui::FollowDirection direction,
                                            Wstui::FollowFormat format)
{
    FollowStreamRequest req;
    req.capture = &capture_;
    req.selectedRow = selectedRow_;
    req.rowCount = packets_.rowCount();
    req.busy = busy_;
    req.initialized = initialized_;
    req.streamIndex = streamIndex;
    req.direction = direction;
    req.format = format;
    req.updateMode = Wstui::FollowUpdateMode::LiveRefresh;
    followStream_.requestFollowStream(req);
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
    req.initialized = initialized_;
    req.streamIndex = streamIndex;
    req.direction = direction;
    req.format = format;
    req.protocol = protocol;
    auto res = followStream_.followStreamData(req);
    setBusy(false);
    return res;
}

void CaptureController::selectField(int start, int length)
{
    if (fieldStart_ == start && fieldLength_ == length) {
        return;
    }
    fieldStart_ = start;
    fieldLength_ = length;
    if (selectedByte_ >= 0 && (selectedByte_ < start || selectedByte_ >= start + length)) {
        selectedByte_ = -1;
        emit selectedByteChanged();
    }
    invalidateBytesCache();
    emit highlightChanged();
}

void CaptureController::clearFieldSelection()
{
    selectField(-1, 0);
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

void CaptureController::selectByte(int offset)
{
    if (selectedByte_ == offset) {
        return;
    }
    selectedByte_ = offset;
    invalidateBytesCache();
    emit selectedByteChanged();
}

QString CaptureController::bytes() const
{
    if (!bytesDirty_) {
        return cachedBytesFormatted_;
    }
    cachedBytesFormatted_ = formatBytesAnsi();
    bytesDirty_ = false;
    return cachedBytesFormatted_;
}

QString CaptureController::formatBytesAnsi() const
{
    if (bytes_.isEmpty()) {
        return QString();
    }
    const auto *data = reinterpret_cast<const unsigned char *>(bytes_.constData());
    const int count = static_cast<int>(bytes_.size());

    QString formatted;
    formatted.reserve((count / 16 + 1) * 128);

    static constexpr char kHexChars[] = "0123456789abcdef";

    QString byteEsc;
    QString fieldEsc;
    QString offsetEsc;
    switch (theme_) {
    case Wstui::ThemeId::WiresharkLight:
        byteEsc = QStringLiteral("\033[1;48;2;48;114;204;38;2;255;255;255m");
        fieldEsc = QStringLiteral("\033[1;48;2;212;228;252;38;2;17;35;71m");
        offsetEsc = QStringLiteral("\033[38;2;85;87;83m");
        break;
    case Wstui::ThemeId::WiresharkDark:
        byteEsc = QStringLiteral("\033[1;48;2;91;158;230;38;2;10;24;40m");
        fieldEsc = QStringLiteral("\033[1;48;2;42;64;104;38;2;230;237;245m");
        offsetEsc = QStringLiteral("\033[2m");
        break;
    case Wstui::ThemeId::Terminal:
        byteEsc = QStringLiteral("\033[1;7;33m");
        fieldEsc = QStringLiteral("\033[1;4;36m");
        offsetEsc = QStringLiteral("\033[2m");
        break;
    }

    QString hex;
    hex.reserve(80);
    QString ascii;
    ascii.reserve(40);

    for (int row = 0; row < count; row += 16) {
        char offsetBuf[16];
        std::snprintf(offsetBuf, sizeof(offsetBuf), "%06x  ", row);
        formatted.append(offsetEsc);
        formatted.append(QLatin1String(offsetBuf));
        formatted.append(QLatin1String("\033[0m"));

        hex.clear();
        ascii.clear();

        for (int i = 0; i < 16; ++i) {
            const int idx = row + i;
            if (idx < count) {
                const unsigned char b = data[idx];
                const bool inField =
                    (fieldStart_ >= 0 && fieldLength_ > 0 && idx >= fieldStart_ && idx < fieldStart_ + fieldLength_);
                const bool isByte = (selectedByte_ >= 0 && idx == selectedByte_);
                const char c = (b >= 32 && b <= 126) ? static_cast<char>(b) : '.';

                const char bHex[3] = {kHexChars[(b >> 4) & 0x0f], kHexChars[b & 0x0f], '\0'};

                if (isByte) {
                    hex.append(byteEsc);
                    hex.append(QLatin1String(bHex));
                    hex.append(QLatin1String("\033[0m "));

                    ascii.append(byteEsc);
                    ascii.append(QLatin1Char(c));
                    ascii.append(QLatin1String("\033[0m"));
                } else if (inField) {
                    hex.append(fieldEsc);
                    hex.append(QLatin1String(bHex));
                    hex.append(QLatin1String("\033[0m "));

                    ascii.append(fieldEsc);
                    ascii.append(QLatin1Char(c));
                    ascii.append(QLatin1String("\033[0m"));
                } else {
                    hex.append(QLatin1String(bHex));
                    hex.append(QLatin1Char(' '));
                    ascii.append(QLatin1Char(c));
                }
            } else {
                hex.append(QLatin1String("   "));
            }
        }
        formatted.append(hex);
        formatted.append(QLatin1Char(' '));
        formatted.append(ascii);
        formatted.append(QLatin1Char('\n'));
    }
    return formatted;
}

QVariantList CaptureController::columns(int width) const
{
    QVariantList columns;
    int remaining = width - 2;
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
            cells = width < 140 ? 0 : 10;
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

void CaptureController::onCaptureSessionEvent(int event, capture_session *session)
{
    Q_UNUSED(session);
    switch (event) {
    case capture_cb_capture_prepared:
        capturing_ = true;
        captureStopped_ = false;
        emit capturingChanged();
        report(QStringLiteral("Capture prepared on ") + captureInterface_);
        captureStatusSerial_ = reportSerial_;
        break;
    case capture_cb_capture_update_started:
        capturing_ = true;
        captureStopped_ = false;
        emit capturingChanged();
        report(QStringLiteral("Capturing live on ") + captureInterface_);
        captureStatusSerial_ = reportSerial_;
        break;
    case capture_cb_capture_update_continue:
        packets_.flushVisibleRows();
        emit changed();
        emit totalCountChanged();
        syncVisibleCount();
        break;
    case capture_cb_capture_update_finished:
    case capture_cb_capture_fixed_finished:
        capturing_ = false;
        captureStopping_ = false;
        captureStopped_ = true;
        resetTrafficRate(false);
        packets_.flushVisibleRows();
        emit capturingChanged();
        report(QStringLiteral("%1 packets captured | stopped").arg(capture_.count));
        emit changed();
        emit totalCountChanged();
        syncVisibleCount();
        if (interfaceStats_ && interfacePickerOpen_) {
            interfaceStats_->resumeSampling();
        }
        QMetaObject::invokeMethod(this, &CaptureController::executePendingAction, Qt::QueuedConnection);
        break;
    case capture_cb_capture_stopping:
        capturing_ = false;
        captureStopping_ = true;
        captureStopped_ = true;
        emit capturingChanged();
        report(QStringLiteral("Stopping capture..."));
        break;
    case capture_cb_capture_failed:
        capturing_ = false;
        captureStopping_ = false;
        resetTrafficRate(false);
        if (!captureStopped_ && reportSerial_ == captureStatusSerial_) {
            report(QStringLiteral("Capture failed"));
        }
        emit capturingChanged();
        if (interfaceStats_ && interfacePickerOpen_) {
            interfaceStats_->resumeSampling();
        }
        QMetaObject::invokeMethod(this, &CaptureController::executePendingAction, Qt::QueuedConnection);
        break;
    default:
        break;
    }
}

QVariantList CaptureController::refreshInterfaces()
{
    if (interfaceStats_) {
        interfaceStats_->resetActivity();
    }
    interfaceList_.clear();
    lastInterfaceError_.clear();
    int err = 0;
    char *err_str = nullptr;
    GList *if_list = capture_interface_list(&err, &err_str, nullptr);
    const auto freeErrStr = qScopeGuard([&] { g_free(err_str); });
    if (err != 0 || (err_str && err_str[0] != '\0')) {
        lastInterfaceError_ = (err_str && err_str[0] != '\0') ? QString::fromUtf8(err_str)
                                                              : QStringLiteral("Unable to list capture interfaces");
        report(lastInterfaceError_);
    }
    if (!if_list) {
        emit interfaceListChanged();
        return interfaceList_;
    }

    for (GList *item = if_list; item; item = g_list_next(item)) {
        auto *ifinfo = static_cast<if_info_t *>(item->data);
        if (!ifinfo || !ifinfo->name) {
            continue;
        }
        QVariantMap map;
        const QString name = QString::fromUtf8(ifinfo->name);
        map[QStringLiteral("name")] = name;
        QString desc;
        if (ifinfo->friendly_name && std::strlen(ifinfo->friendly_name) > 0) {
            desc = QString::fromUtf8(ifinfo->friendly_name);
        } else if (ifinfo->vendor_description && std::strlen(ifinfo->vendor_description) > 0) {
            desc = QString::fromUtf8(ifinfo->vendor_description);
        } else {
            desc = name;
        }
        map[QStringLiteral("description")] = desc;
        map[QStringLiteral("loopback")] = ifinfo->loopback;
        interfaceList_.append(map);
    }

    free_interface_list(if_list);
    emit interfaceListChanged();
    return interfaceList_;
}

bool CaptureController::startCapture(const QString &iface, const QString &cfilter, int maxPackets)
{
    if (!initialized_ || busy_) {
        return false;
    }
    if (maxPackets < 0) {
        report(QStringLiteral("Capture packet count must be positive"));
        return false;
    }
    if (capturing_ || captureStopping_) {
        pendingAction_ = PendingAction::StartCapture;
        pendingIface_ = iface;
        pendingCfilter_ = cfilter;
        pendingMaxPackets_ = maxPackets;
        if (capturing_) {
            stopCapture();
        }
        return true;
    }
    close();

    if (interfaceStats_) {
        interfaceStats_->pauseSampling();
    }
    auto resumeStatsOnFail = qScopeGuard([this] {
        if (interfaceStats_ && interfacePickerOpen_) {
            interfaceStats_->resumeSampling();
        }
    });

    QString targetIface = iface.trimmed();
    if (targetIface.isEmpty()) {
        if (!interfaceList_.isEmpty()) {
            targetIface = interfaceList_[0].toMap().value(QStringLiteral("name")).toString();
        } else {
#if defined(Q_OS_WIN)
            report(QStringLiteral("No capture interfaces available"));
            return false;
#elif defined(Q_OS_MACOS) || defined(Q_OS_FREEBSD) || defined(Q_OS_NETBSD) || defined(Q_OS_OPENBSD)
            targetIface = QStringLiteral("lo0");
#else
            targetIface = QStringLiteral("lo");
#endif
        }
    }

    capture_opts_cleanup(&capture_opts_);
    capture_opts_init(&capture_opts_, getInterfaceListCallback);

    quint64 preOptSerial = reportSerial_;
    int status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'i',
                                      targetIface.toUtf8().constData());
    if (status != 0) {
        if (reportSerial_ == preOptSerial) {
            report(QStringLiteral("Failed to configure interface: ") + targetIface);
        }
        return false;
    }

    const QString trimmedFilter = cfilter.trimmed();
    if (!trimmedFilter.isEmpty()) {
        preOptSerial = reportSerial_;
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'f',
                                      trimmedFilter.toUtf8().constData());
        if (status != 0) {
            if (reportSerial_ == preOptSerial) {
                report(QStringLiteral("Failed to configure capture filter: ") + cfilter);
            }
            return false;
        }
    }

    if (maxPackets > 0) {
        const QByteArray countStr = QByteArray::number(maxPackets);
        preOptSerial = reportSerial_;
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'c',
                                      countStr.constData());
        if (status != 0) {
            if (reportSerial_ == preOptSerial) {
                report(QStringLiteral("Failed to configure capture packet count: ") + QString::number(maxPackets));
            }
            return false;
        }
    }

    capture_opts_.real_time_mode = true;
    capture_opts_.show_info = false;

    capture_input_init(&cap_session_, &capture_);

    const QString prevIface = captureInterface_;
    const QString prevFilter = captureFilter_;
    const int prevMaxPackets = maxPackets_;
    const QString prevFilename = filename_;

    captureInterface_ = targetIface;
    captureFilter_ = trimmedFilter;
    maxPackets_ = maxPackets;
    filename_ = QStringLiteral("live:%1").arg(targetIface);

    report(QStringLiteral("Starting capture on %1...").arg(targetIface));
    const quint64 preStartSerial = reportSerial_;
    captureStatusSerial_ = preStartSerial;
    setBusy(true);
    if (!capture_start(&capture_opts_, nullptr, &cap_session_, &info_data_, nullptr)) {
        capturing_ = false;
        captureStopping_ = false;
        captureStopped_ = false;
        captureInterface_ = prevIface;
        captureFilter_ = prevFilter;
        maxPackets_ = prevMaxPackets;
        filename_ = prevFilename;
        setBusy(false);
        emit capturingChanged();
        if (reportSerial_ == preStartSerial) {
            report(QStringLiteral("Failed to start live capture on ") + targetIface);
        }
        return false;
    }
    resumeStatsOnFail.dismiss();
    setBusy(false);

    emit captureInterfaceChanged();
    emit changed();

    capturing_ = true;
    captureStopping_ = false;
    captureStopped_ = false;
    resetTrafficRate(true);
    rateTimer_.start();
    setInterfacePickerOpen(false);
    emit capturingChanged();
    return true;
}

void CaptureController::stopCapture()
{
    if (!capturing_ && !captureStopping_) {
        return;
    }
    if (capturing_) {
        capturing_ = false;
        captureStopping_ = true;
        captureStopped_ = true;
        resetTrafficRate(false);
        emit capturingChanged();
        report(QStringLiteral("Stopping capture..."));
        capture_stop(&cap_session_);
    }
}

void CaptureController::toggleCapture()
{
    if (capturing_ || captureStopping_) {
        stopCapture();
    } else if (captureStopped_ && !captureInterface_.isEmpty()) {
        startCapture(captureInterface_, captureFilter_, maxPackets_);
    } else {
        setInterfacePickerOpen(!interfacePickerOpen_);
    }
}

void CaptureController::restartCapture()
{
    if (!captureInterface_.isEmpty()) {
        startCapture(captureInterface_, captureFilter_, maxPackets_);
    }
}

void CaptureController::executePendingAction()
{
    if (busy_ || capturing_ || captureStopping_) {
        return;
    }
    const PendingAction act = pendingAction_;
    pendingAction_ = PendingAction::None;
    switch (act) {
    case PendingAction::Close:
        close();
        break;
    case PendingAction::Open: {
        const QString path = pendingPath_;
        pendingPath_.clear();
        open(path);
        break;
    }
    case PendingAction::StartCapture: {
        const QString iface = pendingIface_;
        const QString cfilter = pendingCfilter_;
        const int maxPkts = pendingMaxPackets_;
        pendingIface_.clear();
        pendingCfilter_.clear();
        pendingMaxPackets_ = 0;
        startCapture(iface, cfilter, maxPkts);
        break;
    }
    case PendingAction::None:
        break;
    }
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

QString CaptureController::selectedBytesHex() const
{
    if (bytes_.isEmpty()) {
        return QString();
    }
    if (fieldStart_ >= 0 && fieldLength_ > 0 && fieldStart_ < bytes_.size()) {
        const qsizetype len = (std::min)(static_cast<qsizetype>(fieldLength_), bytes_.size() - fieldStart_);
        return QString::fromLatin1(bytes_.mid(fieldStart_, len).toHex(' '));
    }
    return QString::fromLatin1(bytes_.toHex(' '));
}

void CaptureController::setInterfacePickerOpen(bool open)
{
    if (interfacePickerOpen_ != open) {
        interfacePickerOpen_ = open;
        if (interfaceStats_) {
            if (interfacePickerOpen_ && !capturing_) {
                if (interfaceStats_->isRunning()) {
                    interfaceStats_->resumeSampling();
                } else {
                    interfaceStats_->start();
                }
            } else {
                interfaceStats_->pauseSampling();
            }
        }
        emit interfacePickerOpenChanged();
    }
}

void CaptureController::onInterfaceStatsUpdated()
{
    interfaceStatsRevision_++;
    emit interfaceStatsUpdated();
}

bool CaptureController::interfaceIsActive(const QString &ifaceName) const
{
    return interfaceStats_ ? interfaceStats_->isActive(ifaceName) : false;
}

unsigned CaptureController::interfaceRate(const QString &ifaceName) const
{
    return interfaceStats_ ? interfaceStats_->rate(ifaceName) : 0;
}

QList<int> CaptureController::pointsFor(const QString &ifaceName) const
{
    return interfaceStats_ ? interfaceStats_->pointsFor(ifaceName) : QList<int>{};
}
