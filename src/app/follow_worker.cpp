// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/follow_worker.h"
#include "runtime/terminal_callbacks.h"
#include "services/follow_stream_service.h"

#include <QByteArray>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonValue>
#include <QScopeGuard>
#include <QString>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "file.h"
#include <epan/column.h>
#include <epan/epan.h>
#include <epan/prefs.h>
#include <wiretap/wtap.h>
#include <wsutil/file_util.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace
{

bool extractExactInt64(const QJsonObject &obj, const QLatin1StringView key, qint64 &out)
{
    const QJsonValue val = obj.value(key);
    if (!val.isDouble()) {
        return false;
    }
    const double d = val.toDouble();
    if (!std::isfinite(d) || std::trunc(d) != d) {
        return false;
    }
    if (d < -9007199254740991.0 || d > 9007199254740991.0) {
        return false;
    }
    out = val.toInteger();
    return true;
}

void workerCaptureCallback(int, void *, void *) {}

class WorkerTerminalSink final : public TerminalCallbackSink
{
public:
    explicit WorkerTerminalSink(const capture_file *cf) : cf_(cf) {}

    void onTerminalReport(const QString &message) override { status_ = message; }
    QString terminalStatus() const override { return status_; }
    unsigned terminalPacketCount() const override { return cf_ ? cf_->count : 0; }
    void onTerminalPacketListClear() override {}
    void onTerminalPacketListThawed() override {}
    bool onTerminalSelectFrame(struct _frame_data *) override { return false; }
    bool onTerminalSelectFieldInfo(struct field_info *) override { return false; }

    void clearStatus() { status_.clear(); }
    const QString &status() const { return status_; }

private:
    const capture_file *cf_ = nullptr;
    QString status_;
};

} // namespace

