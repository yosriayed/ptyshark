// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "models/interface_list_model.h"

#include <QScopeGuard>
#include <QSet>
#include <QStringList>
#include <cstring>

#include <capture/capture_ifinfo.h>
#include <ui/capture.h>
#include <ui/qt/manager/interface_statistics.h>

namespace
{

// InterfacePicker's ActivitySparkline is 14 cells wide; keeping a small bounded
// history avoids copying thousands of samples per interface on every tick.
constexpr int kSparklineHistoryCapacity = 24;

} // namespace

InterfaceListModel::InterfaceListModel(QObject *parent) : QAbstractListModel(parent) {}

void InterfaceListModel::ensureStats()
{
    if (stats_) {
        return;
    }
    stats_ = new InterfaceStatistics(this);
    stats_->setHistoryCapacity(kSparklineHistoryCapacity);
    connect(stats_, &InterfaceStatistics::statisticsUpdated, this, &InterfaceListModel::onStatisticsUpdated);
}

InterfaceListModel::~InterfaceListModel()
{
    shutdown();
}

void InterfaceListModel::shutdown()
{
    if (stats_) {
        delete stats_;
        stats_ = nullptr;
    }
}

int InterfaceListModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(entries_.size());
}

QVariant InterfaceListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.parent().isValid()) {
        return QVariant();
    }
    const int row = index.row();
    if (row < 0 || row >= entries_.size()) {
        return QVariant();
    }
    const CaptureInterfaceEntry &entry = entries_.at(row);
    switch (role) {
    case Qt::DisplayRole:
    case static_cast<int>(Role::Name):
        return entry.name;
    case static_cast<int>(Role::Description):
        return entry.description;
    case static_cast<int>(Role::Loopback):
        return entry.loopback;
    case static_cast<int>(Role::Active):
        return entry.active;
    case static_cast<int>(Role::Rate):
        return entry.rate;
    case static_cast<int>(Role::Points):
        return QVariant::fromValue(entry.points);
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> InterfaceListModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = {
        {static_cast<int>(Role::Name), "name"},         {static_cast<int>(Role::Description), "description"},
        {static_cast<int>(Role::Loopback), "loopback"}, {static_cast<int>(Role::Active), "active"},
        {static_cast<int>(Role::Rate), "rate"},         {static_cast<int>(Role::Points), "points"},
    };
    return roles;
}

void InterfaceListModel::setPickerOpen(bool open)
{
    if (pickerOpen_ == open) {
        return;
    }
    pickerOpen_ = open;
    if (pickerOpen_) {
        ensureRefreshed();
    }
    syncSamplingState();
    emit pickerOpenChanged();
}

void InterfaceListModel::ensureRefreshed()
{
    if (!discovered_) {
        refresh();
    }
}

void InterfaceListModel::setSamplingSuspended(bool suspended)
{
    if (samplingSuspended_ == suspended) {
        return;
    }
    samplingSuspended_ = suspended;
    syncSamplingState();
}

void InterfaceListModel::startStatsIfNeeded()
{
    syncSamplingState();
}

void InterfaceListModel::syncSamplingState()
{
    if (pickerOpen_ && !samplingSuspended_) {
        ensureStats();
        if (stats_->isRunning()) {
            stats_->resumeSampling();
        } else {
            stats_->start();
        }
    } else if (stats_ && stats_->isRunning()) {
        stats_->pauseSampling();
    }
}

void InterfaceListModel::setHighlightedRow(int row)
{
    if (highlightedRow_ == row) {
        return;
    }
    highlightedRow_ = row;
    emit highlightedRowChanged();
    emit highlightedSummaryChanged();
}

QString InterfaceListModel::highlightedSummary() const
{
    if (highlightedRow_ < 0 || highlightedRow_ >= entries_.size()) {
        return QString();
    }
    const CaptureInterfaceEntry &entry = entries_.at(highlightedRow_);
    if (entry.rate > 0) {
        return tr("Traffic on %1: %2 pkts/s").arg(entry.name).arg(entry.rate);
    }
    if (entry.active) {
        return tr("Active interface (%1)").arg(entry.name);
    }
    return QString();
}

QString InterfaceListModel::interfaceNameAt(int row) const
{
    if (row < 0 || row >= entries_.size()) {
        return QString();
    }
    return entries_.at(row).name;
}

