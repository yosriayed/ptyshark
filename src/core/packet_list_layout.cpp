// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "core/packet_list_layout.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <algorithm>

#include <epan/column.h>

namespace PacketListLayout
{

QVariantList columnsForLayout(const QAbstractItemModel &packets, int width, int sortColumn, int sortOrder)
{
    QVariantList columns;
    int remaining = width;
    int infoColumn = -1;
    const int colCount = packets.columnCount();
    columns.reserve(colCount);
    for (int col = 0; col < colCount; ++col) {
        const int format = get_column_format(col);
        int cells = 10;
        switch (format) {
        case COL_NUMBER:
        case COL_NUMBER_DIS:
            cells = 7;
            break;
        case COL_DEF_SRC:
        case COL_DEF_DST:
            cells = 16;
            break;
        case COL_PROTOCOL:
            cells = 11; // fits "Protocol ▲" (10 chars) + 1 rightPadding
            break;
        case COL_PACKET_LENGTH:
            cells = 9; // fits "Length ▲" (8 chars) + 1 rightPadding
            break;
        case COL_INFO:
            cells = 0;
            infoColumn = col;
            break;
        case COL_TAG:
        case COL_DELTA_TIME:
        case COL_DELTA_TIME_DIS:
            cells = width < 138 ? 0 : 10;
            break;
        default:
            break;
        }
        QString title = packets.headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
        if (col == sortColumn) {
            title += (sortOrder == static_cast<int>(Qt::DescendingOrder)) ? QStringLiteral(" ▼") : QStringLiteral(" ▲");
            if (col != infoColumn && cells > 0) {
                cells = (std::max)(cells, static_cast<int>(title.size()) + 1);
            }
        }
        remaining -= cells;
        columns.append(QVariantMap{
            {QStringLiteral("title"), title},
            {QStringLiteral("width"), cells},
            {QStringLiteral("leftPadding"), 0},
            {QStringLiteral("rightPadding"), 1},
        });
    }
    if (infoColumn >= 0) {
        auto info = columns[infoColumn].toMap();
        info[QStringLiteral("width")] = (std::max)(8, remaining);
        columns[infoColumn] = info;
    }
    return columns;
}

QString buildPresetLayoutJson(Ptyshark::LayoutPreset preset, bool wide, const QStringList &collapsedIds,
                              const QString &activeId)
{
    const auto makeLeaf = [&collapsedIds](const QString &id) -> QJsonObject {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("leaf")},
            {QStringLiteral("panes"), QJsonArray{id}},
            {QStringLiteral("currentPaneId"), id},
            {QStringLiteral("tabBarPolicy"), QStringLiteral("auto")},
            {QStringLiteral("collapsed"), collapsedIds.contains(id)},
        };
    };

    const auto makeSplit = [](const QString &orientation, double ratio, bool ratioUserSet, const QJsonObject &first,
                              const QJsonObject &second) -> QJsonObject {
        return QJsonObject{
            {QStringLiteral("type"), QStringLiteral("split")},
            {QStringLiteral("orientation"), orientation},
            {QStringLiteral("ratio"), ratio},
            {QStringLiteral("ratioUserSet"), ratioUserSet},
            {QStringLiteral("first"), first},
            {QStringLiteral("second"), second},
        };
    };

    const QString packetsId = QStringLiteral("packets");
    const QString detailsId = QStringLiteral("details");
    const QString bytesId = QStringLiteral("bytes");

    QJsonObject tree;
    switch (preset) {
    case Ptyshark::LayoutPreset::Columns:
        tree = makeSplit(QStringLiteral("horizontal"), 0.42, true, makeLeaf(packetsId),
                         makeSplit(QStringLiteral("horizontal"), 0.48, true, makeLeaf(detailsId), makeLeaf(bytesId)));
        break;
    case Ptyshark::LayoutPreset::Stacked:
        tree = makeSplit(QStringLiteral("vertical"), 0.46, true, makeLeaf(packetsId),
                         makeSplit(QStringLiteral("vertical"), 0.5, false, makeLeaf(detailsId), makeLeaf(bytesId)));
        break;
    case Ptyshark::LayoutPreset::Tabbed: {
        const QJsonObject inspectLeaf{
            {QStringLiteral("type"), QStringLiteral("leaf")},
            {QStringLiteral("groupId"), QStringLiteral("inspectGroup")},
            {QStringLiteral("panes"), QJsonArray{detailsId, bytesId}},
            {QStringLiteral("currentPaneId"), (activeId == bytesId) ? bytesId : detailsId},
            {QStringLiteral("tabBarPolicy"), QStringLiteral("always")},
            {QStringLiteral("collapsed"), false},
        };
        tree = makeSplit(QStringLiteral("vertical"), 0.52, true, makeLeaf(packetsId), inspectLeaf);
        break;
    }
    case Ptyshark::LayoutPreset::Auto:
    case Ptyshark::LayoutPreset::Custom:
        tree = makeSplit(QStringLiteral("vertical"), 0.48, true, makeLeaf(packetsId),
                         makeSplit(wide ? QStringLiteral("horizontal") : QStringLiteral("vertical"), 0.5, false,
                                   makeLeaf(detailsId), makeLeaf(bytesId)));
        break;
    }

    const QJsonObject root{
        {QStringLiteral("version"), 1},
        {QStringLiteral("activePaneId"), activeId.isEmpty() ? packetsId : activeId},
        {QStringLiteral("zoomedPaneId"), QString()},
        {QStringLiteral("root"), tree},
    };
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

QString wrapLayoutWithPane(const QString &baseLayoutJson, const QString &paneId, double topRatio,
                           const QString &activeId)
{
    if (paneId.isEmpty()) {
        return baseLayoutJson;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(baseLayoutJson.toUtf8());
    if (!doc.isObject()) {
        return baseLayoutJson;
    }
    QJsonObject obj = doc.object();
    const QJsonValue baseRootVal = obj.value(QStringLiteral("root"));
    if (!baseRootVal.isObject()) {
        return baseLayoutJson;
    }
    const QJsonObject extraLeaf{
        {QStringLiteral("type"), QStringLiteral("leaf")},
        {QStringLiteral("panes"), QJsonArray{paneId}},
        {QStringLiteral("currentPaneId"), paneId},
        {QStringLiteral("tabBarPolicy"), QStringLiteral("auto")},
        {QStringLiteral("collapsed"), false},
    };
    const double clampedRatio = std::clamp(topRatio, 0.25, 0.85);
    const QJsonObject wrappedRoot{
        {QStringLiteral("type"), QStringLiteral("split")}, {QStringLiteral("orientation"), QStringLiteral("vertical")},
        {QStringLiteral("ratio"), clampedRatio},           {QStringLiteral("ratioUserSet"), true},
        {QStringLiteral("first"), baseRootVal.toObject()}, {QStringLiteral("second"), extraLeaf},
    };
    obj[QStringLiteral("root")] = wrappedRoot;
    if (!activeId.isEmpty()) {
        obj[QStringLiteral("activePaneId")] = activeId;
    }
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

} // namespace PacketListLayout
