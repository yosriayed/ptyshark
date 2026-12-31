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

#include <epan/ftypes/ftypes.h>
#include <epan/packet.h>
#include <epan/proto.h>
#include <epan/tvbuff.h>
#include <ui/qt/core/proto_node.h>
#include <wsutil/wmem/wmem.h>

TuiProtoTreeModel::TuiProtoTreeModel(QObject *parent) : ProtoTreeModel(parent)
{
    connect(this, &QAbstractItemModel::modelReset, this, [this]() {
        edt_ = has_pending_edt_ ? pending_edt_ : nullptr;
        pending_edt_ = nullptr;
        has_pending_edt_ = false;
    });
}

bool TuiProtoTreeModel::isValidOwnedIndex(const QModelIndex &index) const
{
    return index.isValid() && index.model() == this && index.column() == 0;
}

QModelIndex TuiProtoTreeModel::unwrapIndex(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QPersistentModelIndex>()) {
        const auto persistent = value.value<QPersistentModelIndex>();
        return persistent.isValid() ? QModelIndex(persistent) : QModelIndex();
    }
    if (value.canConvert<QModelIndex>()) {
        return value.toModelIndex();
    }
    return QModelIndex();
}

FieldByteRange TuiProtoTreeModel::resolveFieldByteRange(const field_info *fi)
{
    if (!fi || !fi->ds_tvb) {
        return {};
    }
    const unsigned tvbLen = tvb_captured_length(fi->ds_tvb);
    int start = fi->start;
    int length = fi->length;
    if (start >= 0 && static_cast<unsigned>(start) >= tvbLen) {
        if (fi->appendix_length > 0 && static_cast<unsigned>(fi->appendix_start) < tvbLen) {
            start = static_cast<int>(fi->appendix_start);
            length = static_cast<int>(fi->appendix_length);
        } else {
            return {};
        }
    }
    if (start < 0 || length <= 0) {
        return {};
    }
    return FieldByteRange{start, length};
}

QHash<int, QByteArray> TuiProtoTreeModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = [this]() {
        QHash<int, QByteArray> r = ProtoTreeModel::roleNames();
        // Keep expensive per-node roles (FieldStart, FieldLength, DataSourceIndex,
        // FieldAbbrev, FieldFilterExpr, FieldValue) out of roleNames() so TreeView
        // does not compute them for every visible row; fieldHighlightRange() and
        // fieldActionInfo() fetch them on demand for the focused node.
        r[static_cast<int>(ProtoTreeRole::HasChildren)] = "hasChildren";
        r[static_cast<int>(ProtoTreeRole::ModelIndex)] = "modelIndex";
        return r;
    }();
    return roles;
}

FieldActionInfo TuiProtoTreeModel::fieldActionInfo(const QModelIndex &index) const
{
    FieldActionInfo info;
    if (!isValidOwnedIndex(index)) {
        return info;
    }
    ProtoNode *node = protoNodeFromIndex(index);
    if (!node || !node->isValid()) {
        return info;
    }
    info.label = ProtoTreeModel::data(index, Qt::DisplayRole).toString();
    info.abbrev = data(index, static_cast<int>(ProtoTreeRole::FieldAbbrev)).toString();
    info.filterExpr = data(index, static_cast<int>(ProtoTreeRole::FieldFilterExpr)).toString();
    info.value = data(index, static_cast<int>(ProtoTreeRole::FieldValue)).toString();
    return info;
}

FieldHighlightRange TuiProtoTreeModel::fieldHighlightRange(const QModelIndex &index) const
{
    FieldHighlightRange info;
    if (!isValidOwnedIndex(index)) {
        return info;
    }
    ProtoNode *node = protoNodeFromIndex(index);
    if (!node || !node->isValid()) {
        return info;
    }
    proto_node *pnode = node->protoNode();
    field_info *fi = pnode ? pnode->finfo : nullptr;
    if (!fi || !fi->hfinfo || !fi->ds_tvb) {
        return info;
    }
    const bool hasLabel = (fi->hfinfo->blurb != nullptr && fi->hfinfo->blurb[0] != '\0') ||
                          (fi->hfinfo->name != nullptr && fi->hfinfo->name[0] != '\0');
    if (!hasLabel) {
        return info;
    }
    const FieldByteRange range = resolveFieldByteRange(fi);
    int dsIndex = -1;
    if (edt_) {
        tvbuff_t *dsTvb = tvb_get_ds_tvb(fi->ds_tvb);
        const int32_t dsIdx = get_data_source_index_by_tvb(&edt_->pi, dsTvb ? dsTvb : fi->ds_tvb);
        dsIndex = (dsIdx >= 0) ? static_cast<int>(dsIdx) : -1;
    }
    info.fieldStart = range.start;
    info.fieldLength = range.length;
    info.dataSourceIndex = dsIndex;
    return info;
}

