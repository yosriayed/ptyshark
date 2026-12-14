// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include "wstui_types.h"

class PacketListModel;
class PacketListRecord;

class TuiPacketColorizer : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TuiPacketColorizer)

public:
    explicit TuiPacketColorizer(QObject *parent = nullptr);
    ~TuiPacketColorizer() override;

    void attach(PacketListModel *model);
    void detach();

    Wstui::ColorMode colorMode() const { return color_mode_; }
    void setColorMode(Wstui::ColorMode mode);
    void nextColorMode();
    void prevColorMode();
    QString colorModeName() const;

    QVariant styleData(const PacketListRecord *record, int column, int role) const;

signals:
    void colorModeChanged();

private:
    QPointer<PacketListModel> model_;
    Wstui::ColorMode color_mode_ = Wstui::ColorMode::Dark;
    QString marked_bg_;
    QString marked_fg_;
    QString ignored_bg_;
    QString ignored_fg_;
};
