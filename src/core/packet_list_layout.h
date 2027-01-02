// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QAbstractItemModel>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include "core/ptyshark_types.h"

namespace PacketListLayout
{

QVariantList columnsForLayout(const QAbstractItemModel &packets, int width, int sortColumn, int sortOrder);
QString buildPresetLayoutJson(Ptyshark::LayoutPreset preset, bool wide, const QStringList &collapsedIds,
                              const QString &activeId);
QString wrapLayoutWithPane(const QString &baseLayoutJson, const QString &paneId, double topRatio = 0.68,
                           const QString &activeId = QString());

} // namespace PacketListLayout
