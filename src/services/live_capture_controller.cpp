// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/live_capture_controller.h"

#include "core/ptyshark_types.h"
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

void LiveCaptureController::bindHost(ILiveCaptureHost *host)
{
    host_ = host;
}

void LiveCaptureController::initializeSession()
{
    if (sessionInitialized_ || !host_ || !host_->captureFile()) {
        return;
    }
    capture_opts_init(&capture_opts_, getInterfaceListCallback);
    capture_input_init(&cap_session_, host_->captureFile());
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
    userStopped_ = false;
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
    userStopped_ = false;
    if (changedState) {
        emit capturingChanged();
    }
}

void LiveCaptureController::setPendingAction(PendingAction next)
{
    QString displacedGuarded;
    if (const auto *prev = std::get_if<PendingGuarded>(&pendingAction_)) {
        const auto *nextGuarded = std::get_if<PendingGuarded>(&next);
        if (!nextGuarded || nextGuarded->actionId != prev->actionId) {
            displacedGuarded = prev->actionId;
        }
    }
    pendingAction_ = std::move(next);
    if (!displacedGuarded.isEmpty()) {
        emit guardedStopCancelled(displacedGuarded);
    }
}

void LiveCaptureController::queueClose()
{
    setPendingAction(PendingClose{});
    if (capturing_) {
        stopCapture();
    }
}

void LiveCaptureController::queueOpen(const QString &path)
{
    setPendingAction(PendingOpen{path});
    if (capturing_) {
        stopCapture();
    }
}

void LiveCaptureController::notifyNotBusy()
{
    if (std::get_if<std::monostate>(&pendingAction_) == nullptr && !capturing_ && !captureStopping_) {
        QMetaObject::invokeMethod(this, &LiveCaptureController::executePendingAction, Qt::QueuedConnection);
    }
}

