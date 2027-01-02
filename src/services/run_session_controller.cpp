// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/run_session_controller.h"

#include "app/app_context.h"
#include "models/interface_list_model.h"
#include "services/live_capture_controller.h"
#include "services/tls_stream_correlator.h"

#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QSet>
#include <algorithm>

#ifdef Q_OS_LINUX
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include <wsutil/process_lookup.h>

namespace
{

template <typename T> QString formatFieldMembershipClause(const QString &fieldName, const QVector<T> &values)
{
    if (values.isEmpty()) {
        return QString();
    }
    if (values.size() == 1) {
        return QStringLiteral("%1 == %2").arg(fieldName).arg(values.first());
    }
    QStringList items;
    items.reserve(values.size());
    for (const T v : values) {
        items.append(QString::number(v));
    }
    return QStringLiteral("%1 in {%2}").arg(fieldName, items.join(QStringLiteral(", ")));
}

} // namespace

RunSessionController::RunSessionController(QObject *parent) : QObject(parent)
{
    filterRefreshTimer_.setSingleShot(true);
    connect(&filterRefreshTimer_, &QTimer::timeout, this, &RunSessionController::flushPendingFilterRefresh);

    descendantPollTimer_.setSingleShot(false);
    descendantPollTimer_.setInterval(400);
    connect(&descendantPollTimer_, &QTimer::timeout, this, &RunSessionController::refreshDescendantParentPids);

    connect(&keylog_, &TlsKeylogSession::keysUpdated, this, [this]() {
        emit keysChanged();
        if (host_) {
            if (TlsStreamCorrelator *correlator = host_->tlsStreamCorrelator()) {
                correlator->setTargetClientRandoms(keylog_.clientRandoms());
            }
            host_->refreshTlsSecrets();
        }
    });
}

RunSessionController::~RunSessionController()
{
    cleanup();
}

void RunSessionController::bindHost(IRunSessionHost *host)
{
    host_ = host;
    if (!captureSignalsConnected_ && host_ && host_->liveCapture()) {
        LiveCaptureController *live = host_->liveCapture();
        connect(live, &LiveCaptureController::captureUpdateStarted, this,
                &RunSessionController::handleCaptureUpdateStarted);
        connect(live, &LiveCaptureController::captureFailed, this, &RunSessionController::handleCaptureFailed);
        connect(live, &LiveCaptureController::capturingChanged, this, &RunSessionController::handleCaptureStateChanged);
        captureSignalsConnected_ = true;
    }
    if (!correlatorConnected_ && host_ && host_->tlsStreamCorrelator()) {
        connect(host_->tlsStreamCorrelator(), &TlsStreamCorrelator::matchedStreamsChanged, this,
                &RunSessionController::handleMatchedStreamsChanged);
        correlatorConnected_ = true;
    }
}

void RunSessionController::configure(const RunSessionConfig &config)
{
    filterRefreshTimer_.stop();
    descendantPollTimer_.stop();
    config_ = config;
    if (config_.workingDirectory.isEmpty() && config_.mode != Ptyshark::RunMode::None) {
        config_.workingDirectory = QDir::currentPath();
    }
    childPid_ = -1;
    exitCode_ = -1;
    errorMessage_.clear();
    trackedParentPids_.clear();
    matchedTcpStreams_.clear();
    matchedUdpStreams_.clear();
    processFilterActive_ = false;
    dsbWriteAttempted_ = false;
    setState(Ptyshark::RunState::Idle);
    emit configChanged();
    emit childPidChanged();
    emit exitCodeChanged();
    emit processFilterChanged();
}

bool RunSessionController::ptyViewAvailable() const
{
#ifdef PTYSHARK_HAS_PTYVIEW
    return true;
#else
    return false;
#endif
}

bool RunSessionController::usesEmbeddedPane() const
{
    if (!ptyViewAvailable()) {
        return false;
    }
    return config_.mode == Ptyshark::RunMode::Command || config_.mode == Ptyshark::RunMode::Shell;
}

