// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/follow_stream_model.h"

#include "core/path_utils.h"

#include <QStringList>
#include <algorithm>

FollowStreamModel::FollowStreamModel(const StreamDiscovery *discovery, QObject *parent)
    : QAbstractListModel(parent), discovery_(discovery), worker_(&this->discovery())
{
    liveRefreshTimer_.setSingleShot(true);
    liveRefreshTimer_.setInterval(kLiveRefreshDebounce);
    connect(&liveRefreshTimer_, &QTimer::timeout, this, &FollowStreamModel::refresh);

    connect(&worker_, &FollowStreamWorkerClient::followLoadingChanged, this, &FollowStreamModel::loadingChanged);
    connect(&worker_, &FollowStreamWorkerClient::exportingChanged, this, &FollowStreamModel::exportingChanged);
    connect(&worker_, &FollowStreamWorkerClient::followStreamReady, this, &FollowStreamModel::applyPayload);
    connect(&worker_, &FollowStreamWorkerClient::followExportReady, this, &FollowStreamModel::applyExportResult);
    connect(&worker_, &FollowStreamWorkerClient::liveRefreshRequested, this, &FollowStreamModel::refresh);
    connect(&worker_, &FollowStreamWorkerClient::reportMessage, this, &FollowStreamModel::reportMessage);
}

FollowStreamModel::~FollowStreamModel()
{
    shutdown();
}

void FollowStreamModel::setTlsKeylogPath(const QString &path)
{
    worker_.setTlsKeylogPath(path);
}

void FollowStreamModel::setWorkerExecutable(const QString &executable)
{
    worker_.setWorkerExecutable(executable);
}

