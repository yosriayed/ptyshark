// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "core/ptyshark_types.h"
#include "models/file_browser_model.h"
#include "models/interface_list_model.h"
#include "runtime/wireshark_runtime.h"
#include "services/settings_store.h"

class CaptureSession;
Q_MOC_INCLUDE("core/capture_session.h")

class AppContext : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AppContext is instantiated by C++")
    Q_DISABLE_COPY_MOVE(AppContext)

    Q_PROPERTY(SettingsStore *settings READ settings CONSTANT FINAL)
    Q_PROPERTY(InterfaceListModel *interfaces READ interfaces CONSTANT FINAL)
    Q_PROPERTY(FileBrowserModel *fileBrowser READ fileBrowser CONSTANT FINAL)
    Q_PROPERTY(CaptureSession *activeSession READ activeSession NOTIFY activeSessionChanged FINAL)
    Q_PROPERTY(QString logPath READ logPath WRITE setLogPath NOTIFY logPathChanged FINAL)
    Q_PROPERTY(bool noMouse READ noMouse WRITE setNoMouse NOTIFY noMouseChanged FINAL)
    Q_PROPERTY(bool openPickerOnStartup READ openPickerOnStartup WRITE setOpenPickerOnStartup NOTIFY
                   openPickerOnStartupChanged FINAL)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT FINAL)
    Q_PROPERTY(QString wiresharkVersion READ wiresharkVersion CONSTANT FINAL)
    Q_PROPERTY(QString wiresharkVcsVersion READ wiresharkVcsVersion CONSTANT FINAL)
    Q_PROPERTY(QString versionSummary READ versionSummary CONSTANT FINAL)
    Q_PROPERTY(bool ptyViewAvailable READ ptyViewAvailable CONSTANT FINAL)
    Q_PROPERTY(QString activeTlsKeylogPath READ activeTlsKeylogPath NOTIFY activeTlsKeylogPathChanged FINAL)

public:
    explicit AppContext(QObject *parent = nullptr);
    ~AppContext() override;

    bool initialize(const char *executable,
                    Ptyshark::InterfaceDiscovery discovery = Ptyshark::InterfaceDiscovery::Enabled,
                    Ptyshark::ColorFilters colorFilters = Ptyshark::ColorFilters::Enabled);
    bool isInitialized() const { return runtime_.isInitialized(); }
    QString lastError() const { return lastError_; }

    SettingsStore *settings() { return &settings_; }
    const SettingsStore *settings() const { return &settings_; }
    InterfaceListModel *interfaces() { return &interfaces_; }
    const InterfaceListModel *interfaces() const { return &interfaces_; }
    FileBrowserModel *fileBrowser() { return &fileBrowser_; }
    const FileBrowserModel *fileBrowser() const { return &fileBrowser_; }

    CaptureSession *activeSession() const;
    void setActiveSession(CaptureSession *session);

    QString logPath() const { return logPath_; }
    void setLogPath(const QString &path);

    bool noMouse() const { return noMouse_; }
    void setNoMouse(bool value);

    bool openPickerOnStartup() const { return openPickerOnStartup_; }
    void setOpenPickerOnStartup(bool value);

    bool ptyViewAvailable() const;
    QString activeTlsKeylogPath() const { return activeTlsKeylogPath_; }
    bool applySessionTlsKeylog(const QString &path, QString &errorOut);
    void restoreDefaultTlsKeylog();

    QString appVersion() const;
    QString wiresharkVersion() const;
    QString wiresharkVcsVersion() const;
    QString versionSummary() const;

signals:
    void activeSessionChanged();
    void logPathChanged();
    void noMouseChanged();
    void openPickerOnStartupChanged();
    void activeTlsKeylogPathChanged();

private:
    void forwardNotice(const QString &message);

    // Destruction runs in reverse order: runtime_ is torn down LAST, after
    // settings_ flush, activeSession_ detach, and interfaces_ worker shutdown.
    WiresharkRuntime runtime_;
    SettingsStore settings_;
    InterfaceListModel interfaces_;
    FileBrowserModel fileBrowser_;

    QPointer<CaptureSession> activeSession_;
    QString logPath_;
    QString lastError_;
    QString activeTlsKeylogPath_;
    bool noMouse_ = false;
    bool openPickerOnStartup_ = false;
};
