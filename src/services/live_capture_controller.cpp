// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/live_capture_controller.h"

#include "models/interface_list_model.h"
#include "services/traffic_telemetry.h"

#include <QDeadlineTimer>
#include <QScopeGuard>
#include <QThread>
#include <cerrno>
#include <chrono>

#include "file.h"
#include <app/application_flavor.h>
#include <capture/capture_sync.h>
#include <extcap.h>
#include <ui/iface_toolbar.h>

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

namespace
{

GList *getInterfaceListCallback(int *err, char **err_str)
{
    return capture_interface_list(err, err_str, nullptr);
}

} // namespace

LiveCaptureController::LiveCaptureController(QObject *parent) : QObject(parent)
{
    cap_session_.fork_child = WS_INVALID_PID;
    cap_session_.state = CAPTURE_STOPPED;
#ifdef _WIN32
    cap_session_.signal_pipe_write_fd = -1;
#endif
}

LiveCaptureController::~LiveCaptureController()
{
    teardown();
    cleanupSession();
}

void LiveCaptureController::bindHost(LiveCaptureHost host)
{
    host_ = std::move(host);
}

void LiveCaptureController::initializeSession()
{
    if (sessionInitialized_ || !host_.capture) {
        return;
    }
    capture_opts_init(&capture_opts_, getInterfaceListCallback);
    capture_input_init(&cap_session_, host_.capture);
    capture_callback_add(captureSessionCallback, this);
    sessionInitialized_ = true;
}

void LiveCaptureController::cleanupSession()
{
    if (!sessionInitialized_) {
        return;
    }
    capture_callback_remove(captureSessionCallback, this);
    capture_opts_cleanup(&capture_opts_);
    sessionInitialized_ = false;
}

void LiveCaptureController::clearInterfaceState()
{
    const bool hadIface = !captureInterface_.isEmpty();
    const bool hadStopped = captureStopped_;
    const bool hadWriteFile = !writeFile_.isEmpty();
    captureInterface_.clear();
    writeFile_.clear();
    captureStopped_ = false;
    if (hadIface) {
        emit captureInterfaceChanged();
    }
    if (hadWriteFile) {
        emit writeFileChanged();
    }
    if (hadStopped) {
        emit capturingChanged();
    }
}

void LiveCaptureController::resetAfterClose()
{
    const bool changedState = capturing_ || captureStopping_;
    capturing_ = false;
    captureStopping_ = false;
    if (changedState) {
        emit capturingChanged();
    }
}

void LiveCaptureController::queueClose()
{
    pendingAction_ = PendingAction::Close;
    if (capturing_) {
        stopCapture();
    }
}

void LiveCaptureController::queueOpen(const QString &path)
{
    pendingAction_ = PendingAction::Open;
    pendingPath_ = path;
    if (capturing_) {
        stopCapture();
    }
}

void LiveCaptureController::notifyNotBusy()
{
    if (pendingAction_ != PendingAction::None && !capturing_ && !captureStopping_) {
        QMetaObject::invokeMethod(this, &LiveCaptureController::executePendingAction, Qt::QueuedConnection);
    }
}