QString InterfaceListModel::defaultInterfaceName() const
{
    if (!entries_.isEmpty()) {
        return entries_.first().name;
    }
    return QString();
}

void InterfaceListModel::refresh()
{
    QSet<QString> prevNames;
    prevNames.reserve(entries_.size());
    for (const CaptureInterfaceEntry &entry : entries_) {
        prevNames.insert(entry.name);
    }

    QVector<CaptureInterfaceEntry> nextEntries;
    QSet<QString> nextNames;
    QString nextError;

    int err = 0;
    char *err_str = nullptr;
    GList *if_list = capture_interface_list(&err, &err_str, nullptr);
    const auto freeErrStr = qScopeGuard([&] { g_free(err_str); });
    if (err != 0 || (err_str && err_str[0] != '\0')) {
        nextError =
            (err_str && err_str[0] != '\0') ? QString::fromUtf8(err_str) : tr("Unable to list capture interfaces");
        emit reportMessage(nextError);
    }

    if (if_list) {
        for (GList *item = if_list; item; item = g_list_next(item)) {
            auto *ifinfo = static_cast<if_info_t *>(item->data);
            if (!ifinfo || !ifinfo->name) {
                continue;
            }
            const QString name = QString::fromUtf8(ifinfo->name);
            QString desc;
            if (ifinfo->friendly_name && std::strlen(ifinfo->friendly_name) > 0) {
                desc = QString::fromUtf8(ifinfo->friendly_name);
            } else if (ifinfo->vendor_description && std::strlen(ifinfo->vendor_description) > 0) {
                desc = QString::fromUtf8(ifinfo->vendor_description);
            } else {
                desc = name;
            }
            CaptureInterfaceEntry entry;
            entry.name = name;
            entry.description = desc;
            entry.loopback = ifinfo->loopback;
            if (stats_) {
                entry.active = stats_->isActive(name);
                entry.rate = stats_->rate(name);
                entry.points = stats_->pointsFor(name);
            }
            nextNames.insert(name);
            nextEntries.push_back(std::move(entry));
        }
        free_interface_list(if_list);
    }

    if (stats_) {
        QStringList vanished;
        for (const QString &oldName : prevNames) {
            if (!nextNames.contains(oldName)) {
                vanished.append(oldName);
            }
        }
        if (!vanished.isEmpty()) {
            stats_->removeInterfaces(vanished);
        }
        stats_->resetActivity();
    }

    discovered_ = true;
    const int prevCount = static_cast<int>(entries_.size());
    beginResetModel();
    entries_ = std::move(nextEntries);
    endResetModel();

    if (lastError_ != nextError) {
        lastError_ = nextError;
        emit lastErrorChanged();
    }
    if (static_cast<int>(entries_.size()) != prevCount) {
        emit countChanged();
    }
    if (entries_.isEmpty()) {
        setHighlightedRow(0);
    } else if (highlightedRow_ < 0 || highlightedRow_ >= entries_.size()) {
        setHighlightedRow(0);
    } else {
        emit highlightedSummaryChanged();
    }
}

void InterfaceListModel::onStatisticsUpdated()
{
    if (!stats_) {
        return;
    }
    bool highlightedUpdated = false;
    for (int row = 0; row < entries_.size(); ++row) {
        CaptureInterfaceEntry &entry = entries_[row];
        const bool nextActive = stats_->isActive(entry.name);
        const unsigned nextRate = stats_->rate(entry.name);
        QList<int> nextPoints = stats_->pointsFor(entry.name);

        QList<int> changedRoles;
        if (entry.active != nextActive) {
            entry.active = nextActive;
            changedRoles.append(static_cast<int>(Role::Active));
        }
        if (entry.rate != nextRate) {
            entry.rate = nextRate;
            changedRoles.append(static_cast<int>(Role::Rate));
        }
        if (entry.points != nextPoints) {
            entry.points = std::move(nextPoints);
            changedRoles.append(static_cast<int>(Role::Points));
        }
        if (!changedRoles.isEmpty()) {
            const QModelIndex idx = index(row, 0);
            emit dataChanged(idx, idx, changedRoles);
            if (row == highlightedRow_) {
                highlightedUpdated = true;
            }
        }
    }
    if (highlightedUpdated) {
        emit highlightedSummaryChanged();
    }
}
