// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/follow_stream_model.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>
#include <QVariantList>
#include <algorithm>

FollowStreamModel::FollowStreamModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(&service_, &FollowStreamService::followLoadingChanged, this, &FollowStreamModel::loadingChanged);
    connect(&service_, &FollowStreamService::exportingChanged, this, &FollowStreamModel::exportingChanged);
    connect(&service_, &FollowStreamService::followStreamReady, this, &FollowStreamModel::applyPayload);
    connect(&service_, &FollowStreamService::followExportReady, this, &FollowStreamModel::applyExportResult);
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
    case static_cast<int>(Role::IsSearchMatch):
        return searchMatchRowSet_.contains(row);
    case static_cast<int>(Role::IsCurrentSearchMatch):
        return currentSearchIdx_ >= 0 && currentSearchIdx_ < searchMatchRows_.size() &&
               searchMatchRows_.at(currentSearchIdx_) == row;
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
        {static_cast<int>(Role::IsSearchMatch), "isSearchMatch"},
        {static_cast<int>(Role::IsCurrentSearchMatch), "isCurrentSearchMatch"},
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

QVector<StreamInfo> FollowStreamModel::availableStreams(const capture_file *capture, int selectedRow,
                                                        int rowCount) const
{
    return service_.availableStreams(capture, selectedRow, rowCount);
}

