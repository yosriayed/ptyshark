// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <QmlTui/Core/Primitives/Color.h>
#include <QmlTui/Core/Primitives/TerminalCapabilities.h>
#include <optional>

#include "core/ptyshark_types.h"

class SettingsStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("SettingsStore is owned by AppContext")
    Q_DISABLE_COPY_MOVE(SettingsStore)

    Q_PROPERTY(Ptyshark::ThemeId theme READ theme WRITE setTheme NOTIFY themeChanged FINAL)
    Q_PROPERTY(Ptyshark::ThemeId defaultTheme READ defaultTheme CONSTANT FINAL)
    Q_PROPERTY(Ptyshark::ColorMode colorMode READ colorMode WRITE setColorMode NOTIFY colorModeChanged FINAL)
    Q_PROPERTY(Ptyshark::ColorMode defaultColorMode READ defaultColorMode CONSTANT FINAL)
    Q_PROPERTY(QString colorModeName READ colorModeName NOTIFY colorModeChanged FINAL)
    Q_PROPERTY(
        Ptyshark::LayoutPreset layoutPreset READ layoutPreset WRITE setLayoutPreset NOTIFY layoutPresetChanged FINAL)
    Q_PROPERTY(Ptyshark::LayoutPreset defaultLayoutPreset READ defaultLayoutPreset CONSTANT FINAL)
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged FINAL)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged FINAL)
    Q_PROPERTY(QStringList filterHistory READ filterHistory NOTIFY filterHistoryChanged FINAL)

public:
    explicit SettingsStore(QObject *parent = nullptr);
    ~SettingsStore() override;

    void setPersistenceReady(bool ready) { persistenceReady_ = ready; }
    void setSettingsPathOverride(const QString &path) { pathOverride_ = path; }

    Ptyshark::ThemeId theme() const { return theme_; }
    void setTheme(Ptyshark::ThemeId theme);
    Ptyshark::ThemeId defaultTheme() const { return Ptyshark::kDefaultTheme; }
    Q_INVOKABLE qmltui::Color resolveTerminalSelectedFg(const qmltui::TerminalCapabilities &caps) const;

    Ptyshark::ColorMode colorMode() const { return cliColorModeOverride_.value_or(colorMode_); }
    void setColorMode(Ptyshark::ColorMode mode);
    void applyCliColorMode(Ptyshark::ColorMode mode);
    Ptyshark::ColorMode defaultColorMode() const { return Ptyshark::kDefaultColorMode; }
    QString colorModeName() const { return Ptyshark::colorModeName(colorMode()); }
    bool isPersistenceBlocked() const { return persistenceBlocked_; }
    QString lastWarning() const { return lastWarning_; }
    Q_INVOKABLE void nextColorMode();
    Q_INVOKABLE void prevColorMode();
    Q_INVOKABLE void resetAppearance();

    Ptyshark::LayoutPreset layoutPreset() const { return layoutPreset_; }
    void setLayoutPreset(Ptyshark::LayoutPreset preset);
    Ptyshark::LayoutPreset defaultLayoutPreset() const { return Ptyshark::kDefaultLayoutPreset; }

    QString layout() const { return layout_; }
    void setLayout(const QString &layout);
    Q_INVOKABLE void resetLayout();
    Q_INVOKABLE QString buildPresetLayoutJson(Ptyshark::LayoutPreset preset, bool wide, const QStringList &collapsedIds,
                                              const QString &activeId) const;
    Q_INVOKABLE QString wrapLayoutWithPane(const QString &baseLayoutJson, const QString &paneId, double topRatio = 0.68,
                                           const QString &activeId = QString()) const;

    QStringList recentFiles() const { return recentFiles_; }
    Q_INVOKABLE void recordRecentFile(const QString &path);
    Q_INVOKABLE void removeRecentFile(const QString &path);
    Q_INVOKABLE void clearRecentFiles();

    QStringList filterHistory() const { return filterHistory_; }
    Q_INVOKABLE void recordFilterHistory(const QString &filter);
    Q_INVOKABLE void clearFilterHistory();

    void load();
    void save();
    Q_INVOKABLE void flush();

signals:
    void themeChanged();
    void colorModeChanged();
    void layoutPresetChanged();
    void layoutChanged();
    void recentFilesChanged();
    void filterHistoryChanged();
    void warningReported(const QString &message);

private:
    QString resolveSettingsPath() const;
    void scheduleSave();

    QString pathOverride_;
    bool persistenceReady_ = false;
    bool persistenceBlocked_ = false;
    QString lastWarning_;

    Ptyshark::ThemeId theme_ = Ptyshark::kDefaultTheme;
    Ptyshark::ColorMode colorMode_ = Ptyshark::kDefaultColorMode;
    std::optional<Ptyshark::ColorMode> cliColorModeOverride_ = std::nullopt;
    Ptyshark::LayoutPreset layoutPreset_ = Ptyshark::kDefaultLayoutPreset;
    QString layout_;
    QStringList recentFiles_;
    QStringList filterHistory_;

    QTimer saveTimer_;
    bool dirty_ = false;
};
