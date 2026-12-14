/* tui_packet_colorizer.cpp
 *
 * Pure Qt6::Core packet list colorizer for wireshark-tui.
 *
 * Wireshark - Network traffic analyzer
 * By Gerald Combs <gerald@wireshark.org>
 * Copyright 1998 Gerald Combs
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "config.h"

#include "tui_packet_colorizer.h"

#include <algorithm>
#include <cmath>

#include <epan/color_filters.h>
#include "ui/recent.h"
#include <ui/qt/models/packet_list_model.h>
#include <ui/qt/models/packet_list_record.h>

namespace {

struct Rgb {
    int r = 0;
    int g = 0;
    int b = 0;
    bool valid = false;

    QString toHex() const
    {
        if (!valid) {
            return QString();
        }
        return QString::asprintf("#%02x%02x%02x", r, g, b);
    }
};

void rgbToHsl(Rgb c, int &h, int &s)
{
    const double r = c.r / 255.0;
    const double g = c.g / 255.0;
    const double b = c.b / 255.0;
    const double cmax = std::max({r, g, b});
    const double cmin = std::min({r, g, b});
    const double delta = cmax - cmin;

    if (delta <= 0.0) {
        h = -1;
        s = 0;
        return;
    }

    const double l = 0.5 * (cmax + cmin);
    const double sf = (l <= 0.5) ? (delta / (cmax + cmin)) : (delta / (2.0 - cmax - cmin));

    double hf = 0.0;
    if (cmax == r) {
        hf = (g - b) / delta;
    } else if (cmax == g) {
        hf = 2.0 + (b - r) / delta;
    } else {
        hf = 4.0 + (r - g) / delta;
    }
    hf *= 60.0;
    if (hf < 0.0) {
        hf += 360.0;
    }

    // Match Qt's integer HSL quantization (hundredths of a degree / 100, 16-bit saturation >> 8).
    h = (static_cast<int>(std::lround(hf * 100.0)) % 36000) / 100;
    s = std::clamp(static_cast<int>(std::lround(sf * 65535.0)) >> 8, 0, 255);
}

Rgb hslToRgb(int h, int s, int l)
{
    const double sf = std::clamp(s, 0, 255) / 255.0;
    const double lf = std::clamp(l, 0, 255) / 255.0;
    const double c = (1.0 - std::abs(2.0 * lf - 1.0)) * sf;
    const double hNorm = std::fmod(static_cast<double>((h % 360) + 360), 360.0);
    const double h60 = hNorm / 60.0;
    const double x = c * (1.0 - std::abs(std::fmod(h60, 2.0) - 1.0));
    const double m = lf - 0.5 * c;

    double r1 = 0.0;
    double g1 = 0.0;
    double b1 = 0.0;
    if (h60 < 1.0) {
        r1 = c;
        g1 = x;
    } else if (h60 < 2.0) {
        r1 = x;
        g1 = c;
    } else if (h60 < 3.0) {
        g1 = c;
        b1 = x;
    } else if (h60 < 4.0) {
        g1 = x;
        b1 = c;
    } else if (h60 < 5.0) {
        r1 = x;
        b1 = c;
    } else {
        r1 = c;
        b1 = x;
    }

    return Rgb{
        std::clamp(static_cast<int>(std::lround((r1 + m) * 255.0)), 0, 255),
        std::clamp(static_cast<int>(std::lround((g1 + m) * 255.0)), 0, 255),
        std::clamp(static_cast<int>(std::lround((b1 + m) * 255.0)), 0, 255),
        true
    };
}

void adaptColorsForDarkMode(Rgb orig_bg, Rgb orig_fg,
                            TuiPacketColorizer::ColorMode mode,
                            Rgb &out_bg, Rgb &out_fg)
{
    if (mode == TuiPacketColorizer::ColorOff) {
        out_bg = Rgb{};
        out_fg = Rgb{};
        return;
    }

    if (mode == TuiPacketColorizer::ColorClassic) {
        out_bg = orig_bg;
        out_fg = orig_fg;
        return;
    }

    if (!orig_bg.valid) {
        out_bg = Rgb{};
        out_fg = orig_fg;
        return;
    }

    // Relative luminance of orig_bg (0.0 to 1.0)
    const double bg_lum = 0.2126 * (orig_bg.r / 255.0) +
                          0.7152 * (orig_bg.g / 255.0) +
                          0.0722 * (orig_bg.b / 255.0);

    // Preserve dark alert backgrounds (e.g. Bad TCP, ICMP errors, TCP RST)
    if (bg_lum <= 0.40) {
        out_bg = (mode == TuiPacketColorizer::ColorText) ? Rgb{} : orig_bg;
        out_fg = orig_fg;
        return;
    }

    // Light pastel desktop rules (HTTP, DNS, TCP, ARP, etc.)
    int h = -1;
    int s = 0;
    rgbToHsl(orig_bg, h, s);

    Rgb bright_fg;
    Rgb dark_bg;

    if (h < 0 || s < 25) {
        dark_bg = Rgb{0x25, 0x27, 0x38, true};
        bright_fg = Rgb{0xc0, 0xca, 0xf5, true};
    } else {
        const int fg_s = std::clamp(s, 140, 195);
        bright_fg = hslToRgb(h, fg_s, 204);

        const Rgb pure = hslToRgb(h, 255, 128);
        const int bg_r = std::clamp(static_cast<int>(0.16 * pure.r + 0.84 * 26), 0, 255);
        const int bg_g = std::clamp(static_cast<int>(0.16 * pure.g + 0.84 * 27), 0, 255);
        const int bg_b = std::clamp(static_cast<int>(0.16 * pure.b + 0.84 * 38), 0, 255);
        dark_bg = Rgb{bg_r, bg_g, bg_b, true};
    }

    out_bg = (mode == TuiPacketColorizer::ColorText) ? Rgb{} : dark_bg;
    out_fg = bright_fg;
}

} // namespace

TuiPacketColorizer::TuiPacketColorizer(QObject *parent)
    : QObject(parent),
      marked_bg_(QStringLiteral("#404040")),
      marked_fg_(QStringLiteral("#ffffff")),
      ignored_bg_(QStringLiteral("#202020")),
      ignored_fg_(QStringLiteral("#888888"))
{
}

TuiPacketColorizer::~TuiPacketColorizer()
{
    detach();
}

void TuiPacketColorizer::detach()
{
    if (model_) {
        model_->setStyleCallback({});
        model_.clear();
    }
}

void TuiPacketColorizer::attach(PacketListModel *model)
{
    if (model_ == model) {
        return;
    }
    detach();
    model_ = model;
    if (model_) {
        QPointer<const TuiPacketColorizer> self(this);
        model_->setStyleCallback([self](const PacketListRecord *record, int column, int role) -> QVariant {
            return self ? self->styleData(record, column, role) : QVariant();
        });
    }
}

void TuiPacketColorizer::setColorMode(ColorMode mode)
{
    const int raw = static_cast<int>(mode);
    if (raw < ColorDark || raw > ColorOff) {
        return;
    }
    if (color_mode_ == mode) {
        return;
    }
    color_mode_ = mode;
    if (model_) {
        model_->notifyStyleChanged();
    }
    emit colorModeChanged();
}

void TuiPacketColorizer::nextColorMode()
{
    const int next = (static_cast<int>(color_mode_) + 1) % 4;
    setColorMode(static_cast<ColorMode>(next));
}

QString TuiPacketColorizer::colorModeName() const
{
    switch (color_mode_) {
    case ColorDark:
        return QStringLiteral("Dark");
    case ColorText:
        return QStringLiteral("Text");
    case ColorClassic:
        return QStringLiteral("Classic");
    case ColorOff:
        return QStringLiteral("Off");
    }
    return QStringLiteral("Dark");
}

QVariant TuiPacketColorizer::styleData(const PacketListRecord *record, int, int role) const
{
    if (!record) {
        return QVariant();
    }
    const frame_data *fdata = record->frameData();
    if (!fdata) {
        return QVariant();
    }

    if (role == Qt::BackgroundRole) {
        if (fdata->ignored) {
            return ignored_bg_;
        }
        if (fdata->marked) {
            return marked_bg_;
        }
        if (fdata->color_filter && recent.packet_list_colorize && color_mode_ != ColorOff) {
            const auto *cf = static_cast<const color_filter_t *>(fdata->color_filter);
            const Rgb orig_bg{cf->bg_color.red >> 8, cf->bg_color.green >> 8, cf->bg_color.blue >> 8, true};
            const Rgb orig_fg{cf->fg_color.red >> 8, cf->fg_color.green >> 8, cf->fg_color.blue >> 8, true};
            Rgb out_bg;
            Rgb out_fg;
            adaptColorsForDarkMode(orig_bg, orig_fg, color_mode_, out_bg, out_fg);
            if (out_bg.valid) {
                return out_bg.toHex();
            }
        }
        return QVariant();
    }

    if (role == Qt::ForegroundRole) {
        if (fdata->ignored) {
            return ignored_fg_;
        }
        if (fdata->marked) {
            return marked_fg_;
        }
        if (fdata->color_filter && recent.packet_list_colorize && color_mode_ != ColorOff) {
            const auto *cf = static_cast<const color_filter_t *>(fdata->color_filter);
            const Rgb orig_bg{cf->bg_color.red >> 8, cf->bg_color.green >> 8, cf->bg_color.blue >> 8, true};
            const Rgb orig_fg{cf->fg_color.red >> 8, cf->fg_color.green >> 8, cf->fg_color.blue >> 8, true};
            Rgb out_bg;
            Rgb out_fg;
            adaptColorsForDarkMode(orig_bg, orig_fg, color_mode_, out_bg, out_fg);
            if (out_fg.valid) {
                return out_fg.toHex();
            }
        }
        return QVariant();
    }

    return QVariant();
}
