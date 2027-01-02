// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QVector>
#include <QtQml/qqmlregistration.h>

#include "core/ptyshark_types.h"
#include "services/tls_keylog_session.h"

class AppContext;
class InterfaceListModel;
class LiveCaptureController;
class TlsStreamCorrelator;

struct RunSessionConfig {
    Ptyshark::RunMode mode = Ptyshark::RunMode::None;
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QStringList interfaces;
    QString captureFilter;
    int maxPackets = 0;
    QString writeFile;
    QString userDisplayFilter;
    bool decryptEnabled = true;
    bool processFilterEnabled = true;
    bool embedSecretsDefault = false;
    bool autoStopOnExit = true;
    int drainMs = 400;
    bool skipLiveCapture = false;
};

class IRunSessionHost
{
public:
    virtual ~IRunSessionHost() = default;

    virtual AppContext *appContext() = 0;
    virtual LiveCaptureController *liveCapture() = 0;
    virtual InterfaceListModel *interfaces() = 0;
    virtual TlsStreamCorrelator *tlsStreamCorrelator() { return nullptr; }
    virtual bool isBusy() const { return false; }
    virtual bool applyDisplayFilter(const QString &filter) = 0;
    virtual QString displayFilter() const = 0;
    virtual void report(const QString &message) = 0;
    virtual void refreshTlsSecrets() = 0;
    virtual bool embedSecretsIntoFile(const QString &path) = 0;
};

class RunSessionController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("RunSessionController is owned by CaptureSession")
    Q_DISABLE_COPY_MOVE(RunSessionController)

    Q_PROPERTY(bool active READ isActive NOTIFY configChanged FINAL)
    Q_PROPERTY(Ptyshark::RunMode mode READ mode NOTIFY configChanged FINAL)
    Q_PROPERTY(bool isShell READ isShell NOTIFY configChanged FINAL)
    Q_PROPERTY(bool usesEmbeddedPane READ usesEmbeddedPane NOTIFY configChanged FINAL)
    Q_PROPERTY(bool ptyViewAvailable READ ptyViewAvailable CONSTANT FINAL)
    Q_PROPERTY(Ptyshark::RunState state READ state NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool running READ isRunning NOTIFY stateChanged FINAL)
    Q_PROPERTY(QString program READ program NOTIFY configChanged FINAL)
    Q_PROPERTY(QStringList arguments READ arguments NOTIFY configChanged FINAL)
    Q_PROPERTY(QString workingDirectory READ workingDirectory NOTIFY configChanged FINAL)
    Q_PROPERTY(QString commandDisplay READ commandDisplay NOTIFY configChanged FINAL)
    Q_PROPERTY(QVariantMap childEnvironment READ childEnvironment NOTIFY environmentChanged FINAL)
    Q_PROPERTY(qint64 childPid READ childPid NOTIFY childPidChanged FINAL)
    Q_PROPERTY(int exitCode READ exitCode NOTIFY exitCodeChanged FINAL)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged FINAL)
    Q_PROPERTY(bool decryptEnabled READ decryptEnabled NOTIFY configChanged FINAL)
    Q_PROPERTY(bool decryptActive READ decryptActive NOTIFY environmentChanged FINAL)
    Q_PROPERTY(int decryptedKeyCount READ decryptedKeyCount NOTIFY keysChanged FINAL)
    Q_PROPERTY(bool processLookupSupported READ processLookupSupported CONSTANT FINAL)
    Q_PROPERTY(bool processFilterEnabled READ processFilterEnabled NOTIFY configChanged FINAL)
    Q_PROPERTY(bool processFilterActive READ processFilterActive NOTIFY processFilterChanged FINAL)
    Q_PROPERTY(int matchedStreamCount READ matchedStreamCount NOTIFY processFilterChanged FINAL)
    Q_PROPERTY(bool embedSecretsDefault READ embedSecretsDefault NOTIFY configChanged FINAL)
    Q_PROPERTY(bool canRerun READ canRerun NOTIFY stateChanged FINAL)

