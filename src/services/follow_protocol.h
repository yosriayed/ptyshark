// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>
#include <chrono>
#include <cstdint>

#include <config.h>
#include <epan/cfile.h>

#include "core/ptyshark_types.h"

namespace FollowProtocol
{
inline constexpr int kDefaultPreviewLines = 5000;
inline constexpr int kPreviewLinesStep = 5000;
inline constexpr int kMaxPreviewLinesCap = 200000;
inline constexpr auto kDefaultIdleWorkerTimeout = std::chrono::seconds(30);
} // namespace FollowProtocol

struct StreamInfo {
    QString protocol;
    unsigned streamId = 0;
    QString filter;
    bool hasSubStream = false;
    unsigned subStreamId = 0;
};

struct FollowStreamLine {
    QString text;
    bool isServer = false;
    unsigned packet = 0;

    bool operator==(const FollowStreamLine &other) const
    {
        return isServer == other.isServer && packet == other.packet && text == other.text;
    }
};

struct FollowStreamPayload {
    bool valid = false;
    bool isLiveUpdate = false;
    bool truncated = false;
    int maxLines = FollowProtocol::kDefaultPreviewLines;
    QString error;
    QString proto;
    qint64 streamId = -1;
    qint64 streamCount = 0;
    bool hasSubStream = false;
    qint64 subStreamId = 0;
    bool canPrevSubStream = false;
    bool canNextSubStream = false;
    qint64 prevSubStreamId = 0;
    qint64 nextSubStreamId = 0;
    QString filter;
    QString clientEndpoint;
    QString serverEndpoint;
    qint64 clientBytes = 0;
    qint64 serverBytes = 0;
    qint64 totalBytes = 0;
    QVector<FollowStreamLine> lines;

    QJsonObject toJson() const;
    static FollowStreamPayload fromJson(const QJsonObject &obj, qint64 fallbackStreamId = -1,
                                        bool isLiveUpdate = false);
};

struct FollowExportResult {
    bool ok = false;
    bool exists = false;
    QString path;
    qint64 bytes = 0;
    qint64 lines = 0;
    QString message;
    QString error;

    QJsonObject toJson() const;
    static FollowExportResult fromJson(const QJsonObject &obj);
};

struct FollowStreamRequest {
    capture_file *capture = nullptr;
    int selectedRow = -1;
    int rowCount = 0;
    bool busy = false;
    bool initialized = false;
    qint64 streamIndex = -1;
    qint64 subStreamIndex = -1;
    Ptyshark::FollowDirection direction = Ptyshark::FollowDirection::Both;
    Ptyshark::FollowFormat format = Ptyshark::FollowFormat::Ascii;
    QString protocol;
    int maxLines = FollowProtocol::kDefaultPreviewLines;
    Ptyshark::FollowUpdateMode updateMode = Ptyshark::FollowUpdateMode::Initial;
};

namespace FollowProtocol
{
FollowStreamPayload makeErrorPayload(const QString &error, qint64 streamId, bool isLiveUpdate);
FollowExportResult makeExportError(const QString &error, bool exists = false);
bool validateExportPath(const capture_file *capture, const QString &savePath, bool allowOverwrite, QString &absPathOut,
                        FollowExportResult &errorOut);
} // namespace FollowProtocol
