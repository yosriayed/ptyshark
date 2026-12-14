// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <cstdint>

#include "core/wstui_types.h"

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

    Wstui::ThemeId theme() const { return theme_; }
    void setTheme(Wstui::ThemeId theme);

    QVariant styleData(const PacketListRecord *record, int column, int role) const;

signals:
    void colorModeChanged();

private:
    struct CachedStyle {
        QVariant bg;
        QVariant fg;
    };

    void updateThemeRowStyles();
    const CachedStyle &resolveFilterStyle(uint64_t key, int bgR, int bgG, int bgB, int fgR, int fgG, int fgB) const;

    QPointer<PacketListModel> model_;
    Wstui::ColorMode color_mode_ = Wstui::ColorMode::Auto;
    Wstui::ThemeId theme_ = Wstui::ThemeId::WiresharkDark;
    QVariant marked_bg_;
    QVariant marked_fg_;
    QVariant ignored_bg_;
    QVariant ignored_fg_;
    mutable QHash<uint64_t, CachedStyle> color_cache_;
};
