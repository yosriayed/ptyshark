// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QVariantMap>

#include <epan/epan_dissect.h>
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
        DataSourceIndex = Qt::UserRole + 3,
        FieldAbbrev = Qt::UserRole + 4,
        FieldFilterExpr = Qt::UserRole + 5,
        FieldValue = Qt::UserRole + 6,
        HasChildren = Qt::UserRole + 7,
        ModelIndex = Qt::UserRole + 8,
    };
    Q_ENUM(ProtoTreeRole)

    explicit TuiProtoTreeModel(QObject *parent = nullptr);

    QHash<int, QByteArray> roleNames() const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariantMap fieldActionInfo(const QModelIndex &index) const;

    void setRootNode(proto_node *root_node, epan_dissect_t *edt = nullptr);
    tvbuff_t *primaryDataSource() const { return primary_ds_; }
    epan_dissect_t *dissectInfo() const { return edt_; }

private:
    epan_dissect_t *edt_ = nullptr;
    tvbuff_t *primary_tvb_ = nullptr;
    tvbuff_t *primary_ds_ = nullptr;
    epan_dissect_t *pending_edt_ = nullptr;
    bool has_pending_edt_ = false;
};