void FollowStreamModel::setLiveRefreshDebounce(std::chrono::milliseconds interval)
{
    liveRefreshTimer_.setInterval((std::max)(std::chrono::milliseconds(0), interval));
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
    if (!index.isValid() || index.parent().isValid() || index.column() != 0) {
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
        return std::binary_search(searchMatchRows_.cbegin(), searchMatchRows_.cend(), row);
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
    loadingMoreStatus_ = false;
    if (statusMessage_ != msg) {
        statusMessage_ = msg;
        emit statusMessageChanged();
    }
}

void FollowStreamModel::stopWorker()
{
    liveRefreshTimer_.stop();
    worker_.stopWorker();
}

void FollowStreamModel::shutdown()
{
    active_ = false;
    liveRefreshTimer_.stop();
    worker_.shutdown();
}

void FollowStreamModel::notifyLiveCaptureProgress(bool capturing)
{
    if (!active_ || !capturing) {
        liveRefreshTimer_.stop();
        return;
    }
    if (!exporting() && !liveRefreshTimer_.isActive()) {
        liveRefreshTimer_.start();
    }
}

void FollowStreamModel::onLiveCaptureStopped()
{
    liveRefreshTimer_.stop();
    if (active_ && !exporting()) {
        refresh();
    }
}

FollowStreamModel::MetadataSnapshot FollowStreamModel::captureMetadata() const
{
    MetadataSnapshot snap;
    snap.valid = valid_;
    snap.proto = proto_;
    snap.streamId = streamId_;
    snap.streamCount = streamCount_;
    snap.hasSubStream = hasSubStream_;
    snap.subStreamId = subStreamId_;
    snap.canPrevSubStream = canPrevSubStream_;
    snap.canNextSubStream = canNextSubStream_;
    snap.filter = filter_;
    snap.clientEndpoint = clientEndpoint_;
    snap.serverEndpoint = serverEndpoint_;
    snap.direction = direction_;
    snap.format = format_;
    snap.availableProtocols = availableProtocols_;
    snap.clientBytes = clientBytes_;
    snap.serverBytes = serverBytes_;
    snap.totalBytes = totalBytes_;
    snap.truncated = truncated_;
    snap.maxLines = maxLines_;
    snap.errorMessage = errorMessage_;
    return snap;
}

void FollowStreamModel::emitMetadataDiffs(const MetadataSnapshot &before)
{
    const bool identityChanged = (before.valid != valid_) || (before.proto != proto_) ||
                                 (before.streamId != streamId_) || (before.streamCount != streamCount_) ||
                                 (before.hasSubStream != hasSubStream_) || (before.subStreamId != subStreamId_) ||
                                 (before.canPrevSubStream != canPrevSubStream_) ||
                                 (before.canNextSubStream != canNextSubStream_) || (before.filter != filter_) ||
                                 (before.clientEndpoint != clientEndpoint_) ||
                                 (before.serverEndpoint != serverEndpoint_) || (before.direction != direction_) ||
                                 (before.format != format_) || (before.availableProtocols != availableProtocols_);

    const bool statsChanged = (before.clientBytes != clientBytes_) || (before.serverBytes != serverBytes_) ||
                              (before.totalBytes != totalBytes_);

    const bool pagingChangedNow = (before.truncated != truncated_) || (before.maxLines != maxLines_);
    const bool errChanged = (before.errorMessage != errorMessage_);

    if (identityChanged) {
        emit streamIdentityChanged();
    }
    if (statsChanged) {
        emit byteStatsChanged();
    }
    if (pagingChangedNow) {
        emit pagingChanged();
    }
    if (errChanged) {
        emit errorMessageChanged();
    }
}

void FollowStreamModel::openForCurrentPacket()
{
    const MetadataSnapshot before = captureMetadata();
    active_ = true;
    liveRefreshTimer_.stop();
    requestedStreamIndex_ = -1;
    requestedSubStreamIndex_ = -1;
    requestedProtocol_.clear();
    direction_ = Ptyshark::FollowDirection::Both;
    format_ = Ptyshark::FollowFormat::Ascii;
    maxLines_ = FollowProtocol::kDefaultPreviewLines;
    truncated_ = false;
    errorMessage_.clear();
    setStatusMessage(QString());
    valid_ = false;
    filter_.clear();
    availableProtocols_.clear();
    packetStreams_.clear();
    clearSearch();
    if (contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        packetStreams_ = discovery().availableStreams(ctx.capture, ctx.selectedRow, ctx.rowCount);
        for (const auto &s : packetStreams_) {
            availableProtocols_.append(s.protocol);
        }
        if (!packetStreams_.isEmpty()) {
            const auto &first = packetStreams_.first();
            proto_ = first.protocol;
            requestedProtocol_ = proto_;
            requestedStreamIndex_ = static_cast<qint64>(first.streamId);
            requestedSubStreamIndex_ = first.hasSubStream ? static_cast<qint64>(first.subStreamId) : -1;
        } else {
            proto_.clear();
        }
    } else {
        proto_.clear();
    }
    setLines({}, UpdateStrategy::Reset);
    emitMetadataDiffs(before);
    dispatchRequest(Ptyshark::FollowUpdateMode::Initial);
}

void FollowStreamModel::selectProtocol(const QString &proto)
{
    if (loading() || exporting() || proto.isEmpty()) {
        return;
    }
    for (const auto &s : packetStreams_) {
        if (s.protocol.compare(proto, Qt::CaseInsensitive) == 0) {
            const qint64 targetSub = s.hasSubStream ? static_cast<qint64>(s.subStreamId) : -1;
            if (proto_.compare(s.protocol, Qt::CaseInsensitive) == 0 &&
                requestedStreamIndex_ == static_cast<qint64>(s.streamId) && requestedSubStreamIndex_ == targetSub) {
                return;
            }
            const MetadataSnapshot before = captureMetadata();
            requestedProtocol_ = s.protocol;
            proto_ = s.protocol;
            requestedSubStreamIndex_ = targetSub;
            emitMetadataDiffs(before);
            request(static_cast<qint64>(s.streamId), direction_, format_);
            return;
        }
    }
}

void FollowStreamModel::nextProtocol()
{
    if (loading() || exporting() || availableProtocols_.size() <= 1) {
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
    if (loading() || exporting() || availableProtocols_.size() <= 1) {
        return;
    }
    int idx = availableProtocols_.indexOf(proto_);
    if (idx < 0) {
        idx = 0;
    }
    const int count = static_cast<int>(availableProtocols_.size());
    selectProtocol(availableProtocols_.at((idx + count - 1) % count));
}

void FollowStreamModel::request(qint64 streamIndex, Ptyshark::FollowDirection direction, Ptyshark::FollowFormat format)
{
    if (exporting()) {
        return;
    }
    const MetadataSnapshot before = captureMetadata();
    active_ = true;
    liveRefreshTimer_.stop();
    requestedStreamIndex_ = streamIndex;
    direction_ = direction;
    format_ = format;
    maxLines_ = FollowProtocol::kDefaultPreviewLines;
    truncated_ = false;
    errorMessage_.clear();
    setStatusMessage(QString());
    valid_ = false;
    filter_.clear();
    if (streamIndex < 0 && contextProvider_) {
        const FollowStreamContext ctx = contextProvider_();
        proto_ = discovery().selectedStreamProto(ctx.capture, ctx.selectedRow, ctx.rowCount);
    }
    setLines({}, UpdateStrategy::Reset);
    emitMetadataDiffs(before);
    dispatchRequest(Ptyshark::FollowUpdateMode::Initial);
}

void FollowStreamModel::refresh()
{
    if (!active_) {
        return;
    }
    dispatchRequest(Ptyshark::FollowUpdateMode::LiveRefresh);
}

void FollowStreamModel::prevStream()
{
    if (loading() || exporting()) {
        return;
    }
    if (requestedStreamIndex_ > 0) {
        requestedSubStreamIndex_ = -1;
        request(requestedStreamIndex_ - 1, direction_, format_);
    }
}

void FollowStreamModel::nextStream(bool allowBeyondCount)
{
    if (loading() || exporting() || requestedStreamIndex_ < 0) {
        return;
    }
    if (streamCount_ <= 0 || requestedStreamIndex_ < streamCount_ - 1 || allowBeyondCount) {
        requestedSubStreamIndex_ = -1;
        request(requestedStreamIndex_ + 1, direction_, format_);
    }
}

void FollowStreamModel::prevSubStream()
{
    if (loading() || exporting() || !hasSubStream_ || !canPrevSubStream_) {
        return;
    }
    selectSubStream(prevSubStreamId_);
}

void FollowStreamModel::nextSubStream()
{
    if (loading() || exporting() || !hasSubStream_ || !canNextSubStream_) {
        return;
    }
    selectSubStream(nextSubStreamId_);
}

void FollowStreamModel::selectSubStream(qint64 subStreamIndex)
{
    if (loading() || exporting() || !hasSubStream_ || subStreamIndex < 0) {
        return;
    }
    requestedSubStreamIndex_ = subStreamIndex;
    request(requestedStreamIndex_, direction_, format_);
}

void FollowStreamModel::toggleDirection()
{
    if (loading() || exporting()) {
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
    if (loading() || exporting()) {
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
    const MetadataSnapshot before = captureMetadata();
    maxLines_ = (std::min)(maxLines_ + FollowProtocol::kPreviewLinesStep, FollowProtocol::kMaxPreviewLinesCap);
    setStatusMessage(tr("Loading more lines… Press Esc to cancel."));
    loadingMoreStatus_ = true;
    emitMetadataDiffs(before);
    dispatchRequest(Ptyshark::FollowUpdateMode::Initial);
}

QString FollowStreamModel::defaultExportFilename() const
{
    const QString protoPart =
        proto_.isEmpty() ? QStringLiteral("stream") : proto_.toLower().replace(QLatin1Char('/'), QLatin1Char('-'));
    const QString ext = (format_ == Ptyshark::FollowFormat::HexDump) ? QStringLiteral("hex") : QStringLiteral("txt");
    if (hasSubStream_) {
        return QStringLiteral("%1-stream-%2-%3.%4").arg(protoPart).arg(streamId_).arg(subStreamId_).arg(ext);
    }
    return QStringLiteral("%1-stream-%2.%3").arg(protoPart).arg(streamId_).arg(ext);
}

void FollowStreamModel::exportStream(const QString &path, bool allowOverwrite)
{
    if (loading() || exporting()) {
        emit exportFinished(false, false, QString(), tr("Stream loader is busy"));
        return;
    }
    if (!valid_) {
        emit exportFinished(false, false, QString(), tr("No stream data available to export"));
        return;
    }
    if (path.trimmed().isEmpty()) {
        emit exportFinished(false, false, QString(), tr("Enter a destination file path"));
        return;
    }
    const QString targetPath = PathUtils::resolvePath(path);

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
    req.subStreamIndex = hasSubStream_ ? subStreamId_ : -1;
    req.protocol = proto_;
    req.direction = direction_;
    req.format = format_;
    req.maxLines = maxLines_;
    worker_.requestExportStream(req, targetPath, allowOverwrite);
}

void FollowStreamModel::applyExportResult(const FollowExportResult &result)
{
    const QString message = result.ok ? result.message : result.error;
    if (result.ok && !message.isEmpty()) {
        setStatusMessage(message);
        emit reportMessage(message);
    } else if (!result.exists && !message.isEmpty()) {
        setStatusMessage(message);
    }
    emit exportFinished(result.ok, result.exists, result.path, message);
}

void FollowStreamModel::close()
{
    const MetadataSnapshot before = captureMetadata();
    active_ = false;
    liveRefreshTimer_.stop();
    worker_.closeFollowStream();
    const int oldCount = static_cast<int>(lines_.size());
    const bool hadSearch = !searchQuery_.isEmpty() || !searchMatchRows_.isEmpty() || currentSearchIdx_ != -1;
    const bool hadStatus = !statusMessage_.isEmpty();

    beginResetModel();
    lines_.clear();
    searchQuery_.clear();
    searchMatchRows_.clear();
    currentSearchIdx_ = -1;
    availableProtocols_.clear();
    packetStreams_.clear();
    requestedProtocol_.clear();
    requestedStreamIndex_ = -1;
    requestedSubStreamIndex_ = -1;
    proto_.clear();
    filter_.clear();
    streamId_ = 0;
    streamCount_ = 0;
    hasSubStream_ = false;
    subStreamId_ = 0;
    canPrevSubStream_ = false;
    canNextSubStream_ = false;
    prevSubStreamId_ = 0;
    nextSubStreamId_ = 0;
    clientEndpoint_.clear();
    serverEndpoint_.clear();
    clientBytes_ = 0;
    serverBytes_ = 0;
    totalBytes_ = 0;
    errorMessage_.clear();
    statusMessage_.clear();
    loadingMoreStatus_ = false;
    direction_ = Ptyshark::FollowDirection::Both;
    format_ = Ptyshark::FollowFormat::Ascii;
    valid_ = false;
    truncated_ = false;
    maxLines_ = FollowProtocol::kDefaultPreviewLines;
    endResetModel();

    if (oldCount != 0) {
        emit countChanged();
    }
    if (hadSearch) {
        emit searchChanged();
    }
    if (hadStatus) {
        emit statusMessageChanged();
    }
    emitMetadataDiffs(before);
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
    req.subStreamIndex = requestedSubStreamIndex_;
    req.protocol = requestedProtocol_;
    req.direction = direction_;
    req.format = format_;
    req.maxLines = maxLines_;
    req.updateMode = mode;
    worker_.requestFollowStream(req);
}

void FollowStreamModel::setLines(const QVector<FollowStreamLine> &nextLines, UpdateStrategy strategy)
{
    const int oldCount = static_cast<int>(lines_.size());
    const int newCount = static_cast<int>(nextLines.size());

    if (strategy == UpdateStrategy::IncrementalAppend && oldCount > 0 && newCount >= oldCount) {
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
                // Const .at(i) avoids detaching shared nextLines storage.
                lines_.push_back(nextLines.at(i));
            }
            endInsertRows();
            if (!searchQuery_.isEmpty()) {
                appendSearchMatchesFrom(oldCount);
            }
            emit countChanged();
            return;
        }
    }

    const bool hadSearchMatches = !searchMatchRows_.isEmpty() || currentSearchIdx_ != -1;
    beginResetModel();
    lines_ = nextLines;
    searchMatchRows_.clear();
    currentSearchIdx_ = -1;
    if (valid_ && !searchQuery_.isEmpty()) {
        recomputeSearchMatches(false);
    }
    endResetModel();

    if (hadSearchMatches || !searchMatchRows_.isEmpty() || !searchQuery_.isEmpty()) {
        emit searchChanged();
    }
    if (newCount != oldCount) {
        emit countChanged();
    }
}

void FollowStreamModel::appendSearchMatchesFrom(int startRow)
{
    if (!valid_ || searchQuery_.isEmpty() || startRow < 0 || startRow >= lines_.size()) {
        return;
    }
    const qsizetype prevSize = searchMatchRows_.size();
    const bool hadCurrent = (currentSearchIdx_ >= 0);
    int firstNewRow = -1;
    int lastNewRow = -1;
    for (int i = startRow; i < lines_.size(); ++i) {
        if (lines_.at(i).text.contains(searchQuery_, Qt::CaseInsensitive)) {
            searchMatchRows_.append(i);
            if (firstNewRow < 0) {
                firstNewRow = i;
            }
            lastNewRow = i;
        }
    }
    if (searchMatchRows_.size() == prevSize) {
        return;
    }
    if (!hadCurrent && !searchMatchRows_.isEmpty()) {
        currentSearchIdx_ = 0;
    }
    emit dataChanged(index(firstNewRow, 0), index(lastNewRow, 0),
                     {static_cast<int>(Role::IsSearchMatch), static_cast<int>(Role::IsCurrentSearchMatch)});
    emit searchChanged();
}

void FollowStreamModel::recomputeSearchMatches(bool emitRowChange)
{
    const bool hadMatches = !searchMatchRows_.isEmpty();
    const int prevMatchRow = (currentSearchIdx_ >= 0 && currentSearchIdx_ < searchMatchRows_.size())
                                 ? searchMatchRows_.at(currentSearchIdx_)
                                 : -1;
    searchMatchRows_.clear();
    currentSearchIdx_ = -1;

    if (valid_ && !searchQuery_.isEmpty()) {
        for (int i = 0; i < lines_.size(); ++i) {
            if (lines_.at(i).text.contains(searchQuery_, Qt::CaseInsensitive)) {
                searchMatchRows_.append(i);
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
    if (emitRowChange) {
        emit searchChanged();
    }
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

void FollowStreamModel::applyPayload(const FollowStreamPayload &data)
{
    const int prevCount = static_cast<int>(lines_.size());
    const MetadataSnapshot before = captureMetadata();

    if (data.valid) {
        const QString newProto = data.proto;
        const qint64 newStreamId = data.streamId;
        const bool isSameStream = valid_ && proto_ == newProto && streamId_ == newStreamId &&
                                  hasSubStream_ == data.hasSubStream && subStreamId_ == data.subStreamId &&
                                  loadedDirection_ == direction_ && loadedFormat_ == format_;

        valid_ = true;
        errorMessage_.clear();
        proto_ = newProto;
        streamId_ = newStreamId;
        requestedStreamIndex_ = newStreamId;
        streamCount_ = data.streamCount;
        hasSubStream_ = data.hasSubStream;
        subStreamId_ = data.subStreamId;
        canPrevSubStream_ = data.canPrevSubStream;
        canNextSubStream_ = data.canNextSubStream;
        prevSubStreamId_ = data.prevSubStreamId;
        nextSubStreamId_ = data.nextSubStreamId;
        requestedSubStreamIndex_ = data.hasSubStream ? data.subStreamId : -1;
        filter_ = data.filter;
        clientEndpoint_ = data.clientEndpoint;
        serverEndpoint_ = data.serverEndpoint;
        clientBytes_ = data.clientBytes;
        serverBytes_ = data.serverBytes;
        totalBytes_ = data.totalBytes;
        truncated_ = data.truncated;
        if (data.maxLines > 0) {
            maxLines_ = data.maxLines;
        }
        loadedDirection_ = direction_;
        loadedFormat_ = format_;

        setLines(data.lines, isSameStream ? UpdateStrategy::IncrementalAppend : UpdateStrategy::Reset);
        if (!searchQuery_.isEmpty()) {
            if (searchMatchRows_.isEmpty()) {
                setStatusMessage(tr("No matches for \"%1\"").arg(searchQuery_));
            } else {
                setStatusMessage(tr("Match %1/%2").arg(currentSearchMatch()).arg(searchMatchCount()));
            }
        } else if (loadingMoreStatus_) {
            setStatusMessage(QString());
        }
        emitMetadataDiffs(before);
        emit streamUpdated(isSameStream, prevCount, static_cast<int>(lines_.size()));
        return;
    }

    const bool isLiveUpdate = data.isLiveUpdate;
    const QString error = data.error;
    if (isLiveUpdate && valid_) {
        if (!error.isEmpty()) {
            setStatusMessage(error);
        }
        return;
    }

    const qint64 errStreamId = data.streamId;
    if (!valid_ || errStreamId < 0 || requestedStreamIndex_ == errStreamId) {
        valid_ = false;
        truncated_ = false;
        hasSubStream_ = false;
        subStreamId_ = 0;
        canPrevSubStream_ = false;
        canNextSubStream_ = false;
        prevSubStreamId_ = 0;
        nextSubStreamId_ = 0;
        proto_.clear();
        filter_.clear();
        clientEndpoint_.clear();
        serverEndpoint_.clear();
        clientBytes_ = 0;
        serverBytes_ = 0;
        totalBytes_ = 0;
        errorMessage_ = error.isEmpty() ? tr("No stream data available for selected packet") : error;

        setLines({}, UpdateStrategy::Reset);
        emitMetadataDiffs(before);
        emit streamUpdated(false, prevCount, 0);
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
