// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/follow_protocol.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

#include <wsutil/filesystem.h>

QJsonObject FollowStreamPayload::toJson() const
{
    if (!valid) {
        QJsonObject obj;
        obj[QStringLiteral("valid")] = false;
        if (!error.isEmpty()) {
            obj[QStringLiteral("error")] = error;
        }
        if (streamId >= 0) {
            obj[QStringLiteral("streamId")] = streamId;
        }
        if (isLiveUpdate) {
            obj[QStringLiteral("isLiveUpdate")] = true;
        }
        return obj;
    }

    QJsonArray jsonLines;
    for (const FollowStreamLine &line : lines) {
        jsonLines.append(QJsonObject{
            {QStringLiteral("text"), line.text},
            {QStringLiteral("isServer"), line.isServer},
            {QStringLiteral("packet"), static_cast<qint64>(line.packet)},
        });
    }

    QJsonObject obj = {
        {QStringLiteral("valid"), true},
        {QStringLiteral("proto"), proto},
        {QStringLiteral("streamId"), streamId},
        {QStringLiteral("streamCount"), streamCount},
        {QStringLiteral("hasSubStream"), hasSubStream},
        {QStringLiteral("subStreamId"), subStreamId},
        {QStringLiteral("canPrevSubStream"), canPrevSubStream},
        {QStringLiteral("canNextSubStream"), canNextSubStream},
        {QStringLiteral("prevSubStreamId"), prevSubStreamId},
        {QStringLiteral("nextSubStreamId"), nextSubStreamId},
        {QStringLiteral("filter"), filter},
        {QStringLiteral("clientEndpoint"), clientEndpoint},
        {QStringLiteral("serverEndpoint"), serverEndpoint},
        {QStringLiteral("clientBytes"), clientBytes},
        {QStringLiteral("serverBytes"), serverBytes},
        {QStringLiteral("totalBytes"), totalBytes},
        {QStringLiteral("truncated"), truncated},
        {QStringLiteral("maxLines"), maxLines},
        {QStringLiteral("lines"), jsonLines},
    };
    return obj;
}

FollowStreamPayload FollowStreamPayload::fromJson(const QJsonObject &obj, qint64 fallbackStreamId, bool isLiveUpdate)
{
    FollowStreamPayload payload;
    payload.valid = obj.value(QStringLiteral("valid")).toBool(false);
    payload.isLiveUpdate = isLiveUpdate || obj.value(QStringLiteral("isLiveUpdate")).toBool(false);
    payload.streamId = obj.contains(QStringLiteral("streamId")) ? obj.value(QStringLiteral("streamId")).toInteger(-1)
                                                                : fallbackStreamId;
    payload.error = obj.value(QStringLiteral("error")).toString();

    if (!payload.valid) {
        return payload;
    }

    payload.proto = obj.value(QStringLiteral("proto")).toString();
    payload.streamCount = obj.value(QStringLiteral("streamCount")).toInteger();
    payload.hasSubStream = obj.value(QStringLiteral("hasSubStream")).toBool(false);
    payload.subStreamId = obj.value(QStringLiteral("subStreamId")).toInteger(0);
    payload.canPrevSubStream = obj.value(QStringLiteral("canPrevSubStream")).toBool(false);
    payload.canNextSubStream = obj.value(QStringLiteral("canNextSubStream")).toBool(false);
    payload.prevSubStreamId = obj.value(QStringLiteral("prevSubStreamId")).toInteger(0);
    payload.nextSubStreamId = obj.value(QStringLiteral("nextSubStreamId")).toInteger(0);
    payload.filter = obj.value(QStringLiteral("filter")).toString();
    payload.clientEndpoint = obj.value(QStringLiteral("clientEndpoint")).toString();
    payload.serverEndpoint = obj.value(QStringLiteral("serverEndpoint")).toString();
    payload.clientBytes = obj.value(QStringLiteral("clientBytes")).toInteger();
    payload.serverBytes = obj.value(QStringLiteral("serverBytes")).toInteger();
    payload.totalBytes = obj.value(QStringLiteral("totalBytes")).toInteger();
    payload.truncated = obj.value(QStringLiteral("truncated")).toBool(false);
    payload.maxLines = obj.value(QStringLiteral("maxLines")).toInt();

    const QJsonArray rawLines = obj.value(QStringLiteral("lines")).toArray();
    payload.lines.reserve(rawLines.size());
    for (const QJsonValue &val : rawLines) {
        const QJsonObject item = val.toObject();
        const qint64 pkt = item.value(QStringLiteral("packet")).toInteger(0);
        payload.lines.push_back(FollowStreamLine{
            item.value(QStringLiteral("text")).toString(),
            item.value(QStringLiteral("isServer")).toBool(false),
            pkt > 0 ? static_cast<unsigned>(pkt) : 0u,
        });
    }
    return payload;
}

