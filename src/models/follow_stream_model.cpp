// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/follow_stream_model.h"

#include <QStringList>
#include <QVariantList>
#include <algorithm>

FollowStreamModel::FollowStreamModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(&service_, &FollowStreamService::followLoadingChanged, this, &FollowStreamModel::loadingChanged);
    connect(&service_, &FollowStreamService::followStreamReady, this, &FollowStreamModel::applyPayload);
    connect(&service_, &FollowStreamService::reportMessage, this, &FollowStreamModel::reportMessage);
}

FollowStreamModel::~FollowStreamModel()
{
    shutdown();
}

int FollowStreamModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(lines_.size());
}

QVariant FollowStreamModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.parent().isValid()) {
        return QVariant();
    }
    const int row = index.row();
    if (row < 0 || row >= lines_.size()) {
        return QVariant();
    }
    const FollowStreamLine &line = lines_.at(row);
    switch (role) {
    case Qt::DisplayRole:
    case static_cast<int>(Role::Text):
        return line.text;
    case static_cast<int>(Role::IsServer):
        return line.isServer;
    case static_cast<int>(Role::Packet):
        return line.packet;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> FollowStreamModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = {
        {static_cast<int>(Role::Text), "text"},
        {static_cast<int>(Role::IsServer), "isServer"},
        {static_cast<int>(Role::Packet), "packet"},
    };
    return roles;
}

void FollowStreamModel::setStatusMessage(const QString &msg)
{
    if (statusMessage_ != msg) {
        statusMessage_ = msg;
        emit statusMessageChanged();
    }
}

std::optional<StreamInfo> FollowStreamModel::streamInfo(const capture_file *capture, int selectedRow,
                                                        int rowCount) const
{
    return service_.streamInfo(capture, selectedRow, rowCount);
}

QString FollowStreamModel::selectedStream(const capture_file *capture, int selectedRow, int rowCount) const
{
    return service_.selectedStream(capture, selectedRow, rowCount);
}

int FollowStreamModel::selectedStreamId(const capture_file *capture, int selectedRow, int rowCount) const
{
    return service_.selectedStreamId(capture, selectedRow, rowCount);
}

QString FollowStreamModel::selectedStreamProto(const capture_file *capture, int selectedRow, int rowCount) const
{
    return service_.selectedStreamProto(capture, selectedRow, rowCount);
}

QVariantMap FollowStreamModel::followStreamData(const FollowStreamRequest &request)
{
    return service_.followStreamData(request);
}

void FollowStreamModel::invalidateStreamInfoCache()
{
    service_.invalidateStreamInfoCache();
}

void FollowStreamModel::clearCache()
{
    service_.clearFollowStreamCache();
}

void FollowStreamModel::stopWorker()
{
    service_.stopFollowWorker();
}

void FollowStreamModel::shutdown()
{
    service_.shutdown();
}

void FollowStreamModel::openForCurrentPacket()
{
    requestedStreamIndex_ = -1;
    direction_ = Wstui::FollowDirection::Both;
    format_ = Wstui::FollowFormat::Ascii;
    setStatusMessage(QString());
    valid_ = false;
    filter_.clear();
    if (contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        proto_ = service_.selectedStreamProto(ctx.capture, ctx.selectedRow, ctx.rowCount);
    } else {
        proto_.clear();
    }
    setLines({}, false);
    emit metadataChanged();
    dispatchRequest(Wstui::FollowUpdateMode::Initial);
}

void FollowStreamModel::request(int streamIndex, Wstui::FollowDirection direction, Wstui::FollowFormat format)
{
    requestedStreamIndex_ = streamIndex;
    direction_ = direction;
    format_ = format;
    setStatusMessage(QString());
    valid_ = false;
    filter_.clear();
    if (streamIndex < 0 && contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        proto_ = service_.selectedStreamProto(ctx.capture, ctx.selectedRow, ctx.rowCount);
    }
    setLines({}, false);
    emit metadataChanged();
    dispatchRequest(Wstui::FollowUpdateMode::Initial);
}

void FollowStreamModel::refresh()
{
    dispatchRequest(Wstui::FollowUpdateMode::LiveRefresh);
}

void FollowStreamModel::prevStream()
{
    if (loading()) {
        return;
    }
    if (requestedStreamIndex_ > 0) {
        request(requestedStreamIndex_ - 1, direction_, format_);
    }
}

void FollowStreamModel::nextStream(bool allowBeyondCount)
{
    if (loading()) {
        return;
    }
    if (streamCount_ <= 0 || requestedStreamIndex_ < streamCount_ - 1 || allowBeyondCount) {
        request(requestedStreamIndex_ + 1, direction_, format_);
    }
}

void FollowStreamModel::toggleDirection()
{
    if (loading()) {
        return;
    }
    Wstui::FollowDirection next = Wstui::FollowDirection::Both;
    if (direction_ == Wstui::FollowDirection::Both) {
        next = Wstui::FollowDirection::ClientToServer;
    } else if (direction_ == Wstui::FollowDirection::ClientToServer) {
        next = Wstui::FollowDirection::ServerToClient;
    }
    request(requestedStreamIndex_, next, format_);
}

void FollowStreamModel::toggleFormat()
{
    if (loading()) {
        return;
    }
    const auto next =
        (format_ == Wstui::FollowFormat::Ascii) ? Wstui::FollowFormat::HexDump : Wstui::FollowFormat::Ascii;
    request(requestedStreamIndex_, direction_, next);
}

void FollowStreamModel::close()
{
    if (contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        if (!ctx.busy) {
            service_.closeFollowStream();
        }
    } else {
        service_.closeFollowStream();
    }
    setLines({}, false);
    setStatusMessage(QString());
    valid_ = false;
    emit metadataChanged();
}