bool RunSessionController::processLookupSupported() const
{
    return ws_process_lookup_supported();
}

bool RunSessionController::canRerun() const
{
    if (!isActive() || config_.mode == Ptyshark::RunMode::CommandWait) {
        return false;
    }
    return state_ == Ptyshark::RunState::Idle || state_ == Ptyshark::RunState::Exited ||
           state_ == Ptyshark::RunState::Failed;
}

QString RunSessionController::commandDisplay() const
{
    if (config_.mode == Ptyshark::RunMode::Shell) {
        return config_.program.isEmpty() ? QStringLiteral("shell") : QFileInfo(config_.program).fileName();
    }
    if (config_.program.isEmpty()) {
        return QString();
    }
    QStringList parts;
    parts.append(config_.program);
    parts.append(config_.arguments);
    return parts.join(QLatin1Char(' '));
}

QProcessEnvironment RunSessionController::buildChildProcessEnvironment() const
{
    return keylog_.buildChildProcessEnvironment();
}

QString RunSessionController::buildProcessFilterClause(qint64 pid)
{
    if (pid <= 0) {
        return QString();
    }
    return buildProcessFilterClause({pid}, {}, {});
}

QString RunSessionController::buildProcessFilterClause(const QVector<qint64> &parentPids,
                                                       const QVector<quint32> &tcpStreams,
                                                       const QVector<quint32> &udpStreams)
{
    QVector<qint64> pids;
    pids.reserve(parentPids.size());
    for (const qint64 pid : parentPids) {
        if (pid > 0) {
            pids.append(pid);
        }
    }
    std::sort(pids.begin(), pids.end());
    pids.erase(std::unique(pids.begin(), pids.end()), pids.end());

    QVector<quint32> tcps = tcpStreams;
    std::sort(tcps.begin(), tcps.end());
    tcps.erase(std::unique(tcps.begin(), tcps.end()), tcps.end());

    QVector<quint32> udps = udpStreams;
    std::sort(udps.begin(), udps.end());
    udps.erase(std::unique(udps.begin(), udps.end()), udps.end());

    QStringList clauses;
    if (!pids.isEmpty()) {
        clauses.append(formatFieldMembershipClause(QStringLiteral("frame.process.pid"), pids));
        clauses.append(formatFieldMembershipClause(QStringLiteral("frame.process.ppid"), pids));
    }
    if (!tcps.isEmpty()) {
        clauses.append(formatFieldMembershipClause(QStringLiteral("tcp.stream"), tcps));
    }
    if (!udps.isEmpty()) {
        clauses.append(formatFieldMembershipClause(QStringLiteral("udp.stream"), udps));
    }
    if (clauses.isEmpty()) {
        return QString();
    }
    return QStringLiteral("(%1)").arg(clauses.join(QStringLiteral(" || ")));
}

QString RunSessionController::composeRunDisplayFilter(qint64 pid, bool processFilterActive, const QString &userFilter)
{
    const QVector<qint64> pids = (pid > 0) ? QVector<qint64>{pid} : QVector<qint64>{};
    return composeRunDisplayFilter(pids, {}, {}, processFilterActive, userFilter);
}

QString RunSessionController::composeRunDisplayFilter(const QVector<qint64> &parentPids,
                                                      const QVector<quint32> &tcpStreams,
                                                      const QVector<quint32> &udpStreams, bool processFilterActive,
                                                      const QString &userFilter)
{
    const QString trimmedUser = userFilter.trimmed();
    if (!processFilterActive) {
        return trimmedUser;
    }
    const QString clause = buildProcessFilterClause(parentPids, tcpStreams, udpStreams);
    if (clause.isEmpty()) {
        return trimmedUser;
    }
    if (trimmedUser.isEmpty()) {
        return clause;
    }
    return QStringLiteral("%1 && (%2)").arg(clause, trimmedUser);
}

