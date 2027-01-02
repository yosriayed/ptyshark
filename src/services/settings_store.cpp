// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/settings_store.h"

#include "core/packet_list_layout.h"
#include "core/path_utils.h"
#include "core/terminal_color_util.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>
#include <chrono>

#include <app/application_flavor.h>
#include <wsutil/filesystem.h>

namespace
{

constexpr auto kSaveDebounce = std::chrono::milliseconds(250);

} // namespace

SettingsStore::SettingsStore(QObject *parent) : QObject(parent)
{
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(kSaveDebounce);
    connect(&saveTimer_, &QTimer::timeout, this, &SettingsStore::flush);
}

SettingsStore::~SettingsStore()
{
    flush();
}

QString SettingsStore::resolveSettingsPath() const
{
    if (!pathOverride_.isEmpty()) {
        return pathOverride_;
    }
    if (!persistenceReady_) {
        return QString();
    }
    char *path = get_persconffile_path("ptyshark.ini", false, application_configuration_environment_prefix());
    QString result = QString::fromUtf8(path);
    g_free(path);
    return result;
}

void SettingsStore::load()
{
    const QString path = resolveSettingsPath();
    if (path.isEmpty() || !QFile::exists(path)) {
        return;
    }

    QSettings settings(path, QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        persistenceBlocked_ = true;
        lastWarning_ = QStringLiteral("Failed to read settings file; settings persistence disabled for this session");
        qWarning("Failed to read settings from %s (status %d); disabling settings writes for this session",
                 qPrintable(path), int(settings.status()));
        emit warningReported(lastWarning_);
        return;
    }

    bool okSchema = false;
    const int schemaVersion = settings.value(QStringLiteral("schema_version")).toInt(&okSchema);
    if (!okSchema || schemaVersion != Ptyshark::kSettingsSchemaVersion) {
        persistenceBlocked_ = true;
        lastWarning_ = QStringLiteral("Settings file uses unsupported schema version; preserving file unchanged");
        qWarning("Ignoring settings in %s with unsupported schema_version; preserving file unchanged",
                 qPrintable(path));
        emit warningReported(lastWarning_);
        return;
    }
    persistenceBlocked_ = false;
    lastWarning_.clear();

    const QString themeStr = settings.value(QStringLiteral("theme")).toString();
    if (const auto parsedTheme = Ptyshark::themeFromKey(themeStr)) {
        if (theme_ != *parsedTheme) {
            theme_ = *parsedTheme;
            emit themeChanged();
        }
    }

    const QString colorModeStr = settings.value(QStringLiteral("color_mode")).toString();
    if (const auto parsedMode = Ptyshark::colorModeFromKey(colorModeStr)) {
        const Ptyshark::ColorMode prevEffective = colorMode();
        colorMode_ = *parsedMode;
        if (colorMode() != prevEffective) {
            emit colorModeChanged();
        }
    }

    const QString presetStr = settings.value(QStringLiteral("layout_preset")).toString();
    if (const auto parsedPreset = Ptyshark::layoutPresetFromKey(presetStr)) {
        if (layoutPreset_ != *parsedPreset) {
            layoutPreset_ = *parsedPreset;
            emit layoutPresetChanged();
        }
    }

    const QByteArray layoutB64 = settings.value(QStringLiteral("layout_b64")).toByteArray();
    if (!layoutB64.isEmpty()) {
        const auto decodedResult = QByteArray::fromBase64Encoding(layoutB64, QByteArray::AbortOnBase64DecodingErrors);
        if (decodedResult.decodingStatus == QByteArray::Base64DecodingStatus::Ok) {
            const QString decoded = QString::fromUtf8(decodedResult.decoded);
            if (layout_ != decoded) {
                layout_ = decoded;
                emit layoutChanged();
            }
        } else {
            qWarning("Ignoring malformed layout_b64 in %s", qPrintable(path));
        }
    } else if (!layout_.isEmpty()) {
        layout_.clear();
        emit layoutChanged();
    }

    auto loadStringList = [&](const QString &key, int maxEntries, QStringList &target, void (SettingsStore::*sig)()) {
        QStringList loaded;
        const int count = settings.beginReadArray(key);
        const int capped = (std::min)(count, maxEntries);
        for (int i = 0; i < capped; ++i) {
            settings.setArrayIndex(i);
            const QString val = settings.value(QStringLiteral("value")).toString().trimmed();
            if (!val.isEmpty() && !loaded.contains(val)) {
                loaded.append(val);
            }
        }
        settings.endArray();
        if (target != loaded) {
            target = std::move(loaded);
            emit(this->*sig)();
        }
    };
    loadStringList(QStringLiteral("recent_files"), Ptyshark::kMaxRecentFiles, recentFiles_,
                   &SettingsStore::recentFilesChanged);
    loadStringList(QStringLiteral("filter_history"), Ptyshark::kMaxFilterHistory, filterHistory_,
                   &SettingsStore::filterHistoryChanged);
}

