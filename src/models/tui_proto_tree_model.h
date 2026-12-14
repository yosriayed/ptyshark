// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <epan/tvbuff.h>
#include <ui/qt/models/proto_tree_model.h>

class TuiProtoTreeModel : public ProtoTreeModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TuiProtoTreeModel)

public:
    enum class ProtoTreeRole : int {
        FieldStart = Qt::UserRole + 1,
        FieldLength = Qt::UserRole + 2,
    };
    Q_ENUM(ProtoTreeRole)

    explicit TuiProtoTreeModel(QObject *parent = nullptr);

    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    void setRootNode(proto_node *root_node, tvbuff_t *primary_tvb = nullptr);
    tvbuff_t *primaryDataSource() const { return primary_ds_; }

private:
    tvbuff_t *primary_tvb_ = nullptr;
    tvbuff_t *primary_ds_ = nullptr;
    tvbuff_t *pending_primary_tvb_ = nullptr;
    bool has_pending_primary_tvb_ = false;
};
