// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"

#include "services/settings_store.h"
#include "models/tui_packet_colorizer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <algorithm>
#include <chrono>
#include <cmath>

#include <app/application_flavor.h>
#include <wsutil/filesystem.h>

namespace
{

constexpr auto kSaveDebounce = std::chrono::milliseconds(250);

double linearizeSrgbChannel(double c)
{
    return c <= 0.03928 ? (c / 12.92) : std::pow((c + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const qmltui::Color &c)
{
    return 0.2126 * linearizeSrgbChannel(c.red()) + 0.7152 * linearizeSrgbChannel(c.green()) +
           0.0722 * linearizeSrgbChannel(c.blue());
}

double contrastRatio(const qmltui::Color &a, const qmltui::Color &b)
{
    const double l1 = relativeLuminance(a);
    const double l2 = relativeLuminance(b);
    const double hi = (std::max)(l1, l2);
    const double lo = (std::min)(l1, l2);
    return (hi + 0.05) / (lo + 0.05);
}

} // namespace

SettingsStore::SettingsStore(TuiPacketColorizer *colorizer, QObject *parent) : QObject(parent), colorizer_(colorizer)
{
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(kSaveDebounce);
    connect(&saveTimer_, &QTimer::timeout, this, &SettingsStore::flush);

    if (colorizer_) {
        colorizer_->setTheme(theme_);
        connect(colorizer_, &TuiPacketColorizer::colorModeChanged, this, &SettingsStore::colorModeChanged);
    }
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
        qWarning("Failed to read settings from %s (status %d)", qPrintable(path), int(settings.status()));
        return;
    }

    bool okSchema = false;
    const int schemaVersion = settings.value(QStringLiteral("schema_version")).toInt(&okSchema);
    if (!okSchema || schemaVersion != Ptyshark::kSettingsSchemaVersion) {
        qWarning("Ignoring settings in %s with unsupported schema_version", qPrintable(path));
        return;
    }

    const QString themeStr = settings.value(QStringLiteral("theme")).toString();
    if (const auto parsedTheme = Ptyshark::themeFromKey(themeStr)) {
        if (theme_ != *parsedTheme) {
            theme_ = *parsedTheme;
            if (colorizer_) {
                colorizer_->setTheme(theme_);
            }
            emit themeChanged();
        }
    }

    const QString colorModeStr = settings.value(QStringLiteral("color_mode")).toString();
    if (const auto parsedMode = Ptyshark::colorModeFromKey(colorModeStr)) {
        if (colorizer_) {
            colorizer_->setColorMode(*parsedMode);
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
            if (!decoded.isEmpty() && layout_ != decoded) {
                layout_ = decoded;
                emit layoutChanged();
            }
        } else {
            qWarning("Ignoring malformed layout_b64 in %s", qPrintable(path));
        }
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
    settings.setValue(QStringLiteral("color_mode"), Ptyshark::colorModeKey(colorMode()));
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
    if (!dirty_) {
        return;
    }
    dirty_ = false;
    if (persistenceReady_ || !pathOverride_.isEmpty()) {
        save();
    }
}

void SettingsStore::setTheme(Ptyshark::ThemeId theme)
{
    if (theme_ != theme) {
        theme_ = theme;
        if (colorizer_) {
            colorizer_->setTheme(theme_);
        }
        emit themeChanged();
        scheduleSave();
    }
}

qmltui::Color SettingsStore::resolveTerminalSelectedFg(const qmltui::TerminalCapabilities &caps) const
{
    constexpr int kAnsiBlack = 0;
    constexpr int kAnsiBlue = 4;
    constexpr int kAnsiBrightWhite = 15;
    constexpr double kWcagAaContrast = 4.5;

    const qmltui::Color blue = caps.ansiColor(kAnsiBlue);
    if (!blue.isValid()) {
        return qmltui::Color::fromAnsiIndex(kAnsiBrightWhite);
    }

    const qmltui::Color black = caps.ansiColor(kAnsiBlack);
    const qmltui::Color brightWhite = caps.ansiColor(kAnsiBrightWhite);
    const qmltui::Color blackRef = black.isValid() ? black : qmltui::Color::fromArgb32(0xff000000U);
    const qmltui::Color whiteRef = brightWhite.isValid() ? brightWhite : qmltui::Color::fromArgb32(0xffffffffU);

    const double blackCr = contrastRatio(blackRef, blue);
    const double whiteCr = contrastRatio(whiteRef, blue);

    qmltui::Color bestColor =
        (blackCr > whiteCr) ? qmltui::Color::fromAnsiIndex(kAnsiBlack) : qmltui::Color::fromAnsiIndex(kAnsiBrightWhite);
    double bestCr = (std::max)(blackCr, whiteCr);

    // Prefer pure 16-color ANSI tokens when they already meet WCAG AA (4.5:1);
    // otherwise allow the host terminal's OSC 11 background RGB on 256/truecolor
    // terminals if it provides stronger contrast (e.g. Catppuccin, Nord, light themes).
    const bool allowRgb =
        caps.colorDepth == qmltui::ColorDepth::TrueColor || caps.colorDepth == qmltui::ColorDepth::Indexed256;
    const qmltui::Color termBg = caps.defaultBackgroundColor;
    if (allowRgb && bestCr < kWcagAaContrast && termBg.isValid() && !termBg.isDefault() && !termBg.isTransparent()) {
        const double bgCr = contrastRatio(termBg, blue);
        if (bgCr > bestCr) {
            bestColor = termBg;
        }
    }

    return bestColor;
}

Ptyshark::ColorMode SettingsStore::colorMode() const
{
    return colorizer_ ? colorizer_->colorMode() : Ptyshark::kDefaultColorMode;
}

void SettingsStore::setColorMode(Ptyshark::ColorMode mode)
{
    if (colorizer_ && colorizer_->colorMode() != mode) {
        colorizer_->setColorMode(mode);
        scheduleSave();
    }
}

void SettingsStore::applyCliColorMode(Ptyshark::ColorMode mode)
{
    if (colorizer_) {
        colorizer_->setColorMode(mode);
    }
}

QString SettingsStore::colorModeName() const
{
    return colorizer_ ? colorizer_->colorModeName() : Ptyshark::colorModeName(Ptyshark::kDefaultColorMode);
}

void SettingsStore::nextColorMode()
{
    if (colorizer_) {
        colorizer_->nextColorMode();
        scheduleSave();
    }
}

void SettingsStore::prevColorMode()
{
    if (colorizer_) {
        colorizer_->prevColorMode();
        scheduleSave();
    }
}

void SettingsStore::resetAppearance()
{
    setTheme(Ptyshark::kDefaultTheme);
    setColorMode(Ptyshark::kDefaultColorMode);
}

void SettingsStore::setLayoutPreset(Ptyshark::LayoutPreset preset)
{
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

void SettingsStore::recordRecentFile(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    const QString canonical = QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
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
    const QString cleaned = QDir::cleanPath(path.trimmed());
    if (recentFiles_.removeAll(cleaned) > 0 || recentFiles_.removeAll(path) > 0) {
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