void SettingsStore::save()
{
    if (persistenceBlocked_) {
        return;
    }
    const QString path = resolveSettingsPath();
    if (path.isEmpty()) {
        return;
    }

    const QFileInfo fi(path);
    if (!fi.dir().mkpath(QStringLiteral("."))) {
        qWarning("Failed to create settings directory %s", qPrintable(fi.dir().path()));
        return;
    }

    QSettings settings(path, QSettings::IniFormat);
    settings.setValue(QStringLiteral("schema_version"), Ptyshark::kSettingsSchemaVersion);
    settings.setValue(QStringLiteral("theme"), Ptyshark::themeKey(theme_));
    settings.setValue(QStringLiteral("color_mode"), Ptyshark::colorModeKey(colorMode_));
    settings.setValue(QStringLiteral("layout_preset"), Ptyshark::layoutPresetKey(layoutPreset_));
    if (layout_.isEmpty()) {
        settings.remove(QStringLiteral("layout_b64"));
    } else {
        settings.setValue(QStringLiteral("layout_b64"), QString::fromLatin1(layout_.toUtf8().toBase64()));
    }

    auto writeStringList = [&](const QString &key, const QStringList &list) {
        settings.remove(key);
        if (list.isEmpty()) {
            return;
        }
        settings.beginWriteArray(key, static_cast<int>(list.size()));
        for (int i = 0; i < list.size(); ++i) {
            settings.setArrayIndex(i);
            settings.setValue(QStringLiteral("value"), list.at(i));
        }
        settings.endArray();
    };
    writeStringList(QStringLiteral("recent_files"), recentFiles_);
    writeStringList(QStringLiteral("filter_history"), filterHistory_);

    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qWarning("Failed to persist settings to %s (status %d)", qPrintable(path), int(settings.status()));
    }
}

void SettingsStore::scheduleSave()
{
    dirty_ = true;
    saveTimer_.start();
}

void SettingsStore::flush()
{
    saveTimer_.stop();
    if (!dirty_ || persistenceBlocked_) {
        return;
    }
    if (persistenceReady_ || !pathOverride_.isEmpty()) {
        dirty_ = false;
        save();
    }
}

void SettingsStore::setTheme(Ptyshark::ThemeId theme)
{
    if (!Ptyshark::themeFromInt(static_cast<int>(theme)).has_value()) {
        return;
    }
    if (theme_ != theme) {
        theme_ = theme;
        emit themeChanged();
        scheduleSave();
    }
}

qmltui::Color SettingsStore::resolveTerminalSelectedFg(const qmltui::TerminalCapabilities &caps) const
{
    return TerminalColorUtil::resolveTerminalSelectedFg(caps);
}

void SettingsStore::setColorMode(Ptyshark::ColorMode mode)
{
    if (!Ptyshark::colorModeFromInt(static_cast<int>(mode)).has_value()) {
        return;
    }
    const Ptyshark::ColorMode prevEffective = colorMode();
    const bool persistedChanged = (colorMode_ != mode);
    cliColorModeOverride_ = std::nullopt;
    colorMode_ = mode;
    if (colorMode() != prevEffective) {
        emit colorModeChanged();
    }
    if (persistedChanged || colorMode() != prevEffective) {
        scheduleSave();
    }
}

void SettingsStore::applyCliColorMode(Ptyshark::ColorMode mode)
{
    if (!Ptyshark::colorModeFromInt(static_cast<int>(mode)).has_value()) {
        return;
    }
    const Ptyshark::ColorMode prevEffective = colorMode();
    cliColorModeOverride_ = mode;
    if (colorMode() != prevEffective) {
        emit colorModeChanged();
    }
}

