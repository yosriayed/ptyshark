// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QPersistentModelIndex>
#include <QString>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <epan/epan_dissect.h>
#include <epan/proto.h>
#include <ui/qt/core/proto_tree_model.h>

struct FieldByteRange {
    int start = -1;
    int length = 0;
};

struct FieldActionInfo {
    Q_GADGET
    QML_VALUE_TYPE(fieldActionInfo)

    Q_PROPERTY(bool valid READ isValid CONSTANT FINAL)
    Q_PROPERTY(QString label MEMBER label CONSTANT FINAL)
    Q_PROPERTY(QString abbrev MEMBER abbrev CONSTANT FINAL)
    Q_PROPERTY(QString filterExpr MEMBER filterExpr CONSTANT FINAL)
    Q_PROPERTY(QString value MEMBER value CONSTANT FINAL)

public:
    QString label;
    QString abbrev;
    QString filterExpr;
    QString value;

    bool isValid() const { return !label.isEmpty() || !filterExpr.isEmpty() || !value.isEmpty(); }
};

struct FieldHighlightRange {
    Q_GADGET
    QML_VALUE_TYPE(fieldHighlightRange)

    Q_PROPERTY(bool valid READ isValid CONSTANT FINAL)
    Q_PROPERTY(int fieldStart MEMBER fieldStart CONSTANT FINAL)
    Q_PROPERTY(int fieldLength MEMBER fieldLength CONSTANT FINAL)
    Q_PROPERTY(int dataSourceIndex MEMBER dataSourceIndex CONSTANT FINAL)

public:
    int fieldStart = -1;
    int fieldLength = 0;
    int dataSourceIndex = -1;

    bool isValid() const { return fieldStart >= 0 && fieldLength > 0; }
};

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
    FieldActionInfo fieldActionInfo(const QModelIndex &index) const;
    FieldHighlightRange fieldHighlightRange(const QModelIndex &index) const;

    static QModelIndex unwrapIndex(const QVariant &value);
    static FieldByteRange resolveFieldByteRange(const field_info *fi);

    using ProtoTreeModel::setRootNode;
    void setDissectionRoot(proto_node *root_node, epan_dissect_t *edt = nullptr);

private:
    bool isValidOwnedIndex(const QModelIndex &index) const;

    epan_dissect_t *edt_ = nullptr;
    epan_dissect_t *pending_edt_ = nullptr;
    bool has_pending_edt_ = false;
};
