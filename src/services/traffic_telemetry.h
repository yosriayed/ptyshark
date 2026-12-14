// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <epan/cfile.h>

class TrafficTelemetry : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("TrafficTelemetry is owned by CaptureController")
    Q_DISABLE_COPY_MOVE(TrafficTelemetry)

    Q_PROPERTY(QList<int> rateHistory READ rateHistory NOTIFY trafficRateChanged FINAL)
    Q_PROPERTY(QString trafficRateFormatted READ trafficRateFormatted NOTIFY trafficRateChanged FINAL)
    Q_PROPERTY(QString totalBytesFormatted READ totalBytesFormatted NOTIFY totalBytesChanged FINAL)
    Q_PROPERTY(qint64 loadMs READ loadMs NOTIFY timingsChanged FINAL)
    Q_PROPERTY(qint64 filterMs READ filterMs NOTIFY timingsChanged FINAL)

public:
    explicit TrafficTelemetry(QObject *parent = nullptr);
    ~TrafficTelemetry() override = default;

    QList<int> rateHistory() const { return rateHistory_; }
    QString trafficRateFormatted() const { return trafficRateFormatted_; }
    QString totalBytesFormatted() const;
    qint64 loadMs() const { return loadMs_; }
    qint64 filterMs() const { return filterMs_; }

    static QString formatBytes(qint64 bytes);

    void bindCapture(capture_file *capture) { capture_ = capture; }
    void startLiveSampling();
    void resetRate(bool clearHistory);
    void updateFromDistribution();
    void syncTotalBytes();
    void setLoadMs(qint64 ms);
    void setFilterMs(qint64 ms);
    void clearTimings();

signals:
    void trafficRateChanged();
    void totalBytesChanged();
    void timingsChanged();

private:
    void onRateTick();

    capture_file *capture_ = nullptr;
    QTimer rateTimer_;
    int pps_ = 0;
    qint64 bytesPerSec_ = 0;
    QString trafficRateFormatted_ = QStringLiteral("0 pps (0 B/s)");
    QList<int> rateHistory_;
    int lastPacketCount_ = 0;
    qint64 lastBytesCount_ = 0;
    qint64 totalBytes_ = 0;
    qint64 loadMs_ = 0;
    qint64 filterMs_ = 0;
};
