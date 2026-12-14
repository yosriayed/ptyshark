/** @file
 *
 * Pure Qt6::Core packet list colorizer for wireshark-tui.
 * Installs a PacketListModel::StyleCallback returning "#rrggbb" strings
 * without linking Qt6::Gui or Qt6::Widgets.
 *
 * Wireshark - Network traffic analyzer
 * By Gerald Combs <gerald@wireshark.org>
 * Copyright 1998 Gerald Combs
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef TUI_PACKET_COLORIZER_H
#define TUI_PACKET_COLORIZER_H

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

class PacketListModel;
class PacketListRecord;

class TuiPacketColorizer : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TuiPacketColorizer)

public:
    enum ColorMode {
        ColorDark = 0,
        ColorText = 1,
        ColorClassic = 2,
        ColorOff = 3,
    };
    Q_ENUM(ColorMode)

    explicit TuiPacketColorizer(QObject *parent = nullptr);
    ~TuiPacketColorizer() override;

    void attach(PacketListModel *model);
    void detach();

    ColorMode colorMode() const { return color_mode_; }
    void setColorMode(ColorMode mode);
    void nextColorMode();
    QString colorModeName() const;

    QVariant styleData(const PacketListRecord *record, int column, int role) const;

signals:
    void colorModeChanged();

private:
    QPointer<PacketListModel> model_;
    ColorMode color_mode_ = ColorDark;
    QString marked_bg_;
    QString marked_fg_;
    QString ignored_bg_;
    QString ignored_fg_;
};

#endif // TUI_PACKET_COLORIZER_H
