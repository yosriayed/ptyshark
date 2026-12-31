// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/traffic_telemetry.h"
#include "core/ptyshark_types.h"

#include <QVector>
#include <algorithm>
#include <chrono>
#include <cmath>

#include "file.h"
#include <epan/frame_data_sequence.h>

namespace
{

constexpr int kRateHistoryBins = 16;
constexpr int kSparklineSampleDivisor = 500;
constexpr auto kRateInterval = std::chrono::seconds(1);
constexpr double kMinElapsedSeconds = 0.05;

double nstimeDeltaSeconds(const nstime_t &ts, const nstime_t &origin)
{
    return static_cast<double>(ts.secs - origin.secs) + static_cast<double>(ts.nsecs - origin.nsecs) * 1e-9;
}

bool nstimeLess(const nstime_t &a, const nstime_t &b)
{
    if (a.secs != b.secs) {
        return a.secs < b.secs;
    }
    return a.nsecs < b.nsecs;
}

} // namespace

TrafficTelemetry::TrafficTelemetry(QObject *parent) : QObject(parent)
{
    rateTimer_.setInterval(kRateInterval);
    connect(&rateTimer_, &QTimer::timeout, this, &TrafficTelemetry::onRateTick);
}

void TrafficTelemetry::bindCapture(capture_file *capture)
{
    capture_ = capture;
    resetCapturedBytes();
}

QString TrafficTelemetry::formatBytes(qint64 bytes)
{
    if (bytes < 0) {
        return QStringLiteral("0 B");
    }
    return Ptyshark::formatByteSize(bytes);
}

QString TrafficTelemetry::totalBytesFormatted() const
{
    return formatBytes(totalBytes_);
}

void TrafficTelemetry::resetCapturedBytes()
{
    countedFrames_ = 0;
    if (totalBytes_ != 0) {
        totalBytes_ = 0;
        emit totalBytesChanged();
    }
}

void TrafficTelemetry::syncTotalBytes()
{
    qint64 next = 0;
    if (capture_ && capture_->count > 0) {
        if (capture_->provider.frames) {
            if (capture_->count < countedFrames_) {
                countedFrames_ = 0;
                totalBytes_ = 0;
            }
            next = totalBytes_;
            for (uint32_t f = countedFrames_ + 1; f <= capture_->count; ++f) {
                if (const frame_data *fdata = frame_data_sequence_find(capture_->provider.frames, f)) {
                    next += static_cast<qint64>(fdata->pkt_len);
                }
            }
            countedFrames_ = capture_->count;
        } else {
            countedFrames_ = capture_->count;
            next = static_cast<qint64>(capture_->cum_bytes);
        }
    } else {
        countedFrames_ = 0;
    }

    if (totalBytes_ != next) {
        totalBytes_ = next;
        emit totalBytesChanged();
    }
}

void TrafficTelemetry::startLiveSampling()
{
    resetRate(Ptyshark::HistoryReset::Clear);
    rateElapsed_.start();
    rateTimer_.start();
}

void TrafficTelemetry::resetRate(Ptyshark::HistoryReset mode)
{
    rateTimer_.stop();
    rateElapsed_.invalidate();
    pps_ = 0;
    bytesPerSec_ = 0;
    if (mode == Ptyshark::HistoryReset::Clear) {
        lastPacketCount_ = 0;
        lastBytesCount_ = 0;
        rateHistory_.clear();
    } else if (capture_) {
        syncTotalBytes();
        lastPacketCount_ = capture_->count;
        lastBytesCount_ = totalBytes_;
    }
    trafficRateFormatted_ = QStringLiteral("0 pps (0 B/s)");
    emit trafficRateChanged();
}

void TrafficTelemetry::onRateTick()
{
    if (!capture_) {
        return;
    }
    syncTotalBytes();
    const uint32_t curCount = capture_->count;
    const qint64 curBytes = totalBytes_;
    const qint64 deltaPackets = (curCount >= lastPacketCount_) ? static_cast<qint64>(curCount - lastPacketCount_) : 0LL;
    const qint64 deltaBytes = (std::max)(0LL, curBytes - lastBytesCount_);
    lastPacketCount_ = curCount;
    lastBytesCount_ = curBytes;

    const qint64 elapsedMs = rateElapsed_.isValid() ? rateElapsed_.restart() : 1000;
    const double elapsedSec = (std::max)(kMinElapsedSeconds, static_cast<double>(elapsedMs) / 1000.0);

    pps_ = static_cast<int>(std::llround(static_cast<double>(deltaPackets) / elapsedSec));
    bytesPerSec_ = static_cast<qint64>(std::llround(static_cast<double>(deltaBytes) / elapsedSec));

    rateHistory_.append(pps_);
    while (rateHistory_.size() > kRateHistoryBins) {
        rateHistory_.removeFirst();
    }

    trafficRateFormatted_ = QStringLiteral("%1 pps (%2/s)").arg(pps_).arg(formatBytes(bytesPerSec_));
    emit trafficRateChanged();
}

void TrafficTelemetry::updateFromDistribution()
{
    rateHistory_.assign(kRateHistoryBins, 0);

    if (capture_ && capture_->count > 0 && capture_->provider.wth) {
        const uint64_t total = capture_->count;
        const uint64_t step = (std::max<uint64_t>)(1u, total / static_cast<uint64_t>(kSparklineSampleDivisor));

        QVector<nstime_t> samples;
        samples.reserve(static_cast<qsizetype>((total / step) + 2));
        bool haveBounds = false;
        nstime_t minTs = {0, 0};
        nstime_t maxTs = {0, 0};

        for (uint64_t f = 1; f <= total; f += step) {
            if (const nstime_t *ts = cap_file_provider_get_frame_ts(&capture_->provider, static_cast<uint32_t>(f))) {
                samples.push_back(*ts);
                if (!haveBounds) {
                    minTs = *ts;
                    maxTs = *ts;
                    haveBounds = true;
                } else {
                    if (nstimeLess(*ts, minTs)) {
                        minTs = *ts;
                    }
                    if (nstimeLess(maxTs, *ts)) {
                        maxTs = *ts;
                    }
                }
            }
        }

        if (haveBounds) {
            const double span = nstimeDeltaSeconds(maxTs, minTs);
            if (span > 0.0) {
                for (const nstime_t &ts : samples) {
                    const double rel = nstimeDeltaSeconds(ts, minTs);
                    const int bin = std::clamp(static_cast<int>((rel / span) * static_cast<double>(kRateHistoryBins)),
                                               0, kRateHistoryBins - 1);
                    rateHistory_[bin]++;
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
