// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "app/follow_worker.h"
#include "core/capture_session.h"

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
#include <epan/epan.h>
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

} // namespace

namespace PtysharkApp
{

// A separate process owns all dissection state. The TUI only exchanges bounded
// previews with it; stdin closing (or cancellation by the parent) ends its life.
// Uses cf_open() + incremental cf_continue_tail() so live-capture updates read
// only newly appended frames instead of reopening the entire file.
int runFollowWorker(CaptureSession &session, const QJsonObject &source)
{
    qint64 initialFrames = 0;
    const QString sourcePath = source.value(QStringLiteral("path")).toString();
    if (!extractExactInt64(source, QLatin1StringView("frames"), initialFrames) || initialFrames <= 0 ||
        initialFrames > UINT32_MAX || sourcePath.isEmpty()) {
        std::fprintf(stderr, "Invalid stream source\n");
        return 2;
    }

    capture_file *cf = session.capture();
    int openErr = 0;
    const QByteArray encodedPath = sourcePath.toUtf8();
    if (cf_open(cf, encodedPath.constData(), WTAP_TYPE_AUTO, false, &openErr) != CF_OK) {
        const QString errMsg =
            session.status().isEmpty() ? QString::fromUtf8(wtap_strerror(openErr)) : session.status();
        std::fprintf(stderr, "%s\n", qPrintable(errMsg));
        return 2;
    }
    session.followStream()->setIncrementalTailTap(true);

    wtap_rec tailRec = {};
    wtap_rec_init(&tailRec, DEFAULT_INIT_BUFFER_SIZE_2048);

    const auto finalizeTail = qScopeGuard([&] {
        wtap_rec_cleanup(&tailRec);
        if (cf->state == FILE_READ_IN_PROGRESS) {
            if (cf->provider.wth) {
                wtap_sequential_close(cf->provider.wth);
            }
            postseq_cleanup_all_protocols();
            cf->state = FILE_READ_DONE;
        }
    });

    auto tailToFrames = [&](qint64 targetFrames) -> bool {
        if (targetFrames <= static_cast<qint64>(cf->count)) {
            return true;
        }
        if (!QFileInfo::exists(sourcePath)) {
            session.report(QStringLiteral("Capture file no longer exists"));
            return false;
        }
        while (static_cast<qint64>(cf->count) < targetFrames) {
            const uint32_t before = cf->count;
            const qint64 remaining = targetFrames - static_cast<qint64>(before);
            const int chunk = static_cast<int>((std::min<qint64>)(remaining, (std::numeric_limits<int>::max)()));
            int readErr = 0;
            const cf_read_status_t st = cf_continue_tail(cf, chunk, &tailRec, &readErr, nullptr, nullptr);
            if (st != CF_READ_OK || readErr != 0) {
                if (readErr != 0 && session.status().isEmpty()) {
                    session.report(QString::fromUtf8(wtap_strerror(readErr)));
                }
                break;
            }
            if (cf->count <= before) {
                break;
            }
        }
        session.packetProxy().flushVisibleRows();
        return static_cast<qint64>(cf->count) >= targetFrames;
    };

    if (!tailToFrames(initialFrames)) {
        const QString errMsg =
            session.status().isEmpty() ? QStringLiteral("Unable to read capture frames") : session.status();
        std::fprintf(stderr, "%s\n", qPrintable(errMsg));
        return 2;
    }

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
            if (targetFrames > static_cast<qint64>(cf->count)) {
                session.report(QString());
                session.followStream()->invalidateFormattedCache();
                if (!tailToFrames(targetFrames)) {
                    tailFailed = true;
                    const QString errText = session.status().isEmpty()
                                                ? QStringLiteral("Unable to reload capture frames")
                                                : session.status();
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
                if (isExport) {
                    dataObj = session
                                  .exportFollowStream(savePath, allowOverwrite, static_cast<int>(stream),
                                                      static_cast<Ptyshark::FollowDirection>(direction),
                                                      static_cast<Ptyshark::FollowFormat>(format), proto)
                                  .toJson();
                } else {
                    dataObj = session
                                  .followStreamData(
                                      static_cast<int>(stream), static_cast<Ptyshark::FollowDirection>(direction),
                                      static_cast<Ptyshark::FollowFormat>(format), proto, static_cast<int>(maxLines))
                                  .toJson();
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