QVector<qint64> RunSessionController::collectDescendantParentPidsFromMap(
    qint64 rootPid, const QHash<qint64, QVector<qint64>> &childrenByParent, int maxCount)
{
    if (rootPid <= 0 || maxCount <= 0) {
        return {};
    }
    QVector<qint64> parents;
    parents.append(rootPid);
    QSet<qint64> parentSet{rootPid};
    QSet<qint64> visited{rootPid};
    QVector<qint64> queue{rootPid};

    for (qsizetype head = 0; head < queue.size(); ++head) {
        const qint64 cur = queue.at(head);
        const auto it = childrenByParent.constFind(cur);
        if (it == childrenByParent.constEnd() || it->isEmpty()) {
            continue;
        }
        if (!parentSet.contains(cur) && parents.size() < maxCount) {
            parentSet.insert(cur);
            parents.append(cur);
        }
        for (const qint64 child : *it) {
            if (child > 0 && !visited.contains(child)) {
                visited.insert(child);
                queue.append(child);
            }
        }
    }

    std::sort(parents.begin(), parents.end());
    return parents;
}

QVector<qint64> RunSessionController::collectLiveDescendantParentPids(qint64 rootPid, int maxCount)
{
    if (rootPid <= 0 || maxCount <= 0) {
        return {};
    }
#ifdef Q_OS_LINUX
    DIR *procDir = ::opendir("/proc");
    if (!procDir) {
        return {rootPid};
    }

    QHash<qint64, QVector<qint64>> childrenByParent;
    while (struct dirent *entry = ::readdir(procDir)) {
        const char first = entry->d_name[0];
        if (first < '0' || first > '9') {
            continue;
        }
        char *endPtr = nullptr;
        const long long pidVal = std::strtoll(entry->d_name, &endPtr, 10);
        if (!endPtr || *endPtr != '\0' || pidVal <= 0) {
            continue;
        }
        char statPath[64];
        std::snprintf(statPath, sizeof(statPath), "/proc/%lld/stat", pidVal);
        const int fd = ::open(statPath, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        char buf[512];
        const ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        ::close(fd);
        if (n <= 0) {
            continue;
        }
        buf[n] = '\0';
        const char *rparen = std::strrchr(buf, ')');
        if (!rparen) {
            continue;
        }
        long long ppidVal = 0;
        if (std::sscanf(rparen + 1, " %*c %lld", &ppidVal) == 1 && ppidVal > 0) {
            childrenByParent[static_cast<qint64>(ppidVal)].append(static_cast<qint64>(pidVal));
        }
    }
    ::closedir(procDir);
    return collectDescendantParentPidsFromMap(rootPid, childrenByParent, maxCount);
#else
    return {rootPid};
#endif
}

QStringList RunSessionController::resolveDefaultInterfaces(const QStringList &requested, InterfaceListModel *ifaces)
{
    QStringList cleaned;
    for (const QString &raw : requested) {
        const QString trimmed = raw.trimmed();
        if (!trimmed.isEmpty() && !cleaned.contains(trimmed)) {
            cleaned.append(trimmed);
        }
    }
    if (!cleaned.isEmpty()) {
        return cleaned;
    }

    if (ifaces) {
        ifaces->ensureRefreshed();
    }

#if defined(Q_OS_LINUX)
    if (ifaces) {
        for (const auto &entry : ifaces->entries()) {
            if (entry.name == QLatin1String("any")) {
                return {QStringLiteral("any")};
            }
        }
        const QString def = ifaces->defaultInterfaceName();
        if (!def.isEmpty()) {
            return {def};
        }
    }
    return {QStringLiteral("any")};
#elif defined(Q_OS_MACOS)
    QStringList result;
    if (ifaces) {
        const QString primary = ifaces->defaultInterfaceName();
        if (!primary.isEmpty()) {
            result.append(primary);
        }
        for (const auto &entry : ifaces->entries()) {
            if (entry.name == QLatin1String("lo0") && !result.contains(QStringLiteral("lo0"))) {
                result.append(QStringLiteral("lo0"));
                break;
            }
        }
    }
    if (result.isEmpty()) {
        result.append(QStringLiteral("lo0"));
    }
    return result;
#else
    if (ifaces) {
        const QString primary = ifaces->defaultInterfaceName();
        if (!primary.isEmpty()) {
            return {primary};
        }
    }
    return {};
#endif
}

void RunSessionController::setState(Ptyshark::RunState next, const QString &error)
{
    if (state_ == next && errorMessage_ == error) {
        return;
    }
    state_ = next;
    errorMessage_ = error;
    updateDescendantPolling();
    emit stateChanged();
}

QString RunSessionController::currentProcessFilterClause() const
{
    return buildProcessFilterClause(trackedParentPids_, matchedTcpStreams_, matchedUdpStreams_);
}

void RunSessionController::applyEffectiveFilter()
{
    if (!host_) {
        return;
    }
    if (host_->isBusy()) {
        scheduleFilterRefresh();
        return;
    }
    const QString effective = composeRunDisplayFilter(trackedParentPids_, matchedTcpStreams_, matchedUdpStreams_,
                                                      processFilterActive_, config_.userDisplayFilter);
    if (host_->displayFilter() == effective) {
        return;
    }
    applyingInternalFilter_ = true;
    host_->applyDisplayFilter(effective);
    applyingInternalFilter_ = false;
}

void RunSessionController::scheduleFilterRefresh()
{
    if (!processFilterActive_ || !host_) {
        return;
    }
    if (!filterRefreshTimer_.isActive()) {
        filterRefreshTimer_.start(40);
    }
}

void RunSessionController::flushPendingFilterRefresh()
{
    if (!processFilterActive_ || !host_) {
        return;
    }
    if (host_->isBusy()) {
        filterRefreshTimer_.start(50);
        return;
    }
    applyEffectiveFilter();
}

void RunSessionController::syncCorrelatorStreams()
{
    TlsStreamCorrelator *correlator = host_ ? host_->tlsStreamCorrelator() : nullptr;
    if (!correlator) {
        return;
    }
    const QVector<quint32> nextTcp = correlator->matchedTcpStreams();
    const QVector<quint32> nextUdp = correlator->matchedUdpStreams();
    if (nextTcp == matchedTcpStreams_ && nextUdp == matchedUdpStreams_) {
        return;
    }
    matchedTcpStreams_ = nextTcp;
    matchedUdpStreams_ = nextUdp;
    emit processFilterChanged();
    if (processFilterActive_) {
        scheduleFilterRefresh();
    }
}

void RunSessionController::handleMatchedStreamsChanged()
{
    syncCorrelatorStreams();
}

void RunSessionController::refreshDescendantParentPids()
{
    if (state_ != Ptyshark::RunState::Running || !processFilterActive_ || childPid_ <= 0 || !processLookupSupported()) {
        return;
    }
    if (trackedParentPids_.size() >= kMaxTrackedParentPids) {
        return;
    }
    const QVector<qint64> liveParents = collectLiveDescendantParentPids(childPid_, kMaxTrackedParentPids);
    bool changed = false;
    for (const qint64 pid : liveParents) {
        if (pid <= 0 || trackedParentPids_.contains(pid)) {
            continue;
        }
        if (trackedParentPids_.size() >= kMaxTrackedParentPids) {
            break;
        }
        trackedParentPids_.append(pid);
        changed = true;
    }
    if (changed) {
        std::sort(trackedParentPids_.begin(), trackedParentPids_.end());
        scheduleFilterRefresh();
    }
}

void RunSessionController::updateDescendantPolling()
{
    const bool shouldPoll = (state_ == Ptyshark::RunState::Running) && processFilterActive_ && childPid_ > 0 &&
                            processLookupSupported() && !config_.skipLiveCapture;
    if (shouldPoll) {
        if (!descendantPollTimer_.isActive()) {
            descendantPollTimer_.start();
        }
    } else {
        descendantPollTimer_.stop();
    }
}

bool RunSessionController::beginRun()
{
    if (!isActive() || !host_) {
        return false;
    }
    if (state_ == Ptyshark::RunState::WaitingForCapture || state_ == Ptyshark::RunState::Running ||
        state_ == Ptyshark::RunState::Draining) {
        return false;
    }

    filterRefreshTimer_.stop();
    descendantPollTimer_.stop();

    if (childPid_ != -1) {
        childPid_ = -1;
        emit childPidChanged();
    }
    if (exitCode_ != -1) {
        exitCode_ = -1;
        emit exitCodeChanged();
    }
    const bool hadFilterMeta = processFilterActive_ || !trackedParentPids_.isEmpty() || !matchedTcpStreams_.isEmpty() ||
                               !matchedUdpStreams_.isEmpty();
    trackedParentPids_.clear();
    matchedTcpStreams_.clear();
    matchedUdpStreams_.clear();
    processFilterActive_ = false;
    if (hadFilterMeta) {
        emit processFilterChanged();
    }
    dsbWriteAttempted_ = false;

    TlsStreamCorrelator *correlator = host_->tlsStreamCorrelator();

    if (config_.decryptEnabled) {
        QString keylogErr;
        if (!keylog_.start(keylogErr)) {
            setState(Ptyshark::RunState::Failed, keylogErr);
            host_->report(keylogErr);
            return false;
        }
        if (AppContext *app = host_->appContext()) {
            QString prefErr;
            if (!app->applySessionTlsKeylog(keylog_.filePath(), prefErr)) {
                keylog_.cleanup();
                setState(Ptyshark::RunState::Failed, prefErr);
                host_->report(prefErr);
                return false;
            }
        }
        keylog_.startWatching(150);
        if (correlator) {
            correlator->reset();
            correlator->setEnabled(!config_.skipLiveCapture);
            correlator->setTargetClientRandoms(keylog_.clientRandoms());
        }
        childEnvironment_ = keylog_.childEnvironmentOverrides();
        emit environmentChanged();
    } else {
        keylog_.cleanup();
        if (correlator) {
            correlator->setEnabled(false);
            correlator->reset();
        }
        if (AppContext *app = host_->appContext()) {
            app->restoreDefaultTlsKeylog();
        }
        if (!childEnvironment_.isEmpty()) {
            childEnvironment_.clear();
            emit environmentChanged();
        }
    }

    if (config_.skipLiveCapture) {
        setState(Ptyshark::RunState::WaitingForCapture);
        QMetaObject::invokeMethod(
            this,
            [this]() {
                if (state_ == Ptyshark::RunState::WaitingForCapture) {
                    emit launchChildRequested();
                }
            },
            Qt::QueuedConnection);
        return true;
    }

    LiveCaptureController *live = host_->liveCapture();
    if (!live) {
        setState(Ptyshark::RunState::Failed, QStringLiteral("Live capture controller unavailable"));
        return false;
    }

    // Apply any user-supplied initial display filter before starting capture so
    // non-process-filtered packets are immediately scoped, then refine once PID is known.
    applyingInternalFilter_ = true;
    host_->applyDisplayFilter(config_.userDisplayFilter.trimmed());
    applyingInternalFilter_ = false;

    LiveCaptureStartOptions opts;
    opts.interfaces = resolveDefaultInterfaces(config_.interfaces, host_->interfaces());
    opts.captureFilter = config_.captureFilter;
    opts.maxPackets = config_.maxPackets;
    opts.writeFile = config_.writeFile;
    opts.recordProcessInfo = true;

    setState(Ptyshark::RunState::WaitingForCapture);
    if (!live->startCaptureWithOptions(opts)) {
        keylog_.stopWatching();
        if (correlator) {
            correlator->setEnabled(false);
            correlator->reset();
        }
        const QString err = QStringLiteral("Failed to start live capture for command wrapper");
        setState(Ptyshark::RunState::Failed, err);
        return false;
    }
    return true;
}

bool RunSessionController::rerun()
{
    if (!canRerun()) {
        return false;
    }
    // Never truncate a prior -w file on interactive re-run.
    config_.writeFile.clear();
    return beginRun();
}

void RunSessionController::onLivePacketsArrived()
{
    if (!isActive() || !keylog_.isActive()) {
        return;
    }
    keylog_.refresh();
    syncCorrelatorStreams();
}

void RunSessionController::handleCaptureUpdateStarted()
{
    if (state_ != Ptyshark::RunState::WaitingForCapture) {
        return;
    }
    emit launchChildRequested();
}

void RunSessionController::handleCaptureFailed(const QString &reason)
{
    if (state_ == Ptyshark::RunState::WaitingForCapture) {
        keylog_.stopWatching();
        if (TlsStreamCorrelator *correlator = host_ ? host_->tlsStreamCorrelator() : nullptr) {
            correlator->setEnabled(false);
            correlator->reset();
        }
        setState(Ptyshark::RunState::Failed, reason.isEmpty() ? QStringLiteral("Live capture failed") : reason);
    } else if (state_ == Ptyshark::RunState::Draining) {
        finalizeExitedRun();
    }
}

void RunSessionController::handleCaptureStateChanged()
{
    if (state_ != Ptyshark::RunState::Draining || !host_ || !host_->liveCapture()) {
        return;
    }
    LiveCaptureController *live = host_->liveCapture();
    if (!live->isCapturing() && !live->isStopping()) {
        finalizeExitedRun();
    }
}

void RunSessionController::notifyChildStarted(qint64 pid)
{
    if (childPid_ != pid) {
        childPid_ = pid;
        emit childPidChanged();
    }
    trackedParentPids_.clear();
    if (pid > 0 && processLookupSupported()) {
        trackedParentPids_.append(pid);
    }
    setState(Ptyshark::RunState::Running);

    const bool canScope = processLookupSupported() || config_.decryptEnabled;
    if (config_.processFilterEnabled && canScope && !config_.skipLiveCapture && pid > 0) {
        if (!processFilterActive_) {
            processFilterActive_ = true;
            emit processFilterChanged();
        }
        syncCorrelatorStreams();
        updateDescendantPolling();
        applyEffectiveFilter();
    }

    if (host_) {
        const QString label = commandDisplay();
        if (pid > 0) {
            host_->report(QStringLiteral("Running %1 (PID %2)").arg(label).arg(pid));
        } else {
            host_->report(QStringLiteral("Running %1").arg(label));
        }
    }
}

void RunSessionController::notifyChildFinished(int exitCode)
{
    descendantPollTimer_.stop();
    if (exitCode_ != exitCode) {
        exitCode_ = exitCode;
        emit exitCodeChanged();
    }
    keylog_.refresh();
    keylog_.stopWatching();
    syncCorrelatorStreams();

    if (config_.skipLiveCapture) {
        setState(Ptyshark::RunState::Exited);
        if (host_) {
            host_->report(QStringLiteral("%1 exited (code %2)").arg(commandDisplay()).arg(exitCode));
        }
        emit childExited(exitCode);
        return;
    }

    LiveCaptureController *live = host_ ? host_->liveCapture() : nullptr;
    if (config_.autoStopOnExit && live && live->isCapturing()) {
        setState(Ptyshark::RunState::Draining);
        if (host_) {
            host_->report(
                QStringLiteral("%1 exited (code %2) — draining capture...").arg(commandDisplay()).arg(exitCode));
        }
        live->stopCaptureAfterDrain(config_.drainMs);
        return;
    }

    finalizeExitedRun();
}

void RunSessionController::finalizeExitedRun()
{
    keylog_.refresh();
    if (host_) {
        if (TlsStreamCorrelator *correlator = host_->tlsStreamCorrelator()) {
            correlator->setTargetClientRandoms(keylog_.clientRandoms());
        }
        host_->refreshTlsSecrets();
    }
    syncCorrelatorStreams();
    if (processFilterActive_) {
        filterRefreshTimer_.stop();
        applyEffectiveFilter();
    }
    if (config_.embedSecretsDefault && !config_.writeFile.isEmpty() && !dsbWriteAttempted_ && host_) {
        dsbWriteAttempted_ = true;
        host_->embedSecretsIntoFile(config_.writeFile);
    }
    setState(Ptyshark::RunState::Exited);
    if (host_) {
        const QString keysSuffix =
            (keylog_.keyCount() > 0) ? QStringLiteral(" · %1 TLS keys").arg(keylog_.keyCount()) : QString();
        host_->report(QStringLiteral("%1 exited (code %2)%3").arg(commandDisplay()).arg(exitCode_).arg(keysSuffix));
    }
    emit childExited(exitCode_);
}

void RunSessionController::notifyChildError(const QString &message)
{
    filterRefreshTimer_.stop();
    descendantPollTimer_.stop();
    keylog_.stopWatching();
    if (TlsStreamCorrelator *correlator = host_ ? host_->tlsStreamCorrelator() : nullptr) {
        correlator->setEnabled(false);
    }
    if (host_ && host_->liveCapture() && host_->liveCapture()->isCapturing()) {
        host_->liveCapture()->stopCapture();
    }
    const QString err = message.isEmpty() ? QStringLiteral("Failed to start command") : message;
    setState(Ptyshark::RunState::Failed, err);
    if (host_) {
        host_->report(err);
    }
}

void RunSessionController::toggleProcessFilter()
{
    const bool canScope = processLookupSupported() || config_.decryptEnabled;
    if (!isActive() || childPid_ <= 0 || !canScope) {
        if (host_ && !canScope) {
            host_->report(QStringLiteral("Process filtering is not supported on this platform"));
        }
        return;
    }
    processFilterActive_ = !processFilterActive_;
    updateDescendantPolling();
    emit processFilterChanged();
    filterRefreshTimer_.stop();
    applyEffectiveFilter();
    if (host_) {
        host_->report(processFilterActive_ ? QStringLiteral("Process filter enabled (PID %1)").arg(childPid_)
                                           : QStringLiteral("Process filter disabled (showing all traffic)"));
    }
}

void RunSessionController::onExternalFilterChanged(const QString &currentFilter)
{
    if (applyingInternalFilter_ || !isActive()) {
        return;
    }
    const QString trimmed = currentFilter.trimmed();
    const QString clause = currentProcessFilterClause();
    const bool stillScoped = !clause.isEmpty() && trimmed.startsWith(clause);
    if (processFilterActive_ != stillScoped) {
        processFilterActive_ = stillScoped;
        updateDescendantPolling();
        emit processFilterChanged();
    }
    if (!stillScoped) {
        config_.userDisplayFilter = trimmed;
    } else if (trimmed == clause) {
        config_.userDisplayFilter.clear();
    } else {
        const QString prefix = clause + QStringLiteral(" && (");
        if (trimmed.startsWith(prefix) && trimmed.endsWith(QLatin1Char(')'))) {
            config_.userDisplayFilter = trimmed.mid(prefix.size(), trimmed.size() - prefix.size() - 1).trimmed();
        }
    }
}

void RunSessionController::cleanup()
{
    filterRefreshTimer_.stop();
    descendantPollTimer_.stop();
    keylog_.cleanup();
    if (host_) {
        if (TlsStreamCorrelator *correlator = host_->tlsStreamCorrelator()) {
            correlator->setEnabled(false);
            correlator->reset();
        }
        if (AppContext *app = host_->appContext()) {
            app->restoreDefaultTlsKeylog();
        }
    }
    if (!childEnvironment_.isEmpty()) {
        childEnvironment_.clear();
        emit environmentChanged();
    }
}
