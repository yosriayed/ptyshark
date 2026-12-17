// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include <cstdint>
#include <functional>

#include <capture/capture_session.h>
#include <ui/capture.h>
#include <ui/capture_opts.h>

class InterfaceListModel;
class TrafficTelemetry;

struct LiveCaptureHost {
    capture_file *capture = nullptr;
    InterfaceListModel *interfaces = nullptr;
    TrafficTelemetry *telemetry = nullptr;

    std::function<bool()> isInitialized;
    std::function<bool()> isBusy;
    std::function<void(bool)> setBusy;
    std::function<quint64()> reportSerial;
    std::function<void(const QString &)> report;
    std::function<void()> closeCapture;
    std::function<void(const QString &)> openCapture;
    std::function<void(const QString &)> setFilename;
    std::function<QString()> filename;
    std::function<QString()> displayFilter;
    std::function<bool(const QString &)> applyDisplayFilter;
    std::function<void()> onLivePacketsArrived;
    std::function<void()> onCaptureFinished;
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

public:
    explicit LiveCaptureController(QObject *parent = nullptr);
    ~LiveCaptureController() override;

    void bindHost(LiveCaptureHost host);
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

    void clearInterfaceState();
    void queueClose();
    void queueOpen(const QString &path);
    void notifyNotBusy();
    void resetAfterClose();

    Q_INVOKABLE bool startCapture(const QString &iface = QString(), const QString &cfilter = QString(),
                                  int maxPackets = 0, const QString &writeFile = QString());
    Q_INVOKABLE void stopCapture();
    Q_INVOKABLE void stopForGuardedAction(const QString &actionId);
    Q_INVOKABLE void toggleCapture();
    Q_INVOKABLE void restartCapture();

signals:
    void capturingChanged();
    void captureInterfaceChanged();
    void writeFileChanged();
    void guardedStopFinished(const QString &actionId);

private:
    enum class PendingAction : uint8_t {
        None = 0,
        Close = 1,
        Open = 2,
        StartCapture = 3,
        GuardedCallback = 4,
    };

    static void captureSessionCallback(int event, capture_session *cap_session, void *user_data);
    void onCaptureSessionEvent(int event, capture_session *session);
    void executePendingAction();

    LiveCaptureHost host_;
    capture_options capture_opts_ = {};
    capture_session cap_session_ = {};
    info_data_t info_data_ = {};
    bool sessionInitialized_ = false;

    bool capturing_ = false;
    bool captureStopped_ = false;
    bool captureStopping_ = false;
    PendingAction pendingAction_ = PendingAction::None;
    QString pendingPath_;
    QString pendingIface_;
    QString pendingCfilter_;
    int pendingMaxPackets_ = 0;
    QString pendingWriteFile_;
    QString pendingGuardedAction_;

    QString captureInterface_;
    QString captureFilter_;
    int maxPackets_ = 0;
    QString writeFile_;
    quint64 captureStatusSerial_ = 0;
};
