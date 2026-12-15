// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <QmlTui/Core/Primitives/Color.h>
#include <QmlTui/Core/Primitives/TerminalCapabilities.h>

#include "core/wstui_types.h"

class TuiPacketColorizer;

class SettingsStore : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("SettingsStore is owned by CaptureController")
    Q_DISABLE_COPY_MOVE(SettingsStore)

    Q_PROPERTY(Wstui::ThemeId theme READ theme WRITE setTheme NOTIFY themeChanged FINAL)
    Q_PROPERTY(Wstui::ThemeId defaultTheme READ defaultTheme CONSTANT FINAL)
    Q_PROPERTY(Wstui::ColorMode colorMode READ colorMode WRITE setColorMode NOTIFY colorModeChanged FINAL)
    Q_PROPERTY(Wstui::ColorMode defaultColorMode READ defaultColorMode CONSTANT FINAL)
    Q_PROPERTY(QString colorModeName READ colorModeName NOTIFY colorModeChanged FINAL)
    Q_PROPERTY(
        Wstui::LayoutPreset layoutPreset READ layoutPreset WRITE setLayoutPreset NOTIFY layoutPresetChanged FINAL)
    Q_PROPERTY(Wstui::LayoutPreset defaultLayoutPreset READ defaultLayoutPreset CONSTANT FINAL)
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged FINAL)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged FINAL)
    Q_PROPERTY(QStringList filterHistory READ filterHistory NOTIFY filterHistoryChanged FINAL)

public:
    explicit SettingsStore(TuiPacketColorizer *colorizer, QObject *parent = nullptr);
    ~SettingsStore() override;

    void setPersistenceReady(bool ready) { persistenceReady_ = ready; }
    void setSettingsPathOverride(const QString &path) { pathOverride_ = path; }

    Wstui::ThemeId theme() const { return theme_; }
    void setTheme(Wstui::ThemeId theme);
    Wstui::ThemeId defaultTheme() const { return Wstui::kDefaultTheme; }
    Q_INVOKABLE qmltui::Color resolveTerminalSelectedFg(const qmltui::TerminalCapabilities &caps) const;

    Wstui::ColorMode colorMode() const;
    void setColorMode(Wstui::ColorMode mode);
    void applyCliColorMode(Wstui::ColorMode mode);
    Wstui::ColorMode defaultColorMode() const { return Wstui::kDefaultColorMode; }
    QString colorModeName() const;
    Q_INVOKABLE void nextColorMode();
    Q_INVOKABLE void prevColorMode();
    Q_INVOKABLE void resetAppearance();

    Wstui::LayoutPreset layoutPreset() const { return layoutPreset_; }
    void setLayoutPreset(Wstui::LayoutPreset preset);
    Wstui::LayoutPreset defaultLayoutPreset() const { return Wstui::kDefaultLayoutPreset; }

    QString layout() const { return layout_; }
    void setLayout(const QString &layout);
    Q_INVOKABLE void resetLayout();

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

private:
    QString resolveSettingsPath() const;
    void scheduleSave();

    QPointer<TuiPacketColorizer> colorizer_;
    QString pathOverride_;
    bool persistenceReady_ = false;

    Wstui::ThemeId theme_ = Wstui::kDefaultTheme;
    Wstui::LayoutPreset layoutPreset_ = Wstui::kDefaultLayoutPreset;
    QString layout_;
    QStringList recentFiles_;
    QStringList filterHistory_;

    QTimer saveTimer_;
    bool dirty_ = false;
};