void LiveCaptureController::teardown()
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

    if (host_.capture && host_.capture->state == FILE_READ_IN_PROGRESS) {
        if (host_.capture->provider.wth) {
            wtap_sequential_close(host_.capture->provider.wth);
        }
        postseq_cleanup_all_protocols();
        host_.capture->state = FILE_READ_ABORTED;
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

void LiveCaptureController::captureSessionCallback(int event, capture_session *cap_session, void *user_data)
{
    auto *self = static_cast<LiveCaptureController *>(user_data);
    if (self) {
        self->onCaptureSessionEvent(event, cap_session);
    }
}

void LiveCaptureController::onCaptureSessionEvent(int event, capture_session *session)
{
    if (session != &cap_session_) {
        return;
    }
    switch (event) {
    case capture_cb_capture_prepared:
        capturing_ = true;
        captureStopped_ = false;
        emit capturingChanged();
        if (host_.report) {
            host_.report(QStringLiteral("Capture prepared on ") + captureInterface_);
        }
        captureStatusSerial_ = host_.reportSerial ? host_.reportSerial() : 0;
        break;
    case capture_cb_capture_update_started:
        capturing_ = true;
        captureStopped_ = false;
        emit capturingChanged();
        if (host_.report) {
            host_.report(QStringLiteral("Capturing live on ") + captureInterface_);
        }
        captureStatusSerial_ = host_.reportSerial ? host_.reportSerial() : 0;
        break;
    case capture_cb_capture_update_continue:
        if (host_.onLivePacketsArrived) {
            host_.onLivePacketsArrived();
        }
        break;
    case capture_cb_capture_update_finished:
    case capture_cb_capture_fixed_finished: {
        capturing_ = false;
        captureStopping_ = false;
        const bool hasCapturedFrames = host_.capture && host_.capture->count > 0;
        captureStopped_ = hasCapturedFrames;
        const bool hadWriteFile = !writeFile_.isEmpty();
        // Match upstream Wireshark capture_input_closed(): clear -w output path on stop
        // so restarting a capture writes to a fresh tempfile instead of truncating the saved file.
        writeFile_.clear();
        if (!hasCapturedFrames && host_.setFilename) {
            host_.setFilename(QString());
        }
        if (host_.telemetry) {
            host_.telemetry->resetRate(false);
        }
        if (host_.onCaptureFinished) {
            host_.onCaptureFinished();
        }
        if (hadWriteFile) {
            emit writeFileChanged();
        }
        emit capturingChanged();
        if (host_.report && host_.capture) {
            host_.report(QStringLiteral("%1 packets captured | stopped").arg(host_.capture->count));
        }
        if (host_.interfaces) {
            host_.interfaces->setSamplingSuspended(false);
        }
        QMetaObject::invokeMethod(this, &LiveCaptureController::executePendingAction, Qt::QueuedConnection);
        break;
    }
    case capture_cb_capture_stopping:
        capturing_ = false;
        captureStopping_ = true;
        captureStopped_ = true;
        emit capturingChanged();
        if (host_.report) {
            host_.report(QStringLiteral("Stopping capture..."));
        }
        break;
    case capture_cb_capture_failed: {
        const bool wasStopped = captureStopped_;
        const bool hadWriteFile = !writeFile_.isEmpty();
        capturing_ = false;
        captureStopping_ = false;
        captureStopped_ = false;
        writeFile_.clear();
        if (host_.setFilename && (!host_.capture || host_.capture->state == FILE_CLOSED)) {
            host_.setFilename(QString());
        }
        if (host_.telemetry) {
            host_.telemetry->resetRate(false);
        }
        if (!wasStopped && host_.reportSerial && host_.reportSerial() == captureStatusSerial_) {
            if (host_.report) {
                host_.report(QStringLiteral("Capture failed"));
            }
        }
        if (hadWriteFile) {
            emit writeFileChanged();
        }
        emit capturingChanged();
        if (host_.interfaces) {
            host_.interfaces->setSamplingSuspended(false);
        }
        QMetaObject::invokeMethod(this, &LiveCaptureController::executePendingAction, Qt::QueuedConnection);
        break;
    }
    default:
        break;
    }
}

bool LiveCaptureController::startCapture(const QString &iface, const QString &cfilter, int maxPackets,
                                         const QString &writeFile)
{
    if (!host_.isInitialized || !host_.isInitialized() || (host_.isBusy && host_.isBusy())) {
        return false;
    }
    if (maxPackets < 0) {
        if (host_.report) {
            host_.report(QStringLiteral("Capture packet count must be positive"));
        }
        return false;
    }
    if (capturing_ || captureStopping_) {
        pendingAction_ = PendingAction::StartCapture;
        pendingIface_ = iface;
        pendingCfilter_ = cfilter;
        pendingMaxPackets_ = maxPackets;
        pendingWriteFile_ = writeFile;
        if (capturing_) {
            stopCapture();
        }
        return true;
    }
    QString targetIface = iface.trimmed();
    if (targetIface.isEmpty()) {
        if (host_.interfaces) {
            host_.interfaces->ensureRefreshed();
        }
        const QString defaultName = host_.interfaces ? host_.interfaces->defaultInterfaceName() : QString();
        if (!defaultName.isEmpty()) {
            targetIface = defaultName;
        } else {
#if defined(Q_OS_WIN)
            if (host_.report) {
                host_.report(QStringLiteral("No capture interfaces available"));
            }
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

    quint64 preOptSerial = host_.reportSerial ? host_.reportSerial() : 0;
    int status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'i',
                                      targetIface.toUtf8().constData());
    if (status != 0) {
        if (host_.report && (!host_.reportSerial || host_.reportSerial() == preOptSerial)) {
            host_.report(QStringLiteral("Failed to configure interface: ") + targetIface);
        }
        return false;
    }

    const QString trimmedFilter = cfilter.trimmed();
    if (!trimmedFilter.isEmpty()) {
        preOptSerial = host_.reportSerial ? host_.reportSerial() : 0;
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'f',
                                      trimmedFilter.toUtf8().constData());
        if (status != 0) {
            if (host_.report && (!host_.reportSerial || host_.reportSerial() == preOptSerial)) {
                host_.report(QStringLiteral("Failed to configure capture filter: ") + cfilter);
            }
            return false;
        }
    }

    if (maxPackets > 0) {
        const QByteArray countStr = QByteArray::number(maxPackets);
        preOptSerial = host_.reportSerial ? host_.reportSerial() : 0;
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'c',
                                      countStr.constData());
        if (status != 0) {
            if (host_.report && (!host_.reportSerial || host_.reportSerial() == preOptSerial)) {
                host_.report(QStringLiteral("Failed to configure capture packet count: ") +
                             QString::number(maxPackets));
            }
            return false;
        }
    }

    const QString trimmedWriteFile = writeFile.trimmed();
    if (!trimmedWriteFile.isEmpty()) {
        preOptSerial = host_.reportSerial ? host_.reportSerial() : 0;
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'w',
                                      trimmedWriteFile.toUtf8().constData());
        if (status != 0) {
            if (host_.report && (!host_.reportSerial || host_.reportSerial() == preOptSerial)) {
                host_.report(QStringLiteral("Failed to configure capture output file: ") + trimmedWriteFile);
            }
            return false;
        }
    }

    const QString preservedDisplayFilter = host_.displayFilter ? host_.displayFilter() : QString();
    if (host_.closeCapture) {
        host_.closeCapture();
    }
    if (!preservedDisplayFilter.isEmpty() && host_.applyDisplayFilter) {
        host_.applyDisplayFilter(preservedDisplayFilter);
    }

    if (host_.interfaces) {
        host_.interfaces->setSamplingSuspended(true);
    }
    auto resumeStatsOnFail = qScopeGuard([this] {
        if (host_.interfaces) {
            host_.interfaces->setSamplingSuspended(false);
        }
    });

    capture_opts_.real_time_mode = true;
    capture_opts_.show_info = false;

    capture_input_init(&cap_session_, host_.capture);

    const QString prevIface = captureInterface_;
    const QString prevWriteFile = writeFile_;

    captureInterface_ = targetIface;
    captureFilter_ = trimmedFilter;
    maxPackets_ = maxPackets;
    writeFile_ = trimmedWriteFile;
    if (prevIface != captureInterface_) {
        emit captureInterfaceChanged();
    }
    if (prevWriteFile != writeFile_) {
        emit writeFileChanged();
    }
    if (host_.setFilename) {
        host_.setFilename(QStringLiteral("live:%1").arg(targetIface));
    }

    if (host_.report) {
        host_.report(QStringLiteral("Starting capture on %1...").arg(targetIface));
    }
    const quint64 preStartSerial = host_.reportSerial ? host_.reportSerial() : 0;
    captureStatusSerial_ = preStartSerial;
    if (host_.setBusy) {
        host_.setBusy(true);
    }
    if (!capture_start(&capture_opts_, nullptr, &cap_session_, &info_data_, nullptr)) {
        capturing_ = false;
        captureStopping_ = false;
        captureStopped_ = false;
        const bool hadIface = !captureInterface_.isEmpty();
        const bool hadWrite = !writeFile_.isEmpty();
        captureInterface_.clear();
        captureFilter_.clear();
        maxPackets_ = 0;
        writeFile_.clear();
        if (host_.setFilename) {
            host_.setFilename(QString());
        }
        if (host_.setBusy) {
            host_.setBusy(false);
        }
        if (hadIface) {
            emit captureInterfaceChanged();
        }
        if (hadWrite) {
            emit writeFileChanged();
        }
        emit capturingChanged();
        if (host_.report && (!host_.reportSerial || host_.reportSerial() == preStartSerial)) {
            host_.report(QStringLiteral("Failed to start live capture on ") + targetIface);
        }
        return false;
    }
    resumeStatsOnFail.dismiss();
    if (host_.setBusy) {
        host_.setBusy(false);
    }

    capturing_ = true;
    captureStopping_ = false;
    captureStopped_ = false;
    if (host_.telemetry) {
        host_.telemetry->startLiveSampling();
    }
    if (host_.interfaces) {
        host_.interfaces->setPickerOpen(false);
    }
    emit capturingChanged();
    return true;
}

