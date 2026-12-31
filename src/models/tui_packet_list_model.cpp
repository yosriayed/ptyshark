/* tui_packet_list_model.cpp
 *
 * Thin TUI adapter around the shared Qt6::Core PacketListModel that wires
 * TuiPacketColorizer as its ItemTheme and applies pair-aware color filter
 * styling for Dark, Text, and Terminal ANSI modes.
 *
 * Wireshark - Network traffic analyzer
 * By Gerald Combs <gerald@wireshark.org>
 * Copyright 1998 Gerald Combs
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include "models/tui_packet_list_model.h"

#include "models/tui_packet_colorizer.h"

#include <ui/qt/core/packet_list_record.h>

TuiPacketListModel::TuiPacketListModel(QObject *parent, capture_file *cf) : PacketListModel(parent, cf) {}

void TuiPacketListModel::setColorizer(TuiPacketColorizer *colorizer)
{
    colorizer_ = colorizer;
    setTheme(colorizer);
}

QVariant TuiPacketListModel::data(const QModelIndex &index, int role) const
{
    if (colorizer_ && index.isValid() && !index.parent().isValid() && index.row() >= 0 && index.row() < rowCount() &&
        index.column() >= 0 && index.column() < columnCount() &&
        (role == Qt::BackgroundRole || role == Qt::ForegroundRole)) {
        const PacketListRecord *record = physicalRecordAt(index.row());
        const frame_data *fdata = record ? record->frameData() : nullptr;
        if (fdata && !fdata->ignored && !fdata->marked) {
            return colorizer_->styleData(record, index.column(), role);
        }
    }
    return PacketListModel::data(index, role);
}
