// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/app_context.h"
#include "app/version_info.h"
#include "core/capture_session.h"
#include "runtime/terminal_callbacks.h"

AppContext::AppContext(QObject *parent) : QObject(parent)
{
    connect(&interfaces_, &InterfaceListModel::reportMessage, this, &AppContext::forwardNotice);
    connect(&settings_, &SettingsStore::warningReported, this, &AppContext::forwardNotice);
}

AppContext::~AppContext()
{
    setActiveSession(nullptr);
    settings_.flush();
    interfaces_.shutdown();
}

bool AppContext::initialize(const char *executable, Ptyshark::InterfaceDiscovery discovery,
                            Ptyshark::ColorFilters colorFilters)
{
    if (runtime_.isInitialized()) {
        return true;
    }

    lastError_.clear();
    QString initError;
    const bool enableColorFilters = (colorFilters == Ptyshark::ColorFilters::Enabled);
    if (!runtime_.initialize(
            executable, initError, [this](const QString &warning) { forwardNotice(warning); }, enableColorFilters)) {
        lastError_ = initError;
        forwardNotice(initError);
        return false;
    }

    settings_.setPersistenceReady(true);
    settings_.load();

    if (discovery == Ptyshark::InterfaceDiscovery::Enabled) {
        interfaces_.refresh();
    }
    interfaces_.startStatsIfNeeded();
    return true;
}

CaptureSession *AppContext::activeSession() const
{
    return activeSession_.data();
}

void AppContext::setActiveSession(CaptureSession *session)
{
    if (activeSession_.data() == session) {
        return;
    }
    activeSession_ = session;
    setTerminalCallbackSink(activeSession_ ? activeSession_->terminalSink() : nullptr);
    if (activeSession_ && !settings_.lastWarning().isEmpty() && activeSession_->status().isEmpty()) {
        activeSession_->report(settings_.lastWarning());
    }
    emit activeSessionChanged();
}

void AppContext::setLogPath(const QString &path)
{
    if (logPath_ != path) {
        logPath_ = path;
        emit logPathChanged();
    }
}

void AppContext::setNoMouse(bool value)
{
    if (noMouse_ != value) {
        noMouse_ = value;
        emit noMouseChanged();
    }
}

void AppContext::setOpenPickerOnStartup(bool value)
{
    if (openPickerOnStartup_ != value) {
        openPickerOnStartup_ = value;
        emit openPickerOnStartupChanged();
    }
}

bool AppContext::ptyViewAvailable() const
{
#ifdef PTYSHARK_HAS_PTYVIEW
    return true;
#else
    return false;
#endif
}

bool AppContext::applySessionTlsKeylog(const QString &path, QString &errorOut)
{
    if (!runtime_.applyTlsKeylogFile(path, errorOut)) {
        return false;
    }
    if (activeTlsKeylogPath_ != path) {
        activeTlsKeylogPath_ = path;
        emit activeTlsKeylogPathChanged();
    }
    return true;
}

void AppContext::restoreDefaultTlsKeylog()
{
    runtime_.restoreDefaultTlsKeylog();
    if (!activeTlsKeylogPath_.isEmpty()) {
        activeTlsKeylogPath_.clear();
        emit activeTlsKeylogPathChanged();
    }
}

QString AppContext::appVersion() const
{
    return PtysharkApp::appDisplayVersion();
}

QString AppContext::wiresharkVersion() const
{
    return PtysharkApp::wiresharkVersion();
}

QString AppContext::wiresharkVcsVersion() const
{
    return PtysharkApp::wiresharkVcsVersion();
}

QString AppContext::versionSummary() const
{
    return PtysharkApp::versionSummary();
}

void AppContext::forwardNotice(const QString &message)
{
    if (message.isEmpty()) {
        return;
    }
    if (activeSession_) {
        activeSession_->report(message);
    }
}
