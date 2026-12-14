/* tui_proto_tree_model.cpp
 *
 * Thin QML adapter around the shared pure-Qt6::Core ProtoTreeModel.
 *
 * Wireshark - Network traffic analyzer
 * By Gerald Combs <gerald@wireshark.org>
 * Copyright 1998 Gerald Combs
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include "tui_proto_tree_model.h"

TuiProtoTreeModel::TuiProtoTreeModel(QObject *parent) : ProtoTreeModel(parent)
{
    connect(this, &QAbstractItemModel::modelReset, this, [this]() {
        primary_tvb_ = has_pending_primary_tvb_ ? pending_primary_tvb_ : nullptr;
        pending_primary_tvb_ = nullptr;
        has_pending_primary_tvb_ = false;
    });
}

QHash<int, QByteArray> TuiProtoTreeModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = [this]() {
        QHash<int, QByteArray> r = ProtoTreeModel::roleNames();
        r[static_cast<int>(ProtoTreeRole::FieldStart)] = "fieldStart";
        r[static_cast<int>(ProtoTreeRole::FieldLength)] = "fieldLength";
        return r;
    }();
    return roles;
}

QVariant TuiProtoTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }

    const int fieldStartRole = static_cast<int>(ProtoTreeRole::FieldStart);
    const int fieldLengthRole = static_cast<int>(ProtoTreeRole::FieldLength);
    if (role == fieldStartRole || role == fieldLengthRole) {
        ProtoNode *index_node = protoNodeFromIndex(index);
        if (!index_node) {
            return role == fieldStartRole ? -1 : 0;
        }
        FieldInformation finfo(index_node);
        if (!finfo.isValid() || !finfo.fieldInfo() || !finfo.fieldInfo()->ds_tvb) {
            return role == fieldStartRole ? -1 : 0;
        }
        if (primary_tvb_) {
            tvbuff_t *primary_ds = tvb_get_ds_tvb(primary_tvb_);
            if (primary_ds && finfo.fieldInfo()->ds_tvb != primary_ds) {
                return role == fieldStartRole ? -1 : 0;
            }
        }
        return role == fieldStartRole ? static_cast<int>(finfo.position().start)
                                      : static_cast<int>(finfo.position().length);
    }

    return ProtoTreeModel::data(index, role);
}

void TuiProtoTreeModel::setRootNode(proto_node *root_node, tvbuff_t *primary_tvb)
{
    pending_primary_tvb_ = primary_tvb;
    has_pending_primary_tvb_ = true;
    ProtoTreeModel::setRootNode(root_node);
}