std::optional<StreamInfo> FollowStreamModel::streamInfo(const capture_file *capture, int selectedRow, int rowCount,
                                                        const QString &preferredProtocol) const
{
    return service_.streamInfo(capture, selectedRow, rowCount, preferredProtocol);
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

QVariantMap FollowStreamModel::exportFollowStream(const FollowStreamRequest &request, const QString &savePath,
                                                  bool allowOverwrite)
{
    return service_.exportFollowStream(request, savePath, allowOverwrite);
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
    requestedProtocol_.clear();
    direction_ = Ptyshark::FollowDirection::Both;
    format_ = Ptyshark::FollowFormat::Ascii;
    maxLines_ = FollowStreamService::kDefaultPreviewLines;
    truncated_ = false;
    setStatusMessage(QString());
    valid_ = false;
    filter_.clear();
    availableProtocols_.clear();
    packetStreams_.clear();
    clearSearch();
    if (contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        packetStreams_ = service_.availableStreams(ctx.capture, ctx.selectedRow, ctx.rowCount);
        for (const auto &s : packetStreams_) {
            availableProtocols_.append(s.protocol);
        }
        if (!packetStreams_.isEmpty()) {
            proto_ = packetStreams_.first().protocol;
            requestedProtocol_ = proto_;
            requestedStreamIndex_ = static_cast<int>(packetStreams_.first().streamId);
        } else {
            proto_.clear();
        }
    } else {
        proto_.clear();
    }
    setLines({}, false);
    emit metadataChanged();
    dispatchRequest(Ptyshark::FollowUpdateMode::Initial);
}

void FollowStreamModel::selectProtocol(const QString &proto)
{
    if (loading() || proto.isEmpty()) {
        return;
    }
    for (const auto &s : packetStreams_) {
        if (s.protocol.compare(proto, Qt::CaseInsensitive) == 0) {
            if (proto_.compare(s.protocol, Qt::CaseInsensitive) == 0 &&
                requestedStreamIndex_ == static_cast<int>(s.streamId)) {
                return;
            }
            requestedProtocol_ = s.protocol;
            proto_ = s.protocol;
            request(static_cast<int>(s.streamId), direction_, format_);
            return;
        }
    }
}

void FollowStreamModel::nextProtocol()
{
    if (loading() || availableProtocols_.size() <= 1) {
        return;
    }
    int idx = availableProtocols_.indexOf(proto_);
    if (idx < 0) {
        idx = 0;
    }
    selectProtocol(availableProtocols_.at((idx + 1) % availableProtocols_.size()));
}

void FollowStreamModel::prevProtocol()
{
    if (loading() || availableProtocols_.size() <= 1) {
        return;
    }
    int idx = availableProtocols_.indexOf(proto_);
    if (idx < 0) {
        idx = 0;
    }
    const int count = static_cast<int>(availableProtocols_.size());
    selectProtocol(availableProtocols_.at((idx + count - 1) % count));
}

void FollowStreamModel::request(int streamIndex, Ptyshark::FollowDirection direction, Ptyshark::FollowFormat format)
{
    requestedStreamIndex_ = streamIndex;
    direction_ = direction;
    format_ = format;
    maxLines_ = FollowStreamService::kDefaultPreviewLines;
    truncated_ = false;
    setStatusMessage(QString());
    valid_ = false;
    filter_.clear();
    if (streamIndex < 0 && contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        proto_ = service_.selectedStreamProto(ctx.capture, ctx.selectedRow, ctx.rowCount);
    }
    setLines({}, false);
    emit metadataChanged();
    dispatchRequest(Ptyshark::FollowUpdateMode::Initial);
}

void FollowStreamModel::refresh()
{
    dispatchRequest(Ptyshark::FollowUpdateMode::LiveRefresh);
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
    Ptyshark::FollowDirection next = Ptyshark::FollowDirection::Both;
    if (direction_ == Ptyshark::FollowDirection::Both) {
        next = Ptyshark::FollowDirection::ClientToServer;
    } else if (direction_ == Ptyshark::FollowDirection::ClientToServer) {
        next = Ptyshark::FollowDirection::ServerToClient;
    }
    request(requestedStreamIndex_, next, format_);
}

void FollowStreamModel::toggleFormat()
{
    if (loading()) {
        return;
    }
    const auto next =
        (format_ == Ptyshark::FollowFormat::Ascii) ? Ptyshark::FollowFormat::HexDump : Ptyshark::FollowFormat::Ascii;
    request(requestedStreamIndex_, direction_, next);
}

void FollowStreamModel::loadMoreLines()
{
    if (loading() || exporting() || !canLoadMore()) {
        return;
    }
    maxLines_ =
        (std::min)(maxLines_ + FollowStreamService::kPreviewLinesStep, FollowStreamService::kMaxPreviewLinesCap);
    setStatusMessage(QString());
    emit metadataChanged();
    dispatchRequest(Ptyshark::FollowUpdateMode::Initial);
}

QString FollowStreamModel::defaultExportFilename() const
{
    const QString protoPart =
        proto_.isEmpty() ? QStringLiteral("stream") : proto_.toLower().replace(QLatin1Char('/'), QLatin1Char('-'));
    const QString ext = (format_ == Ptyshark::FollowFormat::HexDump) ? QStringLiteral("hex") : QStringLiteral("txt");
    return QStringLiteral("%1-stream-%2.%3").arg(protoPart).arg(streamId_).arg(ext);
}

void FollowStreamModel::exportStream(const QString &path, bool allowOverwrite)
{
    if (loading() || exporting() || !valid_) {
        return;
    }
    QString targetPath = path.trimmed();
    if (targetPath.isEmpty()) {
        emit exportFinished(false, false, QString(), tr("Enter a destination file path"));
        return;
    }
    if (targetPath == QLatin1String("~")) {
        targetPath = QDir::homePath();
    } else if (targetPath.startsWith(QLatin1String("~/")) || targetPath.startsWith(QLatin1String("~\\"))) {
        targetPath = QDir::homePath() + targetPath.mid(1);
    }
    QFileInfo fi(targetPath);
    if (fi.isRelative()) {
        targetPath = QDir::cleanPath(QDir::current().filePath(targetPath));
    }

    FollowStreamRequest req;
    if (contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        req.capture = ctx.capture;
        req.selectedRow = ctx.selectedRow;
        req.rowCount = ctx.rowCount;
        req.busy = ctx.busy;
        req.initialized = ctx.initialized;
    }
    req.streamIndex = streamId_;
    req.protocol = proto_;
    req.direction = direction_;
    req.format = format_;
    req.maxLines = maxLines_;
    service_.requestExportStream(req, targetPath, allowOverwrite);
}

void FollowStreamModel::applyExportResult(const QVariantMap &result)
{
    const bool ok = result.value(QStringLiteral("ok")).toBool();
    const bool exists = result.value(QStringLiteral("exists")).toBool();
    const QString path = result.value(QStringLiteral("path")).toString();
    const QString message =
        ok ? result.value(QStringLiteral("message")).toString() : result.value(QStringLiteral("error")).toString();
    if (ok && !message.isEmpty()) {
        setStatusMessage(message);
        emit reportMessage(message);
    } else if (!exists && !message.isEmpty()) {
        setStatusMessage(message);
    }
    emit exportFinished(ok, exists, path, message);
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
    clearSearch();
    availableProtocols_.clear();
    packetStreams_.clear();
    requestedProtocol_.clear();
    valid_ = false;
    truncated_ = false;
    maxLines_ = FollowStreamService::kDefaultPreviewLines;
    emit metadataChanged();
}

void FollowStreamModel::dispatchRequest(Ptyshark::FollowUpdateMode mode)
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
    req.protocol = requestedProtocol_;
    req.direction = direction_;
    req.format = format_;
    req.maxLines = maxLines_;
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
            recomputeSearchMatches(true);
            emit countChanged();
            return;
        }
    }

    beginResetModel();
    lines_ = std::move(nextLines);
    searchMatchRows_.clear();
    searchMatchRowSet_.clear();
    currentSearchIdx_ = -1;
    endResetModel();
    if (!searchQuery_.isEmpty()) {
        recomputeSearchMatches(true);
    } else {
        emit searchChanged();
    }
    if (newCount != oldCount) {
        emit countChanged();
    }
}

