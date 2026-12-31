// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <config.h>

#include <QPointer>

#include <ui/qt/core/packet_list_model.h>

class TuiPacketColorizer;

class TuiPacketListModel : public PacketListModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TuiPacketListModel)

public:
    explicit TuiPacketListModel(QObject *parent = nullptr, capture_file *cf = nullptr);

    void setColorizer(TuiPacketColorizer *colorizer);
    TuiPacketColorizer *colorizer() const { return colorizer_; }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

private:
    QPointer<TuiPacketColorizer> colorizer_;
};