namespace PtysharkApp
{

// A separate process owns all dissection state without instantiating UI models
// (notably PacketListModel, keeping packet_list_append() a no-op so no unused
// PacketListRecord rows are allocated). Uses cf_open() + incremental
// cf_continue_tail() so cold opens tap in one pass and live updates read only
// newly appended frames.
int runFollowWorker(const QJsonObject &source)
{
    qint64 initialFrames = 0;
    const QString sourcePath = source.value(QStringLiteral("path")).toString();
    if (!extractExactInt64(source, QLatin1StringView("frames"), initialFrames) || initialFrames <= 0 ||
        initialFrames > UINT32_MAX || sourcePath.isEmpty()) {
        std::fprintf(stderr, "Invalid stream source\n");
        return 2;
    }

    capture_file cf = {};
    cap_file_init(&cf);
    build_column_format_array(&cf.cinfo, prefs.num_cols, true);
    cf_callback_add(workerCaptureCallback, nullptr);

    WorkerTerminalSink sink(&cf);
    setTerminalCallbackSink(&sink);

    FollowStreamService service;
    QObject::connect(&service, &FollowStreamService::reportMessage,
                     [&sink](const QString &msg) { sink.onTerminalReport(msg); });

    wtap_rec tailRec = {};
    wtap_rec_init(&tailRec, DEFAULT_INIT_BUFFER_SIZE_2048);

    const auto cleanupWorker = qScopeGuard([&] {
        wtap_rec_cleanup(&tailRec);
        if (cf.state == FILE_READ_IN_PROGRESS) {
            if (cf.provider.wth) {
                wtap_sequential_close(cf.provider.wth);
            }
            postseq_cleanup_all_protocols();
            cf.state = FILE_READ_DONE;
        }
        service.clearFollowStreamCache();
        if (cf.state != FILE_CLOSED) {
            cf_close(&cf);
        }
        cf_callback_remove(workerCaptureCallback, nullptr);
        g_free(cf.sfilter);
        cf.sfilter = nullptr;
        g_free(cf.source);
        cf.source = nullptr;
        col_cleanup(&cf.cinfo);
        setTerminalCallbackSink(nullptr);
    });

    int openErr = 0;
    const QByteArray encodedPath = sourcePath.toUtf8();
    if (cf_open(&cf, encodedPath.constData(), WTAP_TYPE_AUTO, false, &openErr) != CF_OK) {
        const QString errMsg = sink.status().isEmpty() ? QString::fromUtf8(wtap_strerror(openErr)) : sink.status();
        std::fprintf(stderr, "%s\n", qPrintable(errMsg));
        return 2;
    }
    service.setIncrementalTailTap(true);

    auto tailToFrames = [&](qint64 targetFrames) -> bool {
        if (targetFrames <= static_cast<qint64>(cf.count)) {
            return true;
        }
        if (!QFileInfo::exists(sourcePath)) {
            sink.onTerminalReport(QStringLiteral("Capture file no longer exists"));
            return false;
        }
        while (static_cast<qint64>(cf.count) < targetFrames) {
            const uint32_t before = cf.count;
            const qint64 remaining = targetFrames - static_cast<qint64>(before);
            const int chunk = static_cast<int>((std::min<qint64>)(remaining, (std::numeric_limits<int>::max)()));
            int readErr = 0;
            const cf_read_status_t st = cf_continue_tail(&cf, chunk, &tailRec, &readErr, nullptr, nullptr);
            if (st != CF_READ_OK || readErr != 0) {
                if (readErr != 0 && sink.status().isEmpty()) {
                    sink.onTerminalReport(QString::fromUtf8(wtap_strerror(readErr)));
                }
                break;
            }
            if (cf.count <= before) {
                break;
            }
        }
        return static_cast<qint64>(cf.count) >= targetFrames;
    };

    bool initialTailDone = false;

    const int stdinFd = ws_fileno(stdin);
    if (stdinFd < 0) {
        std::fprintf(stderr, "Invalid stdin descriptor\n");
        return 2;
    }
#ifdef _WIN32
    _setmode(stdinFd, _O_BINARY);
    const int stdoutFd = ws_fileno(stdout);
    if (stdoutFd >= 0) {
        _setmode(stdoutFd, _O_BINARY);
    }
#endif

    constexpr qsizetype kMaxRequestBytes = 4096;
    QByteArray input;
    char buffer[4096];
    for (;;) {
        const ws_file_ssize_t count = ws_read(stdinFd, buffer, static_cast<ws_file_size_t>(sizeof(buffer)));
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            std::fprintf(stderr, "Failed to read stream request: %s\n", std::strerror(errno));
            return 2;
        }
        if (count == 0) {
            if (!initialTailDone && !tailToFrames(initialFrames)) {
                const QString errMsg =
                    sink.status().isEmpty() ? QStringLiteral("Unable to read capture frames") : sink.status();
                std::fprintf(stderr, "%s\n", qPrintable(errMsg));
                return 2;
            }
            return 0;
        }
        input.append(buffer, count);
        for (;;) {
            const qsizetype newline = input.indexOf('\n');
            if (newline < 0) {
                if (input.size() > kMaxRequestBytes) {
                    std::fprintf(stderr, "Stream request exceeds maximum size\n");
                    return 2;
                }
                break;
            }
            if (newline > kMaxRequestBytes) {
                std::fprintf(stderr, "Stream request exceeds maximum size\n");
                return 2;
            }
            const QByteArray line = input.left(newline);
            input.remove(0, newline + 1);
            const auto doc = QJsonDocument::fromJson(line);
            if (!doc.isObject()) {
                std::fprintf(stderr, "Invalid JSON stream request\n");
                return 2;
            }
            const auto command = doc.object();
            qint64 requestId = 0;
            qint64 stream = -1;
            qint64 direction = -1;
            qint64 format = -1;
            const QString proto = command.value(QStringLiteral("proto")).toString();
            if (!extractExactInt64(command, QLatin1StringView("request"), requestId) || requestId <= 0 ||
                !extractExactInt64(command, QLatin1StringView("stream"), stream) || stream < 0 ||
                stream > (std::numeric_limits<int>::max)() ||
                !extractExactInt64(command, QLatin1StringView("direction"), direction) || direction < 0 ||
                direction > 2 || !extractExactInt64(command, QLatin1StringView("format"), format) || format < 0 ||
                format > 1 || proto.isEmpty()) {
                std::fprintf(stderr, "Invalid stream request parameters\n");
                return 2;
            }
            qint64 targetFrames = 0;
            if (command.contains(QStringLiteral("frames"))) {
                if (!extractExactInt64(command, QLatin1StringView("frames"), targetFrames) || targetFrames < 0 ||
                    targetFrames > UINT32_MAX) {
                    std::fprintf(stderr, "Invalid frames parameter in stream request\n");
                    return 2;
                }
            }
            qint64 maxLines = FollowStreamService::kDefaultPreviewLines;
            if (command.contains(QStringLiteral("maxLines"))) {
                if (!extractExactInt64(command, QLatin1StringView("maxLines"), maxLines) || maxLines <= 0 ||
                    maxLines > FollowStreamService::kMaxPreviewLinesCap) {
                    std::fprintf(stderr, "Invalid maxLines parameter in stream request\n");
                    return 2;
                }
            }
            const QString action = command.value(QStringLiteral("action")).toString();
            const bool isExport = (action == QLatin1String("export"));
            if (!action.isEmpty() && !isExport) {
                std::fprintf(stderr, "Unknown stream request action\n");
                return 2;
            }
            QString savePath;
            bool allowOverwrite = false;
            if (isExport) {
                savePath = command.value(QStringLiteral("savePath")).toString();
                allowOverwrite = command.value(QStringLiteral("allowOverwrite")).toBool(false);
                if (savePath.isEmpty()) {
                    std::fprintf(stderr, "Missing savePath parameter in export request\n");
                    return 2;
                }
            }

            QJsonObject dataObj;
            bool tailFailed = false;
            const qint64 effectiveTarget = !initialTailDone ? (std::max)(initialFrames, targetFrames) : targetFrames;
            if (!initialTailDone) {
                sink.clearStatus();
                // Register the initial stream tap before the first cf_continue_tail() so
                // cold opens populate follow_info_ in a single read pass (clamped streams
                // fall back to cf_retap_packets() automatically in ensureStreamTapped()).
                service.prepareInitialTailTap(proto, static_cast<unsigned>(stream));
                if (!tailToFrames(effectiveTarget)) {
                    service.clearFollowStreamCache();
                    tailFailed = true;
                    const QString errText =
                        sink.status().isEmpty() ? QStringLiteral("Unable to read capture frames") : sink.status();
                    if (isExport) {
                        FollowExportResult err;
                        err.ok = false;
                        err.exists = false;
                        err.error = errText;
                        dataObj = err.toJson();
                    } else {
                        FollowStreamPayload err;
                        err.valid = false;
                        err.error = errText;
                        err.streamId = static_cast<int>(stream);
                        dataObj = err.toJson();
                    }
                } else {
                    initialTailDone = true;
                }
            } else if (effectiveTarget > static_cast<qint64>(cf.count)) {
                sink.clearStatus();
                service.invalidateFormattedCache();
                if (!tailToFrames(effectiveTarget)) {
                    tailFailed = true;
                    const QString errText =
                        sink.status().isEmpty() ? QStringLiteral("Unable to reload capture frames") : sink.status();
                    if (isExport) {
                        FollowExportResult err;
                        err.ok = false;
                        err.exists = false;
                        err.error = errText;
                        dataObj = err.toJson();
                    } else {
                        FollowStreamPayload err;
                        err.valid = false;
                        err.error = errText;
                        err.streamId = static_cast<int>(stream);
                        dataObj = err.toJson();
                    }
                }
            }
            if (!tailFailed) {
                FollowStreamRequest req;
                req.capture = &cf;
                req.selectedRow = -1;
                req.rowCount = 0;
                req.busy = false;
                req.initialized = true;
                req.streamIndex = static_cast<int>(stream);
                req.direction = static_cast<Ptyshark::FollowDirection>(direction);
                req.format = static_cast<Ptyshark::FollowFormat>(format);
                req.protocol = proto;
                req.maxLines = static_cast<int>(maxLines);
                if (isExport) {
                    dataObj = service.exportFollowStream(req, savePath, allowOverwrite).toJson();
                } else {
                    dataObj = service.followStreamData(req).toJson();
                }
            }
            QJsonObject replyObj{
                {QStringLiteral("request"), requestId},
                {QStringLiteral("data"), dataObj},
            };
            if (isExport) {
                replyObj[QStringLiteral("action")] = QStringLiteral("export");
            }
            const QByteArray response = QJsonDocument(replyObj).toJson(QJsonDocument::Compact) + '\n';
            if (std::fwrite(response.constData(), 1, static_cast<size_t>(response.size()), stdout) !=
                    static_cast<size_t>(response.size()) ||
                std::fflush(stdout)) {
                return 2;
            }
        }
    }
}

} // namespace PtysharkApp
