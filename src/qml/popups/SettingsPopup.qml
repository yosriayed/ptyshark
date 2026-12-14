// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property SettingsStore settings
    property int activeSection: 0 // 0 = Theme, 1 = Packet Coloring, 2 = Pane Layout
    property int focusPane: 0 // 0 = Categories rail, 1 = Options list

    readonly property var layoutPresets: [
        {
            id: Wstui.LayoutPreset.Auto,
            name: qsTr("Auto"),
            tagline: qsTr("Responsive split"),
            description: qsTr("Wide side-by-side bottom panes; narrow stacked.")
        },
        {
            id: Wstui.LayoutPreset.Stacked,
            name: qsTr("Stacked"),
            tagline: qsTr("3 horizontal rows"),
            description: qsTr("Packet List, Details, and Bytes in 3 rows.")
        },
        {
            id: Wstui.LayoutPreset.Columns,
            name: qsTr("Columns"),
            tagline: qsTr("3 vertical columns"),
            description: qsTr("Three vertical panes for ultrawide terminals.")
        },
        {
            id: Wstui.LayoutPreset.Tabbed,
            name: qsTr("Tabbed"),
            tagline: qsTr("List + tabbed bottom"),
            description: qsTr("Packet List on top; Details & Bytes tabbed.")
        }
    ]

    readonly property var colorModes: [
        {
            id: Wstui.ColorMode.Auto,
            name: qsTr("Auto (Match Theme)"),
            tagline: qsTr("Follows active UI theme"),
            description: qsTr("Dark on WS Dark, Classic on Light, ANSI on Term.")
        },
        {
            id: Wstui.ColorMode.Dark,
            name: qsTr("Dark (Adapted)"),
            tagline: qsTr("Tinted rows, pastel text"),
            description: qsTr("Dark row tints with pastel text; alerts kept.")
        },
        {
            id: Wstui.ColorMode.Text,
            name: qsTr("Text (Syntax)"),
            tagline: qsTr("Colored text, clean bg"),
            description: qsTr("Theme-aware syntax colors on a clean background.")
        },
        {
            id: Wstui.ColorMode.Classic,
            name: qsTr("Classic (GUI)"),
            tagline: qsTr("1:1 desktop pastel fills"),
            description: qsTr("Original 1:1 desktop Wireshark pastel fills.")
        },
        {
            id: Wstui.ColorMode.Off,
            name: qsTr("Off (Plain)"),
            tagline: qsTr("Monochrome rows"),
            description: qsTr("Clean monochrome rows without protocol colors.")
        }
    ]

    readonly property string layoutPresetName: {
        for (let i = 0; i < layoutPresets.length; ++i) {
            if (layoutPresets[i].id === root.settings.layoutPreset) {
                return layoutPresets[i].name;
            }
        }
        return qsTr("Custom");
    }

    readonly property string activeDescription: {
        if (root.activeSection === 0) {
            if (Theme.activeThemeId === Wstui.ThemeId.WiresharkDark) {
                return qsTr("Deep navy dark theme with crisp blue accents.");
            }
            if (Theme.activeThemeId === Wstui.ThemeId.WiresharkLight) {
                return qsTr("High-contrast light theme for bright terminals.");
            }
            return qsTr("Adapts to your native terminal bg and palette.");
        }
        if (root.activeSection === 1) {
            for (let i = 0; i < colorModes.length; ++i) {
                if (colorModes[i].id === root.settings.colorMode) {
                    return colorModes[i].description;
                }
            }
            return "";
        }
        for (let i = 0; i < layoutPresets.length; ++i) {
            if (layoutPresets[i].id === root.settings.layoutPreset) {
                return layoutPresets[i].description;
            }
        }
        return qsTr("Custom layout saved. Pick a preset or press R.");
    }

    readonly property string activeThemeShortName: {
        for (let i = 0; i < Theme.themes.length; ++i) {
            if (Theme.themes[i].themeId === Theme.activeThemeId) {
                return Theme.themes[i].shortName;
            }
        }
        return Theme.currentThemeName;
    }

    signal layoutPresetSelected(int preset)

    function openPopup(): void {
        root.activeSection = 0;
        root.focusPane = 0;
        root.open();
    }

    function resetDefaults(): void {
        root.settings.theme = Wstui.ThemeId.WiresharkDark;
        root.settings.colorMode = Wstui.ColorMode.Auto;
        root.layoutPresetSelected(Wstui.LayoutPreset.Auto);
    }

    function nextOption(): void {
        if (root.activeSection === 0) {
            root.settings.theme = Theme.nextThemeId();
        } else if (root.activeSection === 1) {
            root.settings.nextColorMode();
        } else {
            let idx = -1;
            for (let i = 0; i < root.layoutPresets.length; ++i) {
                if (root.layoutPresets[i].id === root.settings.layoutPreset) {
                    idx = i;
                    break;
                }
            }
            const nextIdx = (idx + 1) % root.layoutPresets.length;
            root.layoutPresetSelected(root.layoutPresets[nextIdx].id);
        }
    }

    function prevOption(): void {
        if (root.activeSection === 0) {
            root.settings.theme = Theme.prevThemeId();
        } else if (root.activeSection === 1) {
            root.settings.prevColorMode();
        } else {
            let idx = 0;
            for (let i = 0; i < root.layoutPresets.length; ++i) {
                if (root.layoutPresets[i].id === root.settings.layoutPreset) {
                    idx = i;
                    break;
                }
            }
            const prevIdx = (idx + root.layoutPresets.length - 1) % root.layoutPresets.length;
            root.layoutPresetSelected(root.layoutPresets[prevIdx].id);
        }
    }

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 74, 74)
    height: Math.min(parent ? parent.height - 4 : 16, 16)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    onClosed: {
        root.settings.flush();
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_O || event.key === Qt.Key_F2) {
            root.close();
        } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            root.focusPane = root.focusPane === 0 ? 1 : 0;
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_L) {
            if (root.focusPane === 0) {
                root.focusPane = 1;
            } else {
                root.nextOption();
            }
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_H) {
            if (root.focusPane === 1) {
                root.focusPane = 0;
            }
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) {
            if (root.focusPane === 0) {
                root.activeSection = (root.activeSection + 2) % 3;
            } else {
                root.prevOption();
            }
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_J) {
            if (root.focusPane === 0) {
                root.activeSection = (root.activeSection + 1) % 3;
            } else {
                root.nextOption();
            }
        } else if (event.key === Qt.Key_Space) {
            root.nextOption();
        } else if (event.key === Qt.Key_R) {
            root.resetDefaults();
        }
        // Modal key trap: consume all unhandled keys so nothing leaks to background panes
        event.accepted = true;
    }

    Rectangle {
        id: dialogFrame
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Rounded
        border.color: Theme.borderFocus

        Item {
            id: innerArea
            anchors.fill: parent

            Item {
                id: titleBar
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                }
                height: 1

                Text {
                    anchors {
                        left: parent.left
                        leftMargin: 2
                        verticalCenter: parent.verticalCenter
                    }
                    text: qsTr("Settings")
                    textFormat: Text.PlainText
                    color: Theme.title
                    bold: true
                }

                ActionPill {
                    anchors {
                        right: parent.right
                        rightMargin: 2
                        top: parent.top
                    }
                    keyText: qsTr("[Esc]")
                    labelText: qsTr("Close")
                    onActivated: root.close()
                }
            }

            Text {
                id: topDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
                }
                height: 1
                text: "─".repeat(leftRail.width) + "┬" + "─".repeat(Math.max(1, width - leftRail.width - 1))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            Item {
                id: footerBar
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: 1

                ActionPill {
                    anchors {
                        left: parent.left
                        leftMargin: 2
                        top: parent.top
                    }
                    keyText: "[R]"
                    labelText: qsTr("Reset All")
                    onActivated: root.resetDefaults()
                }

                Text {
                    anchors {
                        right: parent.right
                        rightMargin: 2
                        verticalCenter: parent.verticalCenter
                    }
                    text: root.focusPane === 0 ? qsTr("↑↓ Category  → Options  Space Cycle  Enter Done") : qsTr("↑↓ Select  ← Categories  Enter Done")
                    textFormat: Text.PlainText
                    color: Theme.textDim
                    clip: true
                }
            }

            Text {
                id: bottomDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: footerBar.top
                }
                height: 1
                text: "─".repeat(leftRail.width) + "┴" + "─".repeat(Math.max(1, width - leftRail.width - 1))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            Item {
                id: bodyArea
                anchors {
                    left: parent.left
                    right: parent.right
                    top: topDivider.bottom
                    bottom: bottomDivider.top
                }

                SettingsCategoryRail {
                    id: leftRail
                    anchors {
                        left: parent.left
                        top: parent.top
                        bottom: parent.bottom
                    }
                    themeValue: root.activeThemeShortName
                    coloringValue: root.settings.colorModeName
                    layoutValue: root.layoutPresetName
                    activeSection: root.activeSection
                    focusPane: root.focusPane
                    onCategoryActivated: section => {
                        root.activeSection = section;
                        root.focusPane = 1;
                    }
                }

                Item {
                    id: railDivider
                    anchors {
                        left: leftRail.right
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: 1
                    clip: true

                    Column {
                        anchors.fill: parent
                        spacing: 0

                        Repeater {
                            model: 12
                            delegate: Text {
                                text: "│"
                                textFormat: Text.PlainText
                                color: Theme.divLine
                            }
                        }
                    }
                }

                SettingsOptionsPane {
                    anchors {
                        left: railDivider.right
                        right: parent.right
                        top: parent.top
                        bottom: parent.bottom
                    }
                    settings: root.settings
                    activeSection: root.activeSection
                    focusPane: root.focusPane
                    colorModes: root.colorModes
                    layoutPresets: root.layoutPresets
                    activeDescription: root.activeDescription
                    onThemeSelected: themeId => {
                        root.activeSection = 0;
                        root.focusPane = 1;
                        root.settings.theme = themeId;
                    }
                    onColorModeSelected: colorModeId => {
                        root.activeSection = 1;
                        root.focusPane = 1;
                        root.settings.colorMode = colorModeId;
                    }
                    onLayoutPresetChosen: presetId => {
                        root.activeSection = 2;
                        root.focusPane = 1;
                        root.layoutPresetSelected(presetId);
                    }
                }
            }
        }
    }
}