void LiveCaptureController::stopCapture()
{
    if (!capturing_ && !captureStopping_) {
        return;
    }
    if (capturing_) {
        capturing_ = false;
        captureStopping_ = true;
        captureStopped_ = true;
        if (host_.telemetry) {
            host_.telemetry->resetRate(false);
        }
        emit capturingChanged();
        if (host_.report) {
            host_.report(QStringLiteral("Stopping capture..."));
        }
        capture_stop(&cap_session_);
    }
}

void LiveCaptureController::stopForGuardedAction(const QString &actionId)
{
    if (!capturing_ && !captureStopping_) {
        emit guardedStopFinished(actionId);
        return;
    }
    pendingAction_ = PendingAction::GuardedCallback;
    pendingGuardedAction_ = actionId;
    if (capturing_) {
        stopCapture();
    }
}

void LiveCaptureController::toggleCapture()
{
    if (capturing_ || captureStopping_) {
        stopCapture();
    } else if (captureStopped_ && !captureInterface_.isEmpty()) {
        startCapture(captureInterface_, captureFilter_, maxPackets_, writeFile_);
    } else if (host_.interfaces) {
        host_.interfaces->setPickerOpen(!host_.interfaces->isPickerOpen());
    }
}

void LiveCaptureController::restartCapture()
{
    if (!captureInterface_.isEmpty()) {
        startCapture(captureInterface_, captureFilter_, maxPackets_, writeFile_);
    }
}

void LiveCaptureController::executePendingAction()
{
    if ((host_.isBusy && host_.isBusy()) || capturing_ || captureStopping_) {
        return;
    }
    const PendingAction act = pendingAction_;
    pendingAction_ = PendingAction::None;
    switch (act) {
    case PendingAction::Close:
        if (host_.closeCapture) {
            host_.closeCapture();
        }
        break;
    case PendingAction::Open: {
        const QString path = pendingPath_;
        pendingPath_.clear();
        if (host_.openCapture) {
            host_.openCapture(path);
        }
        break;
    }
    case PendingAction::StartCapture: {
        const QString iface = pendingIface_;
        const QString cfilter = pendingCfilter_;
        const int maxPkts = pendingMaxPackets_;
        const QString writePath = pendingWriteFile_;
        pendingIface_.clear();
        pendingCfilter_.clear();
        pendingMaxPackets_ = 0;
        pendingWriteFile_.clear();
        startCapture(iface, cfilter, maxPkts, writePath);
        break;
    }
    case PendingAction::GuardedCallback: {
        const QString actionId = pendingGuardedAction_;
        pendingGuardedAction_.clear();
        emit guardedStopFinished(actionId);
        break;
    }
    case PendingAction::None:
        break;
    }
}
