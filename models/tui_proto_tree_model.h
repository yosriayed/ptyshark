/** @file
 *
 * Thin QML adapter around the shared pure-Qt6::Core ProtoTreeModel,
 * exposing fieldStart / fieldLength roles correlated with the primary
 * frame tvbuff.
 *
 * Wireshark - Network traffic analyzer
 * By Gerald Combs <gerald@wireshark.org>
 * Copyright 1998 Gerald Combs
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef TUI_PROTO_TREE_MODEL_H
#define TUI_PROTO_TREE_MODEL_H

#include <epan/tvbuff.h>
#include <ui/qt/models/proto_tree_model.h>

class TuiProtoTreeModel : public ProtoTreeModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TuiProtoTreeModel)

public:
    enum ProtoTreeRoles {
        FieldStartRole = Qt::UserRole + 1,
        FieldLengthRole = Qt::UserRole + 2,
    };
    Q_ENUM(ProtoTreeRoles)

    explicit TuiProtoTreeModel(QObject *parent = nullptr);

    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    void setRootNode(proto_node *root_node, tvbuff_t *primary_tvb = nullptr);

private:
    tvbuff_t *primary_tvb_ = nullptr;
    tvbuff_t *pending_primary_tvb_ = nullptr;
    bool has_pending_primary_tvb_ = false;
};

#endif // TUI_PROTO_TREE_MODEL_H