public:
    explicit RunSessionController(QObject *parent = nullptr);
    ~RunSessionController() override;

    void bindHost(IRunSessionHost *host);
    void configure(const RunSessionConfig &config);
    const RunSessionConfig &config() const { return config_; }

    bool isActive() const { return config_.mode != Ptyshark::RunMode::None; }
    Ptyshark::RunMode mode() const { return config_.mode; }
    bool isShell() const { return config_.mode == Ptyshark::RunMode::Shell; }
    bool usesEmbeddedPane() const;
    bool ptyViewAvailable() const;
    Ptyshark::RunState state() const { return state_; }
    bool isRunning() const { return state_ == Ptyshark::RunState::Running; }
    QString program() const { return config_.program; }
    QStringList arguments() const { return config_.arguments; }
    QString workingDirectory() const { return config_.workingDirectory; }
    QString commandDisplay() const;
    QVariantMap childEnvironment() const { return childEnvironment_; }
    QProcessEnvironment buildChildProcessEnvironment() const;
    qint64 childPid() const { return childPid_; }
    int exitCode() const { return exitCode_; }
    QString errorMessage() const { return errorMessage_; }
    bool decryptEnabled() const { return config_.decryptEnabled; }
    bool decryptActive() const { return keylog_.isActive(); }
    int decryptedKeyCount() const { return keylog_.keyCount(); }
    QString keylogFilePath() const { return keylog_.filePath(); }
    bool processLookupSupported() const;
    bool processFilterEnabled() const { return config_.processFilterEnabled; }
    bool processFilterActive() const { return processFilterActive_; }
    int matchedStreamCount() const { return matchedTcpStreams_.size() + matchedUdpStreams_.size(); }
    bool embedSecretsDefault() const { return config_.embedSecretsDefault; }
    bool canRerun() const;

    Q_INVOKABLE bool beginRun();
    Q_INVOKABLE bool rerun();
    Q_INVOKABLE void toggleProcessFilter();
    Q_INVOKABLE void notifyChildStarted(qint64 pid);
    Q_INVOKABLE void notifyChildFinished(int exitCode);
    Q_INVOKABLE void notifyChildError(const QString &message);
    void onLivePacketsArrived();
    void onExternalFilterChanged(const QString &currentFilter);
    void cleanup();

    static QString buildProcessFilterClause(qint64 pid);
    static QString buildProcessFilterClause(const QVector<qint64> &parentPids, const QVector<quint32> &tcpStreams,
                                            const QVector<quint32> &udpStreams);
    static QString composeRunDisplayFilter(qint64 pid, bool processFilterActive, const QString &userFilter);
    static QString composeRunDisplayFilter(const QVector<qint64> &parentPids, const QVector<quint32> &tcpStreams,
                                           const QVector<quint32> &udpStreams, bool processFilterActive,
                                           const QString &userFilter);
    static QVector<qint64> collectDescendantParentPidsFromMap(qint64 rootPid,
                                                              const QHash<qint64, QVector<qint64>> &childrenByParent,
                                                              int maxCount = 64);
    static QVector<qint64> collectLiveDescendantParentPids(qint64 rootPid, int maxCount = 64);
    static QStringList resolveDefaultInterfaces(const QStringList &requested, InterfaceListModel *ifaces);

signals:
    void configChanged();
    void stateChanged();
    void environmentChanged();
    void childPidChanged();
    void exitCodeChanged();
    void keysChanged();
    void processFilterChanged();
    void launchChildRequested();
    void childExited(int exitCode);

private:
    static constexpr int kMaxTrackedParentPids = 64;

    void setState(Ptyshark::RunState next, const QString &error = QString());
    QString currentProcessFilterClause() const;
    void applyEffectiveFilter();
    void scheduleFilterRefresh();
    void flushPendingFilterRefresh();
    void syncCorrelatorStreams();
    void handleMatchedStreamsChanged();
    void refreshDescendantParentPids();
    void updateDescendantPolling();
    void handleCaptureUpdateStarted();
    void handleCaptureFailed(const QString &reason);
    void handleCaptureStateChanged();
    void finalizeExitedRun();

    IRunSessionHost *host_ = nullptr;
    RunSessionConfig config_;
    TlsKeylogSession keylog_;
    Ptyshark::RunState state_ = Ptyshark::RunState::Idle;
    QVariantMap childEnvironment_;
    qint64 childPid_ = -1;
    int exitCode_ = -1;
    QString errorMessage_;
    QVector<qint64> trackedParentPids_;
    QVector<quint32> matchedTcpStreams_;
    QVector<quint32> matchedUdpStreams_;
    QTimer filterRefreshTimer_;
    QTimer descendantPollTimer_;
    bool processFilterActive_ = false;
    bool applyingInternalFilter_ = false;
    bool captureSignalsConnected_ = false;
    bool correlatorConnected_ = false;
    bool dsbWriteAttempted_ = false;
};