QJsonObject FollowExportResult::toJson() const
{
    QJsonObject obj = {
        {QStringLiteral("ok"), ok},
        {QStringLiteral("exists"), exists},
    };
    if (ok) {
        obj[QStringLiteral("path")] = path;
        obj[QStringLiteral("bytes")] = bytes;
        obj[QStringLiteral("lines")] = lines;
        obj[QStringLiteral("message")] = message;
    } else {
        obj[QStringLiteral("error")] = error;
    }
    return obj;
}

FollowExportResult FollowExportResult::fromJson(const QJsonObject &obj)
{
    FollowExportResult result;
    result.ok = obj.value(QStringLiteral("ok")).toBool(false);
    result.exists = obj.value(QStringLiteral("exists")).toBool(false);
    result.path = obj.value(QStringLiteral("path")).toString();
    result.bytes = obj.value(QStringLiteral("bytes")).toInteger();
    result.lines = obj.value(QStringLiteral("lines")).toInteger();
    result.message = obj.value(QStringLiteral("message")).toString();
    result.error = obj.value(QStringLiteral("error")).toString();
    return result;
}

namespace FollowProtocol
{

FollowStreamPayload makeErrorPayload(const QString &error, qint64 streamId, bool isLiveUpdate)
{
    FollowStreamPayload payload;
    payload.valid = false;
    payload.error = error;
    payload.streamId = streamId;
    payload.isLiveUpdate = isLiveUpdate;
    return payload;
}

FollowExportResult makeExportError(const QString &error, bool exists)
{
    FollowExportResult result;
    result.ok = false;
    result.exists = exists;
    result.error = error;
    return result;
}

bool validateExportPath(const capture_file *capture, const QString &savePath, bool allowOverwrite, QString &absPathOut,
                        FollowExportResult &errorOut)
{
    const QString trimmedPath = savePath.trimmed();
    if (trimmedPath.isEmpty()) {
        errorOut = makeExportError(QStringLiteral("Enter a destination file path"));
        return false;
    }
    const QFileInfo fi(trimmedPath);
    if (fi.isDir()) {
        errorOut = makeExportError(QStringLiteral("Destination is a directory"));
        return false;
    }
    if (!fi.dir().exists()) {
        errorOut = makeExportError(QStringLiteral("Parent directory does not exist: %1").arg(fi.dir().path()));
        return false;
    }
    const QString absPath = fi.absoluteFilePath();
    if (capture && capture->filename && files_identical(capture->filename, absPath.toUtf8().constData())) {
        errorOut = makeExportError(QStringLiteral("Cannot export stream onto the currently open capture file"));
        return false;
    }
    if ((fi.exists() || fi.isSymLink()) && !allowOverwrite) {
        errorOut = makeExportError(QStringLiteral("File already exists"), true);
        return false;
    }
    absPathOut = absPath;
    return true;
}

} // namespace FollowProtocol
