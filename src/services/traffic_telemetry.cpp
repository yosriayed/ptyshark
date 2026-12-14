// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/traffic_telemetry.h"

#include <algorithm>
#include <chrono>

#include "file.h"

namespace
{

constexpr int kRateHistoryBins = 16;
constexpr int kSparklineSampleDivisor = 500;
constexpr auto kRateInterval = std::chrono::seconds(1);

} // namespace

TrafficTelemetry::TrafficTelemetry(QObject *parent) : QObject(parent)
{
    rateTimer_.setInterval(kRateInterval);
    connect(&rateTimer_, &QTimer::timeout, this, &TrafficTelemetry::onRateTick);
}

QString TrafficTelemetry::formatBytes(qint64 bytes)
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

QString TrafficTelemetry::totalBytesFormatted() const
{
    return formatBytes(totalBytes_);
}

void TrafficTelemetry::syncTotalBytes()
{
    const qint64 next = capture_ ? capture_->cum_bytes : 0;
    if (totalBytes_ != next) {
        totalBytes_ = next;
        emit totalBytesChanged();
    }
}

void TrafficTelemetry::startLiveSampling()
{
    resetRate(true);
    rateTimer_.start();
}

void TrafficTelemetry::resetRate(bool clearHistory)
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

void TrafficTelemetry::onRateTick()
{
    if (!capture_) {
        return;
    }
    const int curCount = static_cast<int>(capture_->count);
    const qint64 curBytes = capture_->cum_bytes;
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
    syncTotalBytes();
    emit trafficRateChanged();
}

void TrafficTelemetry::updateFromDistribution()
{
    rateHistory_.assign(kRateHistoryBins, 0);

    if (capture_ && capture_->count > 0 && capture_->provider.wth) {
        const nstime_t *tsStart = cap_file_provider_get_frame_ts(&capture_->provider, 1);
        const nstime_t *tsEnd = cap_file_provider_get_frame_ts(&capture_->provider, capture_->count);
        if (tsStart && tsEnd) {
            const double startSec = tsStart->secs + tsStart->nsecs / 1e9;
            const double endSec = tsEnd->secs + tsEnd->nsecs / 1e9;
            const double span = endSec - startSec;
            if (span > 0.0) {
                const uint32_t total = capture_->count;
                const uint32_t step = (std::max)(1u, total / static_cast<uint32_t>(kSparklineSampleDivisor));
                for (uint32_t f = 1; f <= total; f += step) {
                    const nstime_t *ts = cap_file_provider_get_frame_ts(&capture_->provider, f);
                    if (ts) {
                        const double s = ts->secs + ts->nsecs / 1e9;
                        const int bin =
                            std::clamp(static_cast<int>((s - startSec) / span * static_cast<double>(kRateHistoryBins)),
                                       0, kRateHistoryBins - 1);
                        rateHistory_[bin]++;
                    }
                }
            } else {
                rateHistory_[0] = static_cast<int>(capture_->count);
            }
        } else {
            rateHistory_[0] = static_cast<int>(capture_->count);
        }
    }

    pps_ = 0;
    bytesPerSec_ = 0;
    syncTotalBytes();
    const uint32_t count = capture_ ? capture_->count : 0;
    trafficRateFormatted_ = QStringLiteral("%1 pkts (%2)").arg(count).arg(formatBytes(totalBytes_));
    emit trafficRateChanged();
}

void TrafficTelemetry::setLoadMs(qint64 ms)
{
    if (loadMs_ != ms) {
        loadMs_ = ms;
        emit timingsChanged();
    }
}

void TrafficTelemetry::setFilterMs(qint64 ms)
{
    if (filterMs_ != ms) {
        filterMs_ = ms;
        emit timingsChanged();
    }
}

void TrafficTelemetry::clearTimings()
{
    if (loadMs_ != 0 || filterMs_ != 0) {
        loadMs_ = 0;
        filterMs_ = 0;
        emit timingsChanged();
    }
}