QVariant TuiProtoTreeModel::data(const QModelIndex &index, int role) const
{
    if (!isValidOwnedIndex(index)) {
        return QVariant();
    }

    if (role == static_cast<int>(ProtoTreeRole::HasChildren)) {
        ProtoNode *index_node = protoNodeFromIndex(index);
        if (!index_node || !index_node->isValid()) {
            return false;
        }
        return rowCount(index) > 0;
    }
    if (role == static_cast<int>(ProtoTreeRole::ModelIndex)) {
        // Use QPersistentModelIndex so stale JS references are automatically
        // invalidated on modelReset rather than dereferencing freed ProtoNode*.
        return QVariant::fromValue(QPersistentModelIndex(index));
    }

    const int fieldStartRole = static_cast<int>(ProtoTreeRole::FieldStart);
    const int fieldLengthRole = static_cast<int>(ProtoTreeRole::FieldLength);
    const int dataSourceIndexRole = static_cast<int>(ProtoTreeRole::DataSourceIndex);
    const int fieldAbbrevRole = static_cast<int>(ProtoTreeRole::FieldAbbrev);
    const int fieldFilterExprRole = static_cast<int>(ProtoTreeRole::FieldFilterExpr);
    const int fieldValueRole = static_cast<int>(ProtoTreeRole::FieldValue);

    if (role == fieldStartRole || role == fieldLengthRole || role == dataSourceIndexRole || role == fieldAbbrevRole ||
        role == fieldFilterExprRole || role == fieldValueRole) {
        ProtoNode *index_node = protoNodeFromIndex(index);
        if (!index_node || !index_node->isValid()) {
            if (role == fieldStartRole || role == dataSourceIndexRole) {
                return -1;
            }
            if (role == fieldLengthRole) {
                return 0;
            }
            return QString();
        }
        proto_node *pnode = index_node->protoNode();
        field_info *fi = pnode ? pnode->finfo : nullptr;
        if (!fi || !fi->hfinfo) {
            if (role == fieldStartRole || role == dataSourceIndexRole) {
                return -1;
            }
            if (role == fieldLengthRole) {
                return 0;
            }
            return QString();
        }

        if (role == fieldAbbrevRole) {
            return fi->hfinfo->abbrev ? QString::fromUtf8(fi->hfinfo->abbrev) : QString();
        }

        if (role == fieldFilterExprRole) {
            if (!edt_) {
                return QString();
            }
            char *expr = proto_construct_match_selected_string(fi, edt_);
            if (!expr) {
                return QString();
            }
            QString result = QString::fromUtf8(expr);
            wmem_free(nullptr, expr);
            return result;
        }

        if (role == fieldValueRole) {
            if (fi->value) {
                char *repr = fvalue_to_string_repr(nullptr, fi->value, FTREPR_DISPLAY, fi->hfinfo->display);
                if (repr) {
                    QString result = QString::fromUtf8(repr);
                    wmem_free(nullptr, repr);
                    if (!result.isEmpty()) {
                        return result;
                    }
                }
            }
            return ProtoTreeModel::data(index, Qt::DisplayRole).toString();
        }

        if (!fi->ds_tvb) {
            if (role == fieldStartRole || role == dataSourceIndexRole) {
                return -1;
            }
            return 0;
        }

        const bool hasLabel = (fi->hfinfo->blurb != nullptr && fi->hfinfo->blurb[0] != '\0') ||
                              (fi->hfinfo->name != nullptr && fi->hfinfo->name[0] != '\0');
        if (!hasLabel) {
            if (role == fieldStartRole || role == dataSourceIndexRole) {
                return -1;
            }
            return 0;
        }

        if (role == dataSourceIndexRole) {
            if (!edt_) {
                return -1;
            }
            tvbuff_t *dsTvb = tvb_get_ds_tvb(fi->ds_tvb);
            const int32_t dsIdx = get_data_source_index_by_tvb(&edt_->pi, dsTvb ? dsTvb : fi->ds_tvb);
            return dsIdx >= 0 ? static_cast<int>(dsIdx) : -1;
        }

        const FieldByteRange range = resolveFieldByteRange(fi);
        return role == fieldStartRole ? range.start : range.length;
    }

    return ProtoTreeModel::data(index, role);
}

void TuiProtoTreeModel::setDissectionRoot(proto_node *root_node, epan_dissect_t *edt)
{
    pending_edt_ = root_node ? edt : nullptr;
    has_pending_edt_ = true;
    ProtoTreeModel::setRootNode(root_node);
    // If ProtoTreeModel::setRootNode did not trigger modelReset (e.g. null -> null),
    // finalize edt_ immediately so pending_edt_ never lingers.
    if (has_pending_edt_) {
        edt_ = pending_edt_;
        pending_edt_ = nullptr;
        has_pending_edt_ = false;
    }
}
