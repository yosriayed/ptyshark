// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
pragma Singleton

import QtQml
import QmlTui
import Ptyshark

QtObject {
    id: root

    readonly property list<Base> themes: [
        TerminalDefault {},
        WiresharkDark {},
        WiresharkLight {}
    ]

    property int defaultTheme: root.themes[0].themeId
    property int currentTheme: root.defaultTheme
    property bool monoMode: false
    property color terminalSelectedFg: "ansi:brightwhite"

    readonly property Base activePalette: {
        for (let i = 0; i < root.themes.length; ++i) {
            if (root.themes[i].themeId === root.currentTheme) {
                return root.themes[i];
            }
        }
        for (let i = 0; i < root.themes.length; ++i) {
            if (root.themes[i].themeId === root.defaultTheme) {
                return root.themes[i];
            }
        }
        return root.themes[0];
    }

    readonly property int activeThemeId: root.activePalette.themeId
    readonly property string currentThemeName: root.activePalette ? root.activePalette.name : ""
    readonly property string currentThemeShortName: root.activePalette ? root.activePalette.shortName : ""
    readonly property string currentThemeDescription: root.activePalette ? root.activePalette.description : ""

    // Color properties proxying the active theme palette
    readonly property color bg: root.activePalette.bg
    readonly property color chromeBg: root.activePalette.chromeBg
    readonly property color barBg: root.activePalette.barBg
    readonly property color popupBg: root.activePalette.popupBg
    readonly property color activeHeaderBg: root.activePalette.activeHeaderBg
    readonly property bool hasSurfaceChrome: !root.monoMode && root.activeThemeId !== Ptyshark.ThemeId.Terminal
    readonly property color divLine: root.activePalette.divLine
    readonly property color borderFocus: root.activePalette.borderFocus
    readonly property color title: root.activePalette.title
    readonly property color hiFg: root.activePalette.hiFg
    readonly property color selectedBg: root.activePalette.selectedBg
    readonly property color selectedFg: root.activeThemeId === Ptyshark.ThemeId.Terminal ? root.terminalSelectedFg : root.activePalette.selectedFg
    readonly property color inactiveSelectedBg: root.activePalette.inactiveSelectedBg
    readonly property color inactiveSelectedFg: root.activePalette.inactiveSelectedFg
    readonly property color accentAmber: root.activePalette.accentAmber
    readonly property color accentGreen: root.activePalette.accentGreen
    readonly property color accentRed: root.activePalette.accentRed
    readonly property color accentCyan: root.activePalette.accentCyan
    readonly property color accentPurple: root.activePalette.accentPurple
    readonly property color textPrimary: root.activePalette.textPrimary
    readonly property color textSecondary: root.activePalette.textSecondary
    readonly property color textDim: root.activePalette.textDim
    readonly property color bytesFieldFg: root.activePalette.bytesFieldFg
    readonly property color bytesFieldBg: root.activePalette.bytesFieldBg
    readonly property color bytesSelectedFg: root.activePalette.bytesSelectedFg
    readonly property color bytesSelectedBg: root.activePalette.bytesSelectedBg
    readonly property color searchMatchBg: root.activePalette.searchMatchBg
    readonly property color searchMatchFg: root.activePalette.searchMatchFg
    readonly property color searchCurrentBg: root.activePalette.searchCurrentBg
    readonly property color searchCurrentFg: root.activePalette.searchCurrentFg
    readonly property color sparkLow: root.activePalette.sparkLow
    readonly property color sparkMedium: root.activePalette.sparkMedium
    readonly property color sparkElevated: root.activePalette.sparkElevated
    readonly property color sparkHigh: root.activePalette.sparkHigh
    readonly property color sparkCritical: root.activePalette.sparkCritical

    function nextThemeId(): int {
        let idx = 0;
        for (let i = 0; i < root.themes.length; ++i) {
            if (root.themes[i].themeId === root.activeThemeId) {
                idx = i;
                break;
            }
        }
        const nextIdx = (idx + 1) % root.themes.length;
        return root.themes[nextIdx].themeId;
    }

    function prevThemeId(): int {
        let idx = 0;
        for (let i = 0; i < root.themes.length; ++i) {
            if (root.themes[i].themeId === root.activeThemeId) {
                idx = i;
                break;
            }
        }
        const prevIdx = (idx + root.themes.length - 1) % root.themes.length;
        return root.themes[prevIdx].themeId;
    }
}