void FollowStreamModel::recomputeSearchMatches(bool emitRowChange)
{
    const bool hadMatches = !searchMatchRows_.isEmpty();
    const int prevMatchRow = (currentSearchIdx_ >= 0 && currentSearchIdx_ < searchMatchRows_.size())
                                 ? searchMatchRows_.at(currentSearchIdx_)
                                 : -1;
    searchMatchRows_.clear();
    searchMatchRowSet_.clear();
    currentSearchIdx_ = -1;

    if (!searchQuery_.isEmpty()) {
        for (int i = 0; i < lines_.size(); ++i) {
            if (lines_.at(i).text.contains(searchQuery_, Qt::CaseInsensitive)) {
                searchMatchRows_.append(i);
                searchMatchRowSet_.insert(i);
            }
        }
        if (!searchMatchRows_.isEmpty()) {
            const auto it = std::lower_bound(searchMatchRows_.begin(), searchMatchRows_.end(), prevMatchRow);
            currentSearchIdx_ =
                (it != searchMatchRows_.end()) ? static_cast<int>(std::distance(searchMatchRows_.begin(), it)) : 0;
        }
    }

    if (emitRowChange && (hadMatches || !searchMatchRows_.isEmpty()) && !lines_.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(lines_.size()) - 1, 0),
                         {static_cast<int>(Role::IsSearchMatch), static_cast<int>(Role::IsCurrentSearchMatch)});
    }
    emit searchChanged();
}

int FollowStreamModel::setSearchQuery(const QString &query)
{
    if (searchQuery_ == query) {
        return (currentSearchIdx_ >= 0 && currentSearchIdx_ < searchMatchRows_.size())
                   ? searchMatchRows_.at(currentSearchIdx_)
                   : -1;
    }
    searchQuery_ = query;
    currentSearchIdx_ = -1;
    recomputeSearchMatches(true);
    return (currentSearchIdx_ >= 0 && currentSearchIdx_ < searchMatchRows_.size())
               ? searchMatchRows_.at(currentSearchIdx_)
               : -1;
}

int FollowStreamModel::nextSearchMatch(int fromRow)
{
    if (searchMatchRows_.isEmpty()) {
        return -1;
    }
    const int prevIdx = currentSearchIdx_;
    auto it = std::upper_bound(searchMatchRows_.begin(), searchMatchRows_.end(), fromRow);
    if (it == searchMatchRows_.end()) {
        it = searchMatchRows_.begin();
    }
    currentSearchIdx_ = static_cast<int>(std::distance(searchMatchRows_.begin(), it));
    if (prevIdx != currentSearchIdx_) {
        if (prevIdx >= 0 && prevIdx < searchMatchRows_.size()) {
            const QModelIndex oldIdx = index(searchMatchRows_.at(prevIdx), 0);
            emit dataChanged(oldIdx, oldIdx, {static_cast<int>(Role::IsCurrentSearchMatch)});
        }
        const QModelIndex newIdx = index(searchMatchRows_.at(currentSearchIdx_), 0);
        emit dataChanged(newIdx, newIdx, {static_cast<int>(Role::IsCurrentSearchMatch)});
        emit searchChanged();
    }
    return searchMatchRows_.at(currentSearchIdx_);
}

int FollowStreamModel::prevSearchMatch(int fromRow)
{
    if (searchMatchRows_.isEmpty()) {
        return -1;
    }
    const int prevIdx = currentSearchIdx_;
    auto it = std::lower_bound(searchMatchRows_.begin(), searchMatchRows_.end(), fromRow);
    if (it == searchMatchRows_.begin()) {
        currentSearchIdx_ = static_cast<int>(searchMatchRows_.size()) - 1;
    } else {
        --it;
        currentSearchIdx_ = static_cast<int>(std::distance(searchMatchRows_.begin(), it));
    }
    if (prevIdx != currentSearchIdx_) {
        if (prevIdx >= 0 && prevIdx < searchMatchRows_.size()) {
            const QModelIndex oldIdx = index(searchMatchRows_.at(prevIdx), 0);
            emit dataChanged(oldIdx, oldIdx, {static_cast<int>(Role::IsCurrentSearchMatch)});
        }
        const QModelIndex newIdx = index(searchMatchRows_.at(currentSearchIdx_), 0);
        emit dataChanged(newIdx, newIdx, {static_cast<int>(Role::IsCurrentSearchMatch)});
        emit searchChanged();
    }
    return searchMatchRows_.at(currentSearchIdx_);
}

void FollowStreamModel::clearSearch()
{
    if (searchQuery_.isEmpty() && searchMatchRows_.isEmpty() && currentSearchIdx_ == -1) {
        return;
    }
    searchQuery_.clear();
    searchMatchRows_.clear();
    searchMatchRowSet_.clear();
    currentSearchIdx_ = -1;
    if (!lines_.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(lines_.size()) - 1, 0),
                         {static_cast<int>(Role::IsSearchMatch), static_cast<int>(Role::IsCurrentSearchMatch)});
    }
    emit searchChanged();
}

int FollowStreamModel::packetAt(int row) const
{
    if (row < 0 || row >= lines_.size()) {
        return 0;
    }
    return static_cast<int>(lines_.at(row).packet);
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
        truncated_ = data.value(QStringLiteral("truncated")).toBool();
        if (data.contains(QStringLiteral("maxLines"))) {
            const int reportedMax = data.value(QStringLiteral("maxLines")).toInt();
            if (reportedMax > 0) {
                maxLines_ = reportedMax;
            }
        }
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
        truncated_ = false;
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