void SettingsStore::nextColorMode()
{
    const int next = (static_cast<int>(colorMode()) + 1) % Ptyshark::kColorModeCount;
    setColorMode(static_cast<Ptyshark::ColorMode>(next));
}

void SettingsStore::prevColorMode()
{
    const int prev = (static_cast<int>(colorMode()) + Ptyshark::kColorModeCount - 1) % Ptyshark::kColorModeCount;
    setColorMode(static_cast<Ptyshark::ColorMode>(prev));
}

void SettingsStore::resetAppearance()
{
    setTheme(Ptyshark::kDefaultTheme);
    setColorMode(Ptyshark::kDefaultColorMode);
}

void SettingsStore::setLayoutPreset(Ptyshark::LayoutPreset preset)
{
    if (!Ptyshark::layoutPresetFromInt(static_cast<int>(preset)).has_value()) {
        return;
    }
    if (layoutPreset_ != preset) {
        layoutPreset_ = preset;
        emit layoutPresetChanged();
        scheduleSave();
    }
}

void SettingsStore::setLayout(const QString &layout)
{
    if (layout_ != layout) {
        layout_ = layout;
        emit layoutChanged();
        scheduleSave();
    }
}

void SettingsStore::resetLayout()
{
    setLayoutPreset(Ptyshark::kDefaultLayoutPreset);
    setLayout(QString());
    flush();
}

QString SettingsStore::buildPresetLayoutJson(Ptyshark::LayoutPreset preset, bool wide, const QStringList &collapsedIds,
                                             const QString &activeId) const
{
    return PacketListLayout::buildPresetLayoutJson(preset, wide, collapsedIds, activeId);
}

QString SettingsStore::wrapLayoutWithPane(const QString &baseLayoutJson, const QString &paneId, double topRatio,
                                          const QString &activeId) const
{
    return PacketListLayout::wrapLayoutWithPane(baseLayoutJson, paneId, topRatio, activeId);
}

void SettingsStore::recordRecentFile(const QString &path)
{
    const QString canonical = PathUtils::cleanAbsolutePath(path);
    if (canonical.isEmpty()) {
        return;
    }
    QStringList updated = recentFiles_;
    updated.removeAll(canonical);
    updated.prepend(canonical);
    while (updated.size() > Ptyshark::kMaxRecentFiles) {
        updated.removeLast();
    }
    if (updated != recentFiles_) {
        recentFiles_ = std::move(updated);
        emit recentFilesChanged();
        scheduleSave();
    }
}

void SettingsStore::removeRecentFile(const QString &path)
{
    const QString trimmed = path.trimmed();
    const QString canonical = PathUtils::cleanAbsolutePath(trimmed);
    const QString cleaned = QDir::cleanPath(trimmed);
    qsizetype removed = 0;
    if (!canonical.isEmpty()) {
        removed += recentFiles_.removeAll(canonical);
    }
    if (!cleaned.isEmpty() && cleaned != canonical) {
        removed += recentFiles_.removeAll(cleaned);
    }
    if (path != canonical && path != cleaned) {
        removed += recentFiles_.removeAll(path);
    }
    if (removed > 0) {
        emit recentFilesChanged();
        scheduleSave();
    }
}

void SettingsStore::clearRecentFiles()
{
    if (!recentFiles_.isEmpty()) {
        recentFiles_.clear();
        emit recentFilesChanged();
        scheduleSave();
    }
}

void SettingsStore::recordFilterHistory(const QString &filter)
{
    const QString trimmed = filter.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    QStringList updated = filterHistory_;
    updated.removeAll(trimmed);
    updated.prepend(trimmed);
    while (updated.size() > Ptyshark::kMaxFilterHistory) {
        updated.removeLast();
    }
    if (updated != filterHistory_) {
        filterHistory_ = std::move(updated);
        emit filterHistoryChanged();
        scheduleSave();
    }
}

void SettingsStore::clearFilterHistory()
{
    if (!filterHistory_.isEmpty()) {
        filterHistory_.clear();
        emit filterHistoryChanged();
        scheduleSave();
    }
}
