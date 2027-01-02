// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <cstdint>
#include <variant>

#include <capture/capture_session.h>
#include <ui/capture.h>
#include <ui/capture_opts.h>

struct LiveCaptureStartOptions {
    QStringList interfaces;
    QString captureFilter;
    int maxPackets = 0;
    QString writeFile;
    bool recordProcessInfo = false;
};

class InterfaceListModel;
class TrafficTelemetry;

class ILiveCaptureHost
{
public:
    virtual ~ILiveCaptureHost() = default;

    virtual capture_file *captureFile() = 0;
    virtual InterfaceListModel *interfaces() = 0;
    virtual TrafficTelemetry *telemetry() = 0;
    virtual bool isInitialized() const = 0;
    virtual bool isBusy() const = 0;
    virtual void setBusy(bool busy) = 0;
    virtual quint64 reportSerial() const = 0;
    virtual void report(const QString &message) = 0;
    virtual void closeCapture() = 0;
    virtual void openCapture(const QString &path) = 0;
    virtual void setFilename(const QString &name) = 0;
    virtual QString displayFilter() const = 0;
    virtual bool applyDisplayFilter(const QString &filter) = 0;
    virtual void onLivePacketsArrived() = 0;
    virtual void onCaptureFinished() = 0;
};

class LiveCaptureController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("LiveCaptureController is owned by CaptureSession")
    Q_DISABLE_COPY_MOVE(LiveCaptureController)

    Q_PROPERTY(bool capturing READ isCapturing NOTIFY capturingChanged FINAL)
    Q_PROPERTY(bool stopping READ isStopping NOTIFY capturingChanged FINAL)
    Q_PROPERTY(bool captureStopped READ isCaptureStopped NOTIFY capturingChanged FINAL)
    Q_PROPERTY(QString captureInterface READ captureInterface NOTIFY captureInterfaceChanged FINAL)
    Q_PROPERTY(QString writeFile READ writeFile NOTIFY writeFileChanged FINAL)
    Q_PROPERTY(bool hasWriteFile READ hasWriteFile NOTIFY writeFileChanged FINAL)
    Q_PROPERTY(bool recordingProcessInfo READ isRecordingProcessInfo NOTIFY capturingChanged FINAL)

public:
    explicit LiveCaptureController(QObject *parent = nullptr);
    ~LiveCaptureController() override;

    void bindHost(ILiveCaptureHost *host);
    void initializeSession();
    void cleanupSession();
    void teardown();

    bool isCapturing() const { return capturing_; }
    bool isStopping() const { return captureStopping_; }
    bool isCaptureStopped() const { return captureStopped_; }
    bool isActiveOrStopping() const { return capturing_ || captureStopping_; }
    QString captureInterface() const { return captureInterface_; }
    QString writeFile() const { return writeFile_; }
    bool hasWriteFile() const { return !writeFile_.isEmpty(); }
    bool isRecordingProcessInfo() const { return recordProcessInfo_; }

    void clearInterfaceState();
    void queueClose();
    void queueOpen(const QString &path);
    void notifyNotBusy();
    void resetAfterClose();

    bool startCaptureWithOptions(const LiveCaptureStartOptions &options);
    Q_INVOKABLE bool startCapture(const QString &iface = QString(), const QString &cfilter = QString(),
                                  int maxPackets = 0, const QString &writeFile = QString());
    Q_INVOKABLE void stopCapture();
    void stopCaptureAfterDrain(int drainMs = 400);
    void cancelPendingDrain();
    Q_INVOKABLE void stopForGuardedAction(const QString &actionId);
    Q_INVOKABLE void toggleCapture();
    Q_INVOKABLE void restartCapture();

signals:
    void capturingChanged();
    void captureInterfaceChanged();
    void writeFileChanged();
    void captureStarted();
    void captureUpdateStarted();
    void captureFailed(const QString &reason);
    void interfacePickerRequested();
    void guardedStopFinished(const QString &actionId);
    void guardedStopCancelled(const QString &actionId);

private:
    struct PendingClose {
        // Tag state for closing the active capture after dumpcap stops.
    };
    struct PendingOpen {
        QString path;
    };
    struct PendingStart {
        LiveCaptureStartOptions options;
    };
    struct PendingGuarded {
        QString actionId;
    };

    using PendingAction = std::variant<std::monostate, PendingClose, PendingOpen, PendingStart, PendingGuarded>;

    static void captureSessionCallback(int event, capture_session *cap_session, void *user_data);
    void onCaptureSessionEvent(int event, capture_session *session);
    void setPendingAction(PendingAction next);
    void executePendingAction();

    ILiveCaptureHost *host_ = nullptr;
    capture_options capture_opts_ = {};
    capture_session cap_session_ = {};
    info_data_t info_data_ = {};
    bool sessionInitialized_ = false;

    bool capturing_ = false;
    bool captureStopped_ = false;
    bool captureStopping_ = false;
    bool userStopped_ = false;
    PendingAction pendingAction_;

    QString captureInterface_;
    QStringList captureInterfaces_;
    QString captureFilter_;
    int maxPackets_ = 0;
    QString writeFile_;
    bool recordProcessInfo_ = false;
    QTimer drainStopTimer_;
    quint64 captureStatusSerial_ = 0;
};