void FollowStreamModel::dispatchRequest(Wstui::FollowUpdateMode mode)
{
    FollowStreamRequest req;
    if (contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        req.capture = ctx.capture;
        req.selectedRow = ctx.selectedRow;
        req.rowCount = ctx.rowCount;
        req.busy = ctx.busy;
        req.initialized = ctx.initialized;
    }
    req.streamIndex = requestedStreamIndex_;
    req.direction = direction_;
    req.format = format_;
    req.updateMode = mode;
    service_.requestFollowStream(req);
}

void FollowStreamModel::setLines(QVector<FollowStreamLine> &&nextLines, bool allowIncrementalAppend)
{
    const int oldCount = static_cast<int>(lines_.size());
    const int newCount = static_cast<int>(nextLines.size());

    if (allowIncrementalAppend && oldCount > 0 && newCount >= oldCount) {
        bool prefixMatches = true;
        for (int i = 0; i < oldCount; ++i) {
            if (!(lines_.at(i) == nextLines.at(i))) {
                prefixMatches = false;
                break;
            }
        }
        if (prefixMatches) {
            if (newCount == oldCount) {
                return;
            }
            beginInsertRows(QModelIndex(), oldCount, newCount - 1);
            lines_.reserve(newCount);
            for (int i = oldCount; i < newCount; ++i) {
                lines_.push_back(std::move(nextLines[i]));
            }
            endInsertRows();
            emit countChanged();
            return;
        }
    }

    beginResetModel();
    lines_ = std::move(nextLines);
    endResetModel();
    if (newCount != oldCount) {
        emit countChanged();
    }
}

void FollowStreamModel::applyPayload(const QVariantMap &data)
{
    const int prevCount = static_cast<int>(lines_.size());

    if (data.value(QStringLiteral("valid")).toBool()) {
        const QString newProto = data.value(QStringLiteral("proto")).toString();
        const int newStreamId = data.value(QStringLiteral("streamId")).toInt();
        const bool isSameStream = valid_ && proto_ == newProto && streamId_ == newStreamId &&
                                  loadedDirection_ == direction_ && loadedFormat_ == format_;

        valid_ = true;
        proto_ = newProto;
        streamId_ = newStreamId;
        requestedStreamIndex_ = newStreamId;
        streamCount_ = data.value(QStringLiteral("streamCount")).toInt();
        filter_ = data.value(QStringLiteral("filter")).toString();
        clientEndpoint_ = data.value(QStringLiteral("clientEndpoint")).toString();
        serverEndpoint_ = data.value(QStringLiteral("serverEndpoint")).toString();
        clientBytes_ = data.value(QStringLiteral("clientBytes")).toLongLong();
        serverBytes_ = data.value(QStringLiteral("serverBytes")).toLongLong();
        totalBytes_ = data.value(QStringLiteral("totalBytes")).toLongLong();
        loadedDirection_ = direction_;
        loadedFormat_ = format_;

        const QVariantList rawLines = data.value(QStringLiteral("lines")).toList();
        QVector<FollowStreamLine> nextLines;
        nextLines.reserve(rawLines.size());
        for (const QVariant &v : rawLines) {
            const QVariantMap m = v.toMap();
            nextLines.push_back(FollowStreamLine{
                m.value(QStringLiteral("text")).toString(),
                m.value(QStringLiteral("isServer")).toBool(),
                m.value(QStringLiteral("packet")).toUInt(),
            });
        }
        setLines(std::move(nextLines), isSameStream);
        emit metadataChanged();
        emit streamUpdated(isSameStream, prevCount, static_cast<int>(lines_.size()));
        return;
    }

    const bool isLiveUpdate = data.value(QStringLiteral("isLiveUpdate")).toBool();
    const QString error = data.value(QStringLiteral("error")).toString();
    if (isLiveUpdate && valid_) {
        if (!error.isEmpty()) {
            setStatusMessage(error);
        }
        return;
    }

    const int errStreamId =
        data.contains(QStringLiteral("streamId")) ? data.value(QStringLiteral("streamId")).toInt() : -1;
    if (!valid_ || errStreamId < 0 || requestedStreamIndex_ == errStreamId) {
        valid_ = false;
        proto_.clear();
        filter_.clear();
        clientEndpoint_.clear();
        serverEndpoint_.clear();
        clientBytes_ = 0;
        serverBytes_ = 0;
        totalBytes_ = 0;

        QVector<FollowStreamLine> errLines;
        errLines.push_back(FollowStreamLine{
            error.isEmpty() ? tr("No stream data available for selected packet") : error,
            false,
            0,
        });
        setLines(std::move(errLines), false);
        emit metadataChanged();
        emit streamUpdated(false, prevCount, static_cast<int>(lines_.size()));
    }
}

QString FollowStreamModel::textForAll() const
{
    if (lines_.isEmpty()) {
        return QString();
    }
    return textForRange(0, static_cast<int>(lines_.size()) - 1);
}

QString FollowStreamModel::textForRange(int startRow, int endRow) const
{
    if (lines_.isEmpty()) {
        return QString();
    }
    const int lo = std::clamp((std::min)(startRow, endRow), 0, static_cast<int>(lines_.size()) - 1);
    const int hi = std::clamp((std::max)(startRow, endRow), 0, static_cast<int>(lines_.size()) - 1);
    QStringList parts;
    parts.reserve(hi - lo + 1);
    for (int i = lo; i <= hi; ++i) {
        parts.append(lines_.at(i).text);
    }
    return parts.join(QLatin1Char('\n'));
}

QString FollowStreamModel::textForRow(int row) const
{
    if (row < 0 || row >= lines_.size()) {
        return QString();
    }
    return lines_.at(row).text;
}
