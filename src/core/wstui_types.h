// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QStringView>
#include <QtQml/qqmlregistration.h>
#include <cstdint>
#include <optional>

namespace Wstui
{
Q_NAMESPACE
QML_ELEMENT

enum class ColorMode : uint8_t {
    Auto = 0,
    Dark = 1,
    Text = 2,
    Classic = 3,
    Off = 4,
};
Q_ENUM_NS(ColorMode)

enum class ThemeId : uint8_t {
    WiresharkDark = 0,
    WiresharkLight = 1,
    Terminal = 2,
};
Q_ENUM_NS(ThemeId)

enum class FollowDirection : uint8_t {
    Both = 0,
    ClientToServer = 1,
    ServerToClient = 2,
};
Q_ENUM_NS(FollowDirection)

enum class FollowFormat : uint8_t {
    Ascii = 0,
    HexDump = 1,
};
Q_ENUM_NS(FollowFormat)

enum class LayoutPreset : uint8_t {
    Auto = 0,
    Stacked = 1,
    Columns = 2,
    Tabbed = 3,
    Custom = 4,
};
Q_ENUM_NS(LayoutPreset)

enum class SuggestionCategory : uint8_t {
    Field = 0,
    Protocol = 1,
    Operator = 2,
    Logical = 3,
    Function = 4,
};
Q_ENUM_NS(SuggestionCategory)

enum class InterfaceDiscovery : uint8_t {
    Disabled = 0,
    Enabled = 1,
};

enum class FollowUpdateMode : uint8_t {
    Initial = 0,
    LiveRefresh = 1,
};

constexpr int kColorModeCount = 5;
constexpr int kThemeCount = 3;
constexpr int kFollowDirectionCount = 3;
constexpr int kFollowFormatCount = 2;
constexpr int kSettingsSchemaVersion = 1;

QString colorModeKey(ColorMode mode);
QString colorModeName(ColorMode mode);
std::optional<ColorMode> colorModeFromKey(QStringView key);
std::optional<ColorMode> colorModeFromInt(int value);

QString themeKey(ThemeId theme);
std::optional<ThemeId> themeFromKey(QStringView key);

QString layoutPresetKey(LayoutPreset preset);
std::optional<LayoutPreset> layoutPresetFromKey(QStringView key);

std::optional<FollowDirection> followDirectionFromInt(int value);
std::optional<FollowFormat> followFormatFromInt(int value);

} // namespace Wstui