void LiveCaptureController::teardown()
{
    if (capturing_ || captureStopping_) {
        capturing_ = false;
        captureStopping_ = false;
        userStopped_ = false;
        setPendingAction(std::monostate{});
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
    // Wireshark's capture_sync.c closes signal_pipe_write_fd without resetting it
    // to -1 right after resetting fork_child = WS_INVALID_PID; only close the pipe
    // while fork_child is still alive to prevent a CRT double-close abort.
    const bool childAlive = (cap_session_.fork_child != WS_INVALID_PID && cap_session_.fork_child != nullptr);
    if (childAlive && cap_session_.signal_pipe_write_fd >= 0) {
        _close(cap_session_.signal_pipe_write_fd);
    }
    cap_session_.signal_pipe_write_fd = -1;
    if (childAlive) {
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

    capture_file *cf = host_ ? host_->captureFile() : nullptr;
    if (cf && cf->state == FILE_READ_IN_PROGRESS) {
        if (cf->provider.wth) {
            wtap_sequential_close(cf->provider.wth);
        }
        postseq_cleanup_all_protocols();
        cf->state = FILE_READ_ABORTED;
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

    if (host_) {
        if (TrafficTelemetry *tel = host_->telemetry()) {
            tel->resetRate(Ptyshark::HistoryReset::Keep);
        }
        if (InterfaceListModel *ifaces = host_->interfaces()) {
            ifaces->setSamplingSuspended(false);
        }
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
    capture_file *cf = host_ ? host_->captureFile() : nullptr;
    switch (event) {
    case capture_cb_capture_prepared: {
        const bool stateChanged = !capturing_ || captureStopped_ || captureStopping_;
        capturing_ = true;
        captureStopping_ = false;
        captureStopped_ = false;
        userStopped_ = false;
        if (stateChanged) {
            emit capturingChanged();
        }
        if (host_) {
            host_->report(QStringLiteral("Capture prepared on ") + captureInterface_);
            captureStatusSerial_ = host_->reportSerial();
        } else {
            captureStatusSerial_ = 0;
        }
        break;
    }
    case capture_cb_capture_update_started: {
        const bool stateChanged = !capturing_ || captureStopped_ || captureStopping_;
        capturing_ = true;
        captureStopping_ = false;
        captureStopped_ = false;
        userStopped_ = false;
        if (stateChanged) {
            emit capturingChanged();
        }
        if (host_) {
            host_->report(QStringLiteral("Capturing live on ") + captureInterface_);
            captureStatusSerial_ = host_->reportSerial();
        } else {
            captureStatusSerial_ = 0;
        }
        break;
    }
    case capture_cb_capture_update_continue:
        if (host_) {
            host_->onLivePacketsArrived();
        }
        break;
    case capture_cb_capture_update_finished:
    case capture_cb_capture_fixed_finished: {
        capturing_ = false;
        captureStopping_ = false;
        userStopped_ = false;
        const bool hasCapturedFrames = cf && cf->count > 0;
        captureStopped_ = hasCapturedFrames;
        const bool hadWriteFile = !writeFile_.isEmpty();
        // Match upstream Wireshark capture_input_closed(): clear -w output path on stop
        // so restarting a capture writes to a fresh tempfile instead of truncating the saved file.
        writeFile_.clear();
        if (host_) {
            if (!hasCapturedFrames) {
                host_->setFilename(QString());
            }
            if (TrafficTelemetry *tel = host_->telemetry()) {
                tel->resetRate(Ptyshark::HistoryReset::Keep);
            }
            host_->onCaptureFinished();
        }
        if (hadWriteFile) {
            emit writeFileChanged();
        }
        emit capturingChanged();
        if (host_ && cf) {
            host_->report(QStringLiteral("%1 packets captured | stopped").arg(cf->count));
        }
        if (host_) {
            if (InterfaceListModel *ifaces = host_->interfaces()) {
                ifaces->setSamplingSuspended(false);
            }
        }
        QMetaObject::invokeMethod(this, &LiveCaptureController::executePendingAction, Qt::QueuedConnection);
        break;
    }
    case capture_cb_capture_stopping: {
        const bool alreadyStopping = captureStopping_ && !capturing_;
        capturing_ = false;
        captureStopping_ = true;
        userStopped_ = true;
        if (!alreadyStopping) {
            emit capturingChanged();
            if (host_) {
                host_->report(QStringLiteral("Stopping capture..."));
            }
        }
        break;
    }
    case capture_cb_capture_failed: {
        const bool wasUserStopped = userStopped_;
        const bool hadWriteFile = !writeFile_.isEmpty();
        capturing_ = false;
        captureStopping_ = false;
        captureStopped_ = false;
        userStopped_ = false;
        writeFile_.clear();
        if (host_) {
            if (!cf || cf->state == FILE_CLOSED) {
                host_->setFilename(QString());
            }
            if (TrafficTelemetry *tel = host_->telemetry()) {
                tel->resetRate(Ptyshark::HistoryReset::Keep);
            }
            if (!wasUserStopped && host_->reportSerial() == captureStatusSerial_) {
                host_->report(QStringLiteral("Capture failed"));
            }
        }
        if (hadWriteFile) {
            emit writeFileChanged();
        }
        emit capturingChanged();
        if (host_) {
            if (InterfaceListModel *ifaces = host_->interfaces()) {
                ifaces->setSamplingSuspended(false);
            }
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
    if (!sessionInitialized_ || !host_ || !host_->isInitialized() || host_->isBusy()) {
        return false;
    }
    if (maxPackets < 0) {
        host_->report(QStringLiteral("Capture packet count must be positive"));
        return false;
    }
    if (capturing_ || captureStopping_) {
        setPendingAction(PendingStart{iface, cfilter, maxPackets, writeFile});
        if (capturing_) {
            stopCapture();
        }
        return true;
    }
    InterfaceListModel *ifaces = host_->interfaces();
    QString targetIface = iface.trimmed();
    if (targetIface.isEmpty()) {
        if (ifaces) {
            ifaces->ensureRefreshed();
        }
        const QString defaultName = ifaces ? ifaces->defaultInterfaceName() : QString();
        if (!defaultName.isEmpty()) {
            targetIface = defaultName;
        } else {
#if defined(Q_OS_WIN)
            host_->report(QStringLiteral("No capture interfaces available"));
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

    quint64 preOptSerial = host_->reportSerial();
    int status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'i',
                                      targetIface.toUtf8().constData());
    if (status != 0) {
        if (host_->reportSerial() == preOptSerial) {
            host_->report(QStringLiteral("Failed to configure interface: ") + targetIface);
        }
        return false;
    }

    const QString trimmedFilter = cfilter.trimmed();
    if (!trimmedFilter.isEmpty()) {
        preOptSerial = host_->reportSerial();
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'f',
                                      trimmedFilter.toUtf8().constData());
        if (status != 0) {
            if (host_->reportSerial() == preOptSerial) {
                host_->report(QStringLiteral("Failed to configure capture filter: ") + cfilter);
            }
            return false;
        }
    }

    if (maxPackets > 0) {
        const QByteArray countStr = QByteArray::number(maxPackets);
        preOptSerial = host_->reportSerial();
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'c',
                                      countStr.constData());
        if (status != 0) {
            if (host_->reportSerial() == preOptSerial) {
                host_->report(QStringLiteral("Failed to configure capture packet count: ") +
                              QString::number(maxPackets));
            }
            return false;
        }
    }

    const QString trimmedWriteFile = writeFile.trimmed();
    if (!trimmedWriteFile.isEmpty()) {
        preOptSerial = host_->reportSerial();
        status = capture_opts_add_opt(application_configuration_environment_prefix(), &capture_opts_, 'w',
                                      trimmedWriteFile.toUtf8().constData());
        if (status != 0) {
            if (host_->reportSerial() == preOptSerial) {
                host_->report(QStringLiteral("Failed to configure capture output file: ") + trimmedWriteFile);
            }
            return false;
        }
    }

    const QString preservedDisplayFilter = host_->displayFilter();
    host_->closeCapture();
    if (!preservedDisplayFilter.isEmpty()) {
        host_->applyDisplayFilter(preservedDisplayFilter);
    }

    if (ifaces) {
        ifaces->setSamplingSuspended(true);
    }
    auto resumeStatsOnFail = qScopeGuard([ifaces] {
        if (ifaces) {
            ifaces->setSamplingSuspended(false);
        }
    });

    capture_opts_.real_time_mode = true;
    capture_opts_.show_info = false;

    capture_input_init(&cap_session_, host_->captureFile());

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
    host_->setFilename(QStringLiteral("live:%1").arg(targetIface));

    host_->report(QStringLiteral("Starting capture on %1...").arg(targetIface));
    const quint64 preStartSerial = host_->reportSerial();
    captureStatusSerial_ = preStartSerial;
    host_->setBusy(true);
    if (!capture_start(&capture_opts_, nullptr, &cap_session_, &info_data_, nullptr)) {
        capturing_ = false;
        captureStopping_ = false;
        captureStopped_ = false;
        userStopped_ = false;
        const bool hadIface = !captureInterface_.isEmpty();
        const bool hadWrite = !writeFile_.isEmpty();
        captureInterface_.clear();
        captureFilter_.clear();
        maxPackets_ = 0;
        writeFile_.clear();
        host_->setFilename(QString());
        host_->setBusy(false);
        if (hadIface) {
            emit captureInterfaceChanged();
        }
        if (hadWrite) {
            emit writeFileChanged();
        }
        emit capturingChanged();
        if (host_->reportSerial() == preStartSerial) {
            host_->report(QStringLiteral("Failed to start live capture on ") + targetIface);
        }
        return false;
    }
    resumeStatsOnFail.dismiss();

    // Update capturing state BEFORE releasing busy so notifyNotBusy() never runs
    // queued actions prematurely; avoid emitting a duplicate capturingChanged() if
    // capture_cb_capture_prepared already updated state synchronously.
    const bool needStateEmit = !capturing_ && !captureStopping_ && cap_session_.state != CAPTURE_STOPPED;
    if (needStateEmit) {
        capturing_ = true;
        captureStopping_ = false;
        captureStopped_ = false;
    }
    if (TrafficTelemetry *tel = host_->telemetry()) {
        tel->startLiveSampling();
    }
    host_->setBusy(false);
    if (needStateEmit) {
        emit capturingChanged();
    }
    emit captureStarted();
    return true;
}

void LiveCaptureController::stopCapture()
{
    if (!capturing_) {
        return;
    }
    capturing_ = false;
    captureStopping_ = true;
    userStopped_ = true;
    if (host_) {
        if (TrafficTelemetry *tel = host_->telemetry()) {
            tel->resetRate(Ptyshark::HistoryReset::Keep);
        }
    }
    emit capturingChanged();
    if (host_) {
        host_->report(QStringLiteral("Stopping capture..."));
    }
    capture_stop(&cap_session_);
}

void LiveCaptureController::stopForGuardedAction(const QString &actionId)
{
    if (!capturing_ && !captureStopping_) {
        emit guardedStopFinished(actionId);
        return;
    }
    setPendingAction(PendingGuarded{actionId});
    if (capturing_) {
        stopCapture();
    }
}

void LiveCaptureController::toggleCapture()
{
    if (capturing_ || captureStopping_) {
        stopCapture();
    } else if (captureStopped_ && !captureInterface_.isEmpty()) {
        startCapture(captureInterface_, captureFilter_, maxPackets_, QString());
    } else {
        emit interfacePickerRequested();
    }
}

void LiveCaptureController::restartCapture()
{
    if (!captureInterface_.isEmpty()) {
        // Always write restarts to a fresh tempfile so a prior -w file is never truncated.
        startCapture(captureInterface_, captureFilter_, maxPackets_, QString());
    }
}

void LiveCaptureController::executePendingAction()
{
    if ((host_ && host_->isBusy()) || capturing_ || captureStopping_) {
        return;
    }
    PendingAction act = std::move(pendingAction_);
    pendingAction_ = std::monostate{};

    if (std::get_if<PendingClose>(&act) != nullptr) {
        if (host_) {
            host_->closeCapture();
        }
    } else if (auto *open = std::get_if<PendingOpen>(&act)) {
        if (host_) {
            host_->openCapture(open->path);
        }
    } else if (auto *start = std::get_if<PendingStart>(&act)) {
        startCapture(start->iface, start->cfilter, start->maxPackets, start->writeFile);
    } else if (auto *guarded = std::get_if<PendingGuarded>(&act)) {
        emit guardedStopFinished(guarded->actionId);
    }
}
