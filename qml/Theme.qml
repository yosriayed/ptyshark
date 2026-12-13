// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
pragma Singleton
import QtQml
import "themes"

QtObject {
    id: root

    readonly property list<Base> themes: [
        WiresharkDark {},
        WiresharkLight {},
        TerminalDefault {}
    ]

    property string currentTheme: "terminal"

    readonly property list<string> availableThemes: {
        let list = []
        for (let i = 0; i < root.themes.length; ++i) {
            list.push(root.themes[i].themeId)
        }
        return list
    }

    readonly property var themeModels: {
        let arr = []
        for (let i = 0; i < root.themes.length; ++i) {
            arr.push({
                themeId: root.themes[i].themeId,
                name: root.themes[i].name,
                shortName: root.themes[i].shortName,
                description: root.themes[i].description
            })
        }
        return arr
    }

    readonly property Base activePalette: {
        for (let i = 0; i < root.themes.length; ++i) {
            if (root.themes[i].themeId === root.currentTheme ||
                (root.currentTheme === "default" && root.themes[i].themeId === "terminal") ||
                ((root.currentTheme === "wireshark" || root.currentTheme === "wireshark-dark") && root.themes[i].themeId === "ws-dark") ||
                (root.currentTheme === "wireshark-light" && root.themes[i].themeId === "ws-light")) {
                return root.themes[i]
            }
        }
        return root.themes[0]
    }

    readonly property string activeThemeId: root.activePalette ? root.activePalette.themeId : ""
    readonly property string currentThemeName: root.activePalette ? root.activePalette.name : ""
    readonly property string currentThemeDescription: root.activePalette ? root.activePalette.description : ""

    function nextTheme(): string {
        let idx = root.availableThemes.indexOf(root.activeThemeId)
        if (idx < 0) idx = 0
        idx = (idx + 1) % root.availableThemes.length
        root.currentTheme = root.availableThemes[idx]
        return root.currentTheme
    }

    function prevTheme(): string {
        let idx = root.availableThemes.indexOf(root.activeThemeId)
        if (idx <= 0) idx = root.availableThemes.length - 1
        else idx--
        root.currentTheme = root.availableThemes[idx]
        return root.currentTheme
    }

    // Color properties proxying the active theme palette
    readonly property string bg: root.activePalette.bg
    readonly property string divLine: root.activePalette.divLine
    readonly property string border: root.activePalette.border
    readonly property string borderFocus: root.activePalette.borderFocus
    readonly property string boxHeader: root.activePalette.boxHeader
    readonly property string title: root.activePalette.title
    readonly property string hiFg: root.activePalette.hiFg
    readonly property string selectedBg: root.activePalette.selectedBg
    readonly property string selectedFg: root.activePalette.selectedFg
    readonly property string accentAmber: root.activePalette.accentAmber
    readonly property string accentGreen: root.activePalette.accentGreen
    readonly property string accentRed: root.activePalette.accentRed
    readonly property string accentCyan: root.activePalette.accentCyan
    readonly property string accentPurple: root.activePalette.accentPurple
    readonly property string textPrimary: root.activePalette.textPrimary
    readonly property string textSecondary: root.activePalette.textSecondary
    readonly property string textDim: root.activePalette.textDim
}
