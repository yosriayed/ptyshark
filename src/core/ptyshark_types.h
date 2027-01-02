// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QtQml/qqmlregistration.h>
#include <cstdint>
#include <optional>

namespace Ptyshark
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

enum class ColorFilters : uint8_t {
    Disabled = 0,
    Enabled = 1,
};

enum class FollowUpdateMode : uint8_t {
    Initial = 0,
    LiveRefresh = 1,
};

enum class HistoryReset : uint8_t {
    Keep = 0,
    Clear = 1,
};

enum class FindMode : uint8_t {
    DisplayFilter = 0,
    String = 1,
    HexBytes = 2,
};
Q_ENUM_NS(FindMode)

enum class FindScope : uint8_t {
    PacketDetails = 0,
    PacketList = 1,
    PacketBytes = 2,
};
Q_ENUM_NS(FindScope)

enum class FieldFilterAction : uint8_t {
    Selected = 0,
    NotSelected = 1,
    AndSelected = 2,
    OrSelected = 3,
    AndNotSelected = 4,
    OrNotSelected = 5,
};
Q_ENUM_NS(FieldFilterAction)

enum class FileDialogMode : uint8_t {
    Open = 0,
    Save = 1,
};
Q_ENUM_NS(FileDialogMode)

enum class SaveScope : uint8_t {
    AllPackets = 0,
    DisplayedPackets = 1,
};
Q_ENUM_NS(SaveScope)

enum class RunMode : uint8_t {
    None = 0,
    Command = 1,
    CommandWait = 2,
    Shell = 3,
};
Q_ENUM_NS(RunMode)

enum class RunState : uint8_t {
    Idle = 0,
    WaitingForCapture = 1,
    Running = 2,
    Draining = 3,
    Exited = 4,
    Failed = 5,
};
Q_ENUM_NS(RunState)

constexpr int kColorModeCount = 5;
constexpr int kThemeCount = 3;
constexpr int kLayoutPresetCount = 5;
constexpr int kFollowDirectionCount = 3;
constexpr int kFollowFormatCount = 2;
constexpr int kFindModeCount = 3;
constexpr int kFindScopeCount = 3;
constexpr int kSettingsSchemaVersion = 1;
constexpr int kMaxRecentFiles = 15;
constexpr int kMaxFilterHistory = 50;

constexpr ThemeId kDefaultTheme = ThemeId::Terminal;
constexpr ColorMode kDefaultColorMode = ColorMode::Auto;
constexpr LayoutPreset kDefaultLayoutPreset = LayoutPreset::Auto;

QString colorModeKey(ColorMode mode);
QString colorModeName(ColorMode mode);
QStringList colorModeKeys();
std::optional<ColorMode> colorModeFromKey(QStringView key);
std::optional<ColorMode> colorModeFromInt(int value);

QString themeKey(ThemeId theme);
std::optional<ThemeId> themeFromKey(QStringView key);
std::optional<ThemeId> themeFromInt(int value);

QString layoutPresetKey(LayoutPreset preset);
std::optional<LayoutPreset> layoutPresetFromKey(QStringView key);
std::optional<LayoutPreset> layoutPresetFromInt(int value);

std::optional<FollowDirection> followDirectionFromInt(int value);
std::optional<FollowFormat> followFormatFromInt(int value);
std::optional<FindMode> findModeFromInt(int value);
std::optional<FindScope> findScopeFromInt(int value);

QString findModeName(FindMode mode);
QString findScopeName(FindScope scope);

QString composeFieldFilter(const QString &currentFilter, const QString &fieldExpr, FieldFilterAction action);
QString formatByteSize(qint64 bytes);

} // namespace Ptyshark

struct SaveCaptureResult {
    Q_GADGET
    QML_VALUE_TYPE(saveCaptureResult)

    Q_PROPERTY(bool ok MEMBER ok CONSTANT FINAL)
    Q_PROPERTY(bool exists MEMBER exists CONSTANT FINAL)
    Q_PROPERTY(int count MEMBER count CONSTANT FINAL)
    Q_PROPERTY(QString path MEMBER path CONSTANT FINAL)
    Q_PROPERTY(QString message MEMBER message CONSTANT FINAL)
    Q_PROPERTY(QString error MEMBER error CONSTANT FINAL)

public:
    bool ok = false;
    bool exists = false;
    int count = 0;
    QString path;
    QString message;
    QString error;
};
