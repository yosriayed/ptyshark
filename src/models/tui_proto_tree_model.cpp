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

#include "models/tui_proto_tree_model.h"

#include <ui/qt/utils/proto_node.h>

TuiProtoTreeModel::TuiProtoTreeModel(QObject *parent) : ProtoTreeModel(parent)
{
    connect(this, &QAbstractItemModel::modelReset, this, [this]() {
        primary_tvb_ = has_pending_primary_tvb_ ? pending_primary_tvb_ : nullptr;
        primary_ds_ = primary_tvb_ ? tvb_get_ds_tvb(primary_tvb_) : nullptr;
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
        if (!index_node || !index_node->isValid()) {
            return role == fieldStartRole ? -1 : 0;
        }
        proto_node *pnode = index_node->protoNode();
        field_info *fi = pnode ? pnode->finfo : nullptr;
        if (!fi || !fi->hfinfo || !fi->ds_tvb) {
            return role == fieldStartRole ? -1 : 0;
        }
        const bool hasLabel = (fi->hfinfo->blurb != nullptr && fi->hfinfo->blurb[0] != '\0') ||
                              (fi->hfinfo->name != nullptr && fi->hfinfo->name[0] != '\0');
        if (!hasLabel) {
            return role == fieldStartRole ? -1 : 0;
        }
        if (primary_ds_ && fi->ds_tvb != primary_ds_) {
            return role == fieldStartRole ? -1 : 0;
        }

        const unsigned tvbLen = tvb_captured_length(fi->ds_tvb);
        int start = fi->start;
        int length = fi->length;
        if (start >= 0 && static_cast<unsigned>(start) >= tvbLen) {
            if (fi->appendix_length > 0 && static_cast<unsigned>(fi->appendix_start) < tvbLen) {
                start = static_cast<int>(fi->appendix_start);
                length = static_cast<int>(fi->appendix_length);
            }
        }
        return role == fieldStartRole ? start : length;
    }

    return ProtoTreeModel::data(index, role);
}

void TuiProtoTreeModel::setRootNode(proto_node *root_node, tvbuff_t *primary_tvb)
{
    pending_primary_tvb_ = primary_tvb;
    has_pending_primary_tvb_ = true;
    ProtoTreeModel::setRootNode(root_node);
}
