// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/ptyshark_types.h"

namespace Ptyshark
{

QString colorModeKey(ColorMode mode)
{
    switch (mode) {
    case ColorMode::Auto:
        return QStringLiteral("auto");
    case ColorMode::Dark:
        return QStringLiteral("dark");
    case ColorMode::Text:
        return QStringLiteral("text");
    case ColorMode::Classic:
        return QStringLiteral("classic");
    case ColorMode::Off:
        return QStringLiteral("off");
    }
    return colorModeKey(kDefaultColorMode);
}

QString colorModeName(ColorMode mode)
{
    switch (mode) {
    case ColorMode::Auto:
        return QStringLiteral("Auto");
    case ColorMode::Dark:
        return QStringLiteral("Dark");
    case ColorMode::Text:
        return QStringLiteral("Text");
    case ColorMode::Classic:
        return QStringLiteral("Classic");
    case ColorMode::Off:
        return QStringLiteral("Off");
    }
    return colorModeName(kDefaultColorMode);
}

QStringList colorModeKeys()
{
    QStringList keys;
    keys.reserve(kColorModeCount);
    for (int i = 0; i < kColorModeCount; ++i) {
        keys.append(colorModeKey(static_cast<ColorMode>(i)));
    }
    return keys;
}

std::optional<ColorMode> colorModeFromKey(QStringView key)
{
    const QString normalized = key.toString().trimmed().toLower();
    if (normalized == QLatin1String("auto")) {
        return ColorMode::Auto;
    }
    if (normalized == QLatin1String("dark")) {
        return ColorMode::Dark;
    }
    if (normalized == QLatin1String("text")) {
        return ColorMode::Text;
    }
    if (normalized == QLatin1String("classic")) {
        return ColorMode::Classic;
    }
    if (normalized == QLatin1String("off")) {
        return ColorMode::Off;
    }
    return std::nullopt;
}

std::optional<ColorMode> colorModeFromInt(int value)
{
    if (value < 0 || value >= kColorModeCount) {
        return std::nullopt;
    }
    return static_cast<ColorMode>(value);
}

QString themeKey(ThemeId theme)
{
    switch (theme) {
    case ThemeId::WiresharkDark:
        return QStringLiteral("ws-dark");
    case ThemeId::WiresharkLight:
        return QStringLiteral("ws-light");
    case ThemeId::Terminal:
        return QStringLiteral("terminal");
    }
    return themeKey(kDefaultTheme);
}

std::optional<ThemeId> themeFromKey(QStringView key)
{
    const QString normalized = key.toString().trimmed().toLower();
    if (normalized == QLatin1String("ws-dark")) {
        return ThemeId::WiresharkDark;
    }
    if (normalized == QLatin1String("ws-light")) {
        return ThemeId::WiresharkLight;
    }
    if (normalized == QLatin1String("terminal")) {
        return ThemeId::Terminal;
    }
    return std::nullopt;
}

QString layoutPresetKey(LayoutPreset preset)
{
    switch (preset) {
    case LayoutPreset::Auto:
        return QStringLiteral("auto");
    case LayoutPreset::Stacked:
        return QStringLiteral("stacked");
    case LayoutPreset::Columns:
        return QStringLiteral("columns");
    case LayoutPreset::Tabbed:
        return QStringLiteral("tabbed");
    case LayoutPreset::Custom:
        return QStringLiteral("custom");
    }
    return layoutPresetKey(kDefaultLayoutPreset);
}

std::optional<LayoutPreset> layoutPresetFromKey(QStringView key)
{
    const QString normalized = key.toString().trimmed().toLower();
    if (normalized == QLatin1String("auto")) {
        return LayoutPreset::Auto;
    }
    if (normalized == QLatin1String("stacked")) {
        return LayoutPreset::Stacked;
    }
    if (normalized == QLatin1String("columns")) {
        return LayoutPreset::Columns;
    }
    if (normalized == QLatin1String("tabbed")) {
        return LayoutPreset::Tabbed;
    }
    if (normalized == QLatin1String("custom")) {
        return LayoutPreset::Custom;
    }
    return std::nullopt;
}

std::optional<FollowDirection> followDirectionFromInt(int value)
{
    if (value < 0 || value >= kFollowDirectionCount) {
        return std::nullopt;
    }
    return static_cast<FollowDirection>(value);
}

std::optional<FollowFormat> followFormatFromInt(int value)
{
    if (value < 0 || value >= kFollowFormatCount) {
        return std::nullopt;
    }
    return static_cast<FollowFormat>(value);
}

QString findModeName(FindMode mode)
{
    switch (mode) {
    case FindMode::DisplayFilter:
        return QStringLiteral("Filter");
    case FindMode::String:
        return QStringLiteral("String");
    case FindMode::HexBytes:
        return QStringLiteral("Hex");
    }
    return QStringLiteral("Filter");
}

QString findScopeName(FindScope scope)
{
    switch (scope) {
    case FindScope::PacketDetails:
        return QStringLiteral("Details");
    case FindScope::PacketList:
        return QStringLiteral("List");
    case FindScope::PacketBytes:
        return QStringLiteral("Bytes");
    }
    return QStringLiteral("Details");
}

QString formatByteSize(qint64 bytes)
{
    if (bytes < 0) {
        return QString();
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KiB").arg(bytes / 1024.0, 0, 'f', 1);
    }
    if (bytes < 1024LL * 1024 * 1024) {
        return QStringLiteral("%1 MiB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    }
    return QStringLiteral("%1 GiB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

} // namespace Ptyshark
